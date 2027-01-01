// SPDX-License-Identifier: GPL-2.0-only
/*
 * Hi3670 PPLL vote clocks.
 *
 * Ported from the vendor Kirin clock driver
 * (drivers/clk/hisi/hisi-kirin-ppll.c, "hisilicon,ppll-ctrl" binding).
 *
 * On Kirin SoCs a PLL is enabled by a hardware OR of per-master votes in
 * the CRG: PEREN0/PEREN11 carry the AP ("_cpu") and modem ("_mdm") vote
 * bits, and the PLL plus its output gate stay on while either master's
 * vote is set.  The modem clears its vote whenever its RF/MSCC subsystem
 * powers down.  A clock that must survive that, such as the USB PHY
 * reference path, takes an AP vote through this provider; the common
 * clock framework supplies the reference counting and this driver only
 * sets/clears the AP vote, matching the vendor driver's ref_cnt logic.
 */

#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/mfd/syscon.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>

/* CRG register block (0xfff35000) */
#define HI3670_PPLL_PEREN0		0x000
#define HI3670_PPLL_PERDIS0		0x004
#define HI3670_PPLL_PEREN11		0x460
#define HI3670_PPLL_PERDIS11		0x464

/* PPLLnCTRL0 = 0x030 + (n << 3); lock status is bit 26. */
#define HI3670_PPLL_CTRL0(n)		(0x030 + ((n) << 3))
#define HI3670_PPLL_CTRL0_LOCK		BIT(26)

/* Vendor AP_PPLL_STABLE_TIME, in microseconds. */
#define HI3670_PPLL_LOCK_TIMEOUT_US	1000

struct hi3670_ppll_info {
	u32	index;
	u32	en_cpu_bit;
	u32	gt_cpu_bit;
};

static const struct hi3670_ppll_info hi3670_ppll_info[] = {
	{ 1, 0, 16 },
	{ 2, 3, 18 },
	{ 3, 27, 20 },
};

struct hi3670_ppll {
	struct clk_hw			hw;
	struct regmap			*crg;
	struct regmap			*ctrl;	/* PMCTRL: PPLLnCTRL0 status */
	const struct hi3670_ppll_info	*info;
};

static int hi3670_ppll_vote(struct hi3670_ppll *ppll)
{
	u32 val, i;
	int ret;

	/* AP enable vote, then AP output-gate vote. */
	ret = regmap_update_bits(ppll->crg, HI3670_PPLL_PEREN0,
				 BIT(ppll->info->en_cpu_bit),
				 BIT(ppll->info->en_cpu_bit));
	if (ret)
		return ret;
	ret = regmap_update_bits(ppll->crg, HI3670_PPLL_PEREN11,
				 BIT(ppll->info->gt_cpu_bit),
				 BIT(ppll->info->gt_cpu_bit));
	if (ret)
		return ret;

	/*
	 * PPLLnCTRL0 lives in the PMCTRL block, i.e. the parent node of the
	 * vendor clock node.  Wait for lock like the vendor driver, but a
	 * timeout is only a warning: the vote above is what keeps the PLL
	 * alive and the vendor driver never fails .enable() on it either.
	 */
	for (i = 0; i < HI3670_PPLL_LOCK_TIMEOUT_US; i++) {
		ret = regmap_read(ppll->ctrl ? ppll->ctrl : ppll->crg,
				  HI3670_PPLL_CTRL0(ppll->info->index), &val);
		if (ret)
			return ret;
		if (val & HI3670_PPLL_CTRL0_LOCK)
			return 0;
		udelay(1);
	}

	pr_warn("PPLL%u lock wait timed out, keeping AP vote\n",
		ppll->info->index);
	return 0;
}

static void hi3670_ppll_unvote(struct hi3670_ppll *ppll)
{
	regmap_write(ppll->crg, HI3670_PPLL_PERDIS0,
		     BIT(ppll->info->en_cpu_bit));
	regmap_write(ppll->crg, HI3670_PPLL_PERDIS11,
		     BIT(ppll->info->gt_cpu_bit));
}

static int hi3670_ppll_enable(struct clk_hw *hw)
{
	return hi3670_ppll_vote(container_of(hw, struct hi3670_ppll, hw));
}

static void hi3670_ppll_disable(struct clk_hw *hw)
{
	hi3670_ppll_unvote(container_of(hw, struct hi3670_ppll, hw));
}

static const struct clk_ops hi3670_ppll_ops = {
	.enable		= hi3670_ppll_enable,
	.disable	= hi3670_ppll_disable,
};

static const struct of_device_id hi3670_ppll_of_match[] = {
	{ .compatible = "hisilicon,ppll-ctrl" },	/* vendor binding */
	{ .compatible = "hisilicon,hi3670-ppll-vote" },
	{ }
};
MODULE_DEVICE_TABLE(of, hi3670_ppll_of_match);

static int hi3670_ppll_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *np = dev->of_node;
	const struct hi3670_ppll_info *info = NULL;
	struct clk_init_data init = { };
	struct hi3670_ppll *ppll;
	struct clk *parent;
	const char *name;
	u32 cmd[2];
	int ret, i;

	ppll = devm_kzalloc(dev, sizeof(*ppll), GFP_KERNEL);
	if (!ppll)
		return -ENOMEM;

	ppll->crg = syscon_regmap_lookup_by_phandle(np,
						    "hisilicon,crg-syscon");
	if (IS_ERR(ppll->crg))
		return dev_err_probe(dev, PTR_ERR(ppll->crg),
				     "failed to get CRG regmap\n");

	/* PPLLnCTRL0 (lock status) is in the PMCTRL block; optional. */
	ppll->ctrl = syscon_regmap_lookup_by_compatible("hisilicon,hi3670-pmctrl");
	if (IS_ERR(ppll->ctrl))
		ppll->ctrl = NULL;

	/*
	 * The PLL index comes from the second cell of the vendor
	 * "hisilicon,ipc-lpm3-cmd-en" property; a plain property is also
	 * accepted.
	 */
	ret = of_property_read_u32(np, "hisilicon,pll-index", &cmd[0]);
	if (ret) {
		ret = of_property_read_u32_array(np,
						 "hisilicon,ipc-lpm3-cmd-en",
						 cmd, 2);
		if (ret)
			return dev_err_probe(dev, ret, "no PLL index\n");
	}

	for (i = 0; i < ARRAY_SIZE(hi3670_ppll_info); i++) {
		if (hi3670_ppll_info[i].index == cmd[1]) {
			info = &hi3670_ppll_info[i];
			break;
		}
	}
	if (!info)
		return dev_err_probe(dev, -EINVAL, "unsupported PPLL%u\n",
				     cmd[1]);
	ppll->info = info;

	ret = of_property_read_string(np, "clock-output-names", &name);
	if (ret)
		name = np->name;

	parent = devm_clk_get(dev, NULL);
	if (IS_ERR(parent))
		return dev_err_probe(dev, PTR_ERR(parent),
				     "failed to get parent clock\n");

	init.name = name;
	init.ops = &hi3670_ppll_ops;
	init.parent_names = (const char *[]){ __clk_get_name(parent) };
	init.num_parents = 1;
	init.flags = CLK_SET_RATE_PARENT | CLK_IS_CRITICAL;
	ppll->hw.init = &init;

	ret = devm_clk_hw_register(dev, &ppll->hw);
	if (ret)
		return ret;

	ret = devm_of_clk_add_hw_provider(dev, of_clk_hw_simple_get,
					  &ppll->hw);
	if (ret)
		return ret;

	pr_info("PPLL%u AP vote clock registered (en PEREN0[%u], gt PEREN11[%u])\n",
		info->index, info->en_cpu_bit, info->gt_cpu_bit);
	return 0;
}

static struct platform_driver hi3670_ppll_driver = {
	.probe	= hi3670_ppll_probe,
	.driver	= {
		.name		= "hi3670-ppll-vote",
		.of_match_table	= hi3670_ppll_of_match,
	},
};
builtin_platform_driver(hi3670_ppll_driver);

MODULE_DESCRIPTION("Hi3670 PPLL AP vote clocks");
MODULE_LICENSE("GPL");
