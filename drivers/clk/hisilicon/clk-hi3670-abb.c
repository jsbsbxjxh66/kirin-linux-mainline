// SPDX-License-Identifier: GPL-2.0-only
/*
 * Hi3670 ABB clock vote.
 *
 * Ported from the vendor Kirin clock driver
 * (drivers/clk/hisi/clk-kirin-common.c, hi3xxx_multicore_abb_clkgate_prepare()
 * and hi3xxx_multicore_abb_clkgate_unprepare()).
 *
 * The 192 MHz "ABB" clock feeds the USB PHY reference path and is shared
 * between the AP and the LPM3 firmware.  SCTRL_SCBAKDATA12 carries one
 * enable bit per master (AP and LPM3) and the clock is kept running as long
 * as any of them is set.  LPM3 - which also runs the modem's power
 * management - drops the clock as soon as no master holds a vote, so a
 * peripheral such as the USB controller loses its reference clock when the
 * modem powers its RF/MSCC subsystem down unless the AP keeps its own vote
 * asserted.
 *
 * The common clock framework provides the reference counting: the first
 * clk_prepare() takes the AP vote (plus the PMU gate when LPM3 is not
 * already keeping the clock alive) and the last clk_unprepare() releases
 * it, matching the vendor driver's ref_cnt handling.  Accesses are
 * serialised with the dedicated hardware spinlock, as the vendor driver
 * does, because LPM3 may update the same register concurrently.
 */

#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/hwspinlock.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>

/* SCTRL_SCBAKDATA12: ABB clock enable votes. */
#define HI3670_SCTRL_SCBAKDATA12	0x43c
#define HI3670_ABB_AP_EN		BIT(0)
#define HI3670_ABB_LPM3_EN		BIT(1)

/* PMU clock gate (PMUCTRL 0xfff34000): bit 0 drives the ABB 192M clock. */
#define HI3670_PMU_ABB_GATE		0xdc
#define HI3670_PMU_ABB_BIT		BIT(0)

/* Vendor settles for 1 ms after switching the ABB clock on. */
#define HI3670_ABB_SETTLE_US		1000

/* Dedicated ABB hwspinlock (vendor hwspinlock-id 9). */
#define HI3670_ABB_HWLOCK_ID		9
#define HI3670_ABB_HWLOCK_TIMEOUT_MS	1000

static void hi3670_abb_free_lock(void *lock)
{
	hwspin_lock_free(lock);
}

struct hi3670_abb {
	struct clk_hw		hw;
	struct regmap		*sctrl;
	struct regmap		*pmu;
	struct hwspinlock	*lock;
};

static struct hwspinlock *hi3670_abb_get_lock(struct hi3670_abb *abb)
{
	if (!abb->lock)
		abb->lock = hwspin_lock_request_specific(HI3670_ABB_HWLOCK_ID);

	return abb->lock;
}

static int hi3670_abb_lock(struct hi3670_abb *abb)
{
	if (!hi3670_abb_get_lock(abb))
		return 0;

	if (hwspin_lock_timeout(abb->lock, HI3670_ABB_HWLOCK_TIMEOUT_MS)) {
		pr_err("timed out taking the ABB hwspinlock\n");
		return -ETIMEDOUT;
	}

	return 0;
}

static void hi3670_abb_unlock(struct hi3670_abb *abb)
{
	if (abb->lock)
		hwspin_unlock(abb->lock);
}

static int hi3670_abb_prepare(struct clk_hw *hw)
{
	struct hi3670_abb *abb = container_of(hw, struct hi3670_abb, hw);
	u32 val;
	int ret;

	ret = hi3670_abb_lock(abb);
	if (ret)
		return ret;

	ret = regmap_read(abb->sctrl, HI3670_SCTRL_SCBAKDATA12, &val);
	if (ret)
		goto out;

	if (!(val & HI3670_ABB_AP_EN)) {
		/* LPM3 already keeps the clock alive? */
		if (!(val & HI3670_ABB_LPM3_EN)) {
			ret = regmap_update_bits(abb->pmu, HI3670_PMU_ABB_GATE,
						 HI3670_PMU_ABB_BIT,
						 HI3670_PMU_ABB_BIT);
			if (ret)
				goto out;
		}

		ret = regmap_update_bits(abb->sctrl, HI3670_SCTRL_SCBAKDATA12,
					 HI3670_ABB_AP_EN, HI3670_ABB_AP_EN);
		if (ret)
			goto out;
	}

out:
	hi3670_abb_unlock(abb);
	udelay(HI3670_ABB_SETTLE_US);
	return ret;
}

static void hi3670_abb_unprepare(struct clk_hw *hw)
{
	struct hi3670_abb *abb = container_of(hw, struct hi3670_abb, hw);
	u32 val;
	int ret;

	ret = hi3670_abb_lock(abb);
	if (ret)
		return;

	ret = regmap_read(abb->sctrl, HI3670_SCTRL_SCBAKDATA12, &val);
	if (ret)
		goto out;

	if (val & HI3670_ABB_AP_EN) {
		if (!(val & HI3670_ABB_LPM3_EN))
			regmap_update_bits(abb->pmu, HI3670_PMU_ABB_GATE,
					   HI3670_PMU_ABB_BIT, 0);

		regmap_update_bits(abb->sctrl, HI3670_SCTRL_SCBAKDATA12,
				   HI3670_ABB_AP_EN, 0);
	}

out:
	hi3670_abb_unlock(abb);
}

static unsigned long hi3670_abb_recalc_rate(struct clk_hw *hw,
					    unsigned long parent_rate)
{
	return parent_rate;
}

static int hi3670_abb_is_prepared(struct clk_hw *hw)
{
	struct hi3670_abb *abb = container_of(hw, struct hi3670_abb, hw);
	u32 val;

	if (regmap_read(abb->sctrl, HI3670_SCTRL_SCBAKDATA12, &val))
		return -EIO;

	return !!(val & HI3670_ABB_AP_EN);
}

static const struct clk_ops hi3670_abb_ops = {
	.prepare	= hi3670_abb_prepare,
	.unprepare	= hi3670_abb_unprepare,
	.recalc_rate	= hi3670_abb_recalc_rate,
	.is_prepared	= hi3670_abb_is_prepared,
};

static int hi3670_abb_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct clk_init_data init = {};
	struct hi3670_abb *abb;
	struct clk *parent;
	const char *name;
	u32 val;
	int ret;

	abb = devm_kzalloc(dev, sizeof(*abb), GFP_KERNEL);
	if (!abb)
		return -ENOMEM;

	abb->sctrl = syscon_regmap_lookup_by_phandle(dev->of_node,
						     "hisilicon,sysctrl");
	if (IS_ERR(abb->sctrl))
		return dev_err_probe(dev, PTR_ERR(abb->sctrl),
				     "failed to get the SCTRL regmap\n");

	abb->pmu = syscon_regmap_lookup_by_phandle(dev->of_node,
						  "hisilicon,pmu-gate");
	if (IS_ERR(abb->pmu))
		return dev_err_probe(dev, PTR_ERR(abb->pmu),
				     "failed to get the PMU regmap\n");

	/*
	 * Register the clock right away: -EPROBE_DEFER here would hold back
	 * the DWC3 probe (and with it the USB console) until the whole
	 * device_initcall pass has finished.  The hwspinlock bank is a
	 * device_initcall as well, so the lock is requested again from
	 * hi3670_abb_lock() and the very first vote may be taken unlocked.
	 */
	if (hi3670_abb_get_lock(abb)) {
		ret = devm_add_action_or_reset(dev, hi3670_abb_free_lock,
					       abb->lock);
		if (ret)
			return ret;
	}

	parent = devm_clk_get(dev, NULL);
	if (IS_ERR(parent))
		return dev_err_probe(dev, PTR_ERR(parent),
				     "failed to get the parent clock\n");

	ret = of_property_read_string(dev->of_node, "clock-output-names", &name);
	if (ret)
		name = "clk_abb_usb_vote";

	init.name = name;
	init.ops = &hi3670_abb_ops;
	init.parent_names = (const char *[]){ __clk_get_name(parent) };
	init.num_parents = 1;
	init.flags = CLK_SET_RATE_PARENT;

	abb->hw.init = &init;

	ret = devm_clk_hw_register(dev, &abb->hw);
	if (ret)
		return ret;

	ret = devm_of_clk_add_hw_provider(dev, of_clk_hw_simple_get, &abb->hw);
	if (ret)
		return ret;

	regmap_read(abb->sctrl, HI3670_SCTRL_SCBAKDATA12, &val);
	dev_info(dev, "ABB USB vote clock registered (AP_EN=%u LPM3_EN=%u, lock=%s)\n",
		 !!(val & HI3670_ABB_AP_EN), !!(val & HI3670_ABB_LPM3_EN),
		 abb->lock ? "yes" : "none");

	return 0;
}

static const struct of_device_id hi3670_abb_of_match[] = {
	{ .compatible = "hisilicon,hi3670-abb-clk-vote" },
	{ }
};
MODULE_DEVICE_TABLE(of, hi3670_abb_of_match);

static struct platform_driver hi3670_abb_driver = {
	.probe	= hi3670_abb_probe,
	.driver	= {
		.name		= "hi3670-abb-clk-vote",
		.of_match_table	= hi3670_abb_of_match,
	},
};
builtin_platform_driver(hi3670_abb_driver);
