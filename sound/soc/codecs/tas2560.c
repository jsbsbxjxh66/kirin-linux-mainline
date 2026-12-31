// SPDX-License-Identifier: GPL-2.0
/*
 * Texas Instruments TAS2560 smart amplifier - I2C power-up and register
 * configuration.
 *
 * Ported from the TI/Huawei TAS2560 Android driver to a plain mainline
 * i2c_driver.  The amplifier is fed by the Hi6403 S4/I2S output, so it is
 * not part of the AP ASoC DAI graph; the Hi6210 PCM driver powers it up
 * around playback instead.
 *
 * Copyright (c) 2016 Texas Instruments Inc.
 * Copyright (c) 2017 Huawei Device Co., Ltd.
 */

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/mutex.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regmap.h>
#include <linux/slab.h>

/* Shared verbose-log switch from snd-soc-hi64xx. */
extern int hi64xx_debug_log;

/* Book / page / register addressing used by the TAS2560. */
#define TAS2560_PAGE_REG		0x00
#define TAS2560_BOOK_REG		0x7f

#define TAS2560_REG(book, page, reg)	(((book) * 256 * 128) + ((page) * 128) + (reg))
#define TAS2560_BOOK(reg)		((reg) / (256 * 128))
#define TAS2560_PAGE(reg)		(((reg) % (256 * 128)) / 128)
#define TAS2560_PREG(reg)		((reg) % 128)

/* Book 0, page 0. */
#define TAS2560_SW_RESET		0x01
#define TAS2560_DEV_MODE		0x02
#define TAS2560_SPK_CTRL		0x04
#define TAS2560_MUTE			0x07
#define TAS2560_SR_CTRL1		0x08
#define TAS2560_SR_CTRL2		0x0d
#define TAS2560_SR_CTRL3		0x0e
#define TAS2560_CLK_SEL			0x0f
#define TAS2560_SET_FREQ		0x10
#define TAS2560_DAI_FMT			0x14
#define TAS2560_ASI_OFFSET_1		0x16
#define TAS2560_ASI_CFG_1		0x18
#define TAS2560_CLK_ERR_CFG		0x50
#define TAS2560_IRQ_PIN_CFG		0x23
#define TAS2560_INT_CFG_1		0x24
#define TAS2560_INT_CFG_2		0x25
#define TAS2560_DR_BOOST_REG_2		0x3c
#define TAS2560_DR_BOOST_REG_1		0x49

#define TAS2560_LOAD			0x09
#define TAS2560_LOAD_MASK		0x18
#define TAS2560_MUTE_MASK		0x07

struct tas2560_seq {
	u8 book;
	u8 page;
	u8 reg;
	u8 len;
	u8 val[4];
};

struct tas2560_priv {
	struct device *dev;
	struct regmap *regmap;
	struct gpio_desc *reset_gpio;
	struct mutex lock;
	unsigned int gain;
	unsigned int load;
	unsigned int iv_type;
	bool use_ppg;
	bool powered;
	u8 cur_book;
	u8 cur_page;
};

static struct tas2560_priv *tas2560_dev;

static int tas2560_set_page(struct tas2560_priv *priv, u8 book, u8 page)
{
	int ret;

	if (priv->cur_book != book) {
		/* The book register is only guaranteed in page 0. */
		if (priv->cur_page != 0) {
			ret = regmap_write(priv->regmap, TAS2560_PAGE_REG, 0);
			if (ret)
				return ret;
			priv->cur_page = 0;
		}
		ret = regmap_write(priv->regmap, TAS2560_BOOK_REG, book);
		if (ret)
			return ret;
		priv->cur_book = book;
		priv->cur_page = 0xff;
	}
	if (priv->cur_page != page) {
		ret = regmap_write(priv->regmap, TAS2560_PAGE_REG, page);
		if (ret)
			return ret;
		priv->cur_page = page;
	}

	return 0;
}

static int tas2560_write_reg(struct tas2560_priv *priv, u8 book, u8 page,
			     u8 reg, const u8 *data, unsigned int len)
{
	int ret;

	mutex_lock(&priv->lock);
	ret = tas2560_set_page(priv, book, page);
	if (!ret)
		ret = regmap_bulk_write(priv->regmap, reg, data, len);
	mutex_unlock(&priv->lock);

	return ret;
}

static int tas2560_write_table(struct tas2560_priv *priv,
			       const struct tas2560_seq *seq, size_t n)
{
	size_t i;
	int ret;

	for (i = 0; i < n; i++) {
		ret = tas2560_write_reg(priv, seq[i].book, seq[i].page,
					seq[i].reg, seq[i].val, seq[i].len);
		if (ret)
			return ret;
	}

	return 0;
}

static int tas2560_update_bits(struct tas2560_priv *priv, u8 book, u8 page,
			       u8 reg, u8 mask, u8 val)
{
	int ret;

	mutex_lock(&priv->lock);
	ret = tas2560_set_page(priv, book, page);
	if (!ret)
		ret = regmap_update_bits(priv->regmap, reg, mask, val);
	mutex_unlock(&priv->lock);

	return ret;
}

/* Power-on coefficients, matching the vendor TAS2560 driver. */
static const struct tas2560_seq tas2560_ppg_data[] = {
	{ 0, 50, 12, 4, { 0x65, 0xac, 0x8c, 0x2e } },
};

static const struct tas2560_seq tas2560_hpf_data[] = {
	{ 0, 50, 40, 4, { 0x7f, 0xfb, 0xb5, 0x00 } },
	{ 0, 50, 44, 4, { 0x80, 0x04, 0x4c, 0x00 } },
	{ 0, 50, 48, 4, { 0x7f, 0xf7, 0x6a, 0x00 } },
	{ 0, 50, 28, 4, { 0x7f, 0xff, 0xff, 0xff } },
	{ 0, 50, 32, 4, { 0x00, 0x00, 0x00, 0x00 } },
	{ 0, 50, 36, 4, { 0x00, 0x00, 0x00, 0x00 } },
};

static const struct tas2560_seq tas2560_8ohm_data[] = {
	{ 0, 51, 16, 4, { 0x75, 0xc2, 0x8e, 0x00 } },
	{ 0, 51, 20, 4, { 0x6e, 0x14, 0x79, 0x00 } },
	{ 0, 51, 32, 4, { 0x1e, 0x00, 0x00, 0x00 } },
	{ 0, 51, 36, 4, { 0x21, 0x3d, 0x71, 0x00 } },
	{ 0, 51, 40, 4, { 0x24, 0x7a, 0xe1, 0x00 } },
	{ 0, 51, 44, 4, { 0x27, 0xb8, 0x52, 0x00 } },
	{ 0, 51, 48, 4, { 0x2a, 0xf5, 0xc3, 0x00 } },
	{ 0, 51, 52, 4, { 0x2e, 0x33, 0x33, 0x00 } },
	{ 0, 51, 56, 4, { 0x31, 0x70, 0xa4, 0x00 } },
	{ 0, 51, 60, 4, { 0x34, 0xae, 0x14, 0x00 } },
};

static const struct tas2560_seq tas2560_6ohm_data[] = {
	{ 0, 51, 16, 4, { 0x73, 0x33, 0x33, 0x33 } },
	{ 0, 51, 20, 4, { 0x6b, 0x85, 0x1e, 0xb8 } },
	{ 0, 51, 32, 4, { 0x1d, 0x99, 0x99, 0x99 } },
	{ 0, 51, 36, 4, { 0x20, 0xcc, 0xcc, 0xcc } },
	{ 0, 51, 40, 4, { 0x24, 0x00, 0x00, 0x00 } },
	{ 0, 51, 44, 4, { 0x27, 0x33, 0x33, 0x33 } },
	{ 0, 51, 48, 4, { 0x2a, 0x66, 0x66, 0x66 } },
	{ 0, 51, 52, 4, { 0x2d, 0x99, 0x99, 0x99 } },
	{ 0, 51, 56, 4, { 0x30, 0xcc, 0xcc, 0xcc } },
	{ 0, 51, 60, 4, { 0x34, 0x00, 0x00, 0x00 } },
};

static const struct tas2560_seq tas2560_boost_headroom_data[] = {
	{ 0, 51, 24, 4, { 0x06, 0x66, 0x66, 0x00 } },
};

static const struct tas2560_seq tas2560_thermal_foldback[] = {
	{ 0, 51, 100, 4, { 0x39, 0x80, 0x00, 0x00 } },
};

static const struct tas2560_seq tas2560_idle_detect_off[] = {
	/* Vendor POWER_ON_L: disable idle channel detect (B0_P50 R0x6c..0x6f) */
	{ 0, 50, 0x6c, 1, { 0x00 } },
	{ 0, 50, 0x6d, 1, { 0x00 } },
	{ 0, 50, 0x6e, 1, { 0x00 } },
	{ 0, 50, 0x6f, 1, { 0x00 } },
};

static const struct tas2560_seq tas2560_vsense_biquad_data[] = {
	{ 0, 52, 52, 4, { 0x3a, 0x46, 0x74, 0x00 } },
	{ 0, 52, 56, 4, { 0x22, 0xf3, 0x07, 0x00 } },
	{ 0, 52, 60, 4, { 0x80, 0x77, 0x61, 0x00 } },
	{ 0, 52, 64, 4, { 0x22, 0xa7, 0xcc, 0x00 } },
	{ 0, 52, 68, 4, { 0x3a, 0x0c, 0x93, 0x00 } },
};

static int tas2560_basic_config(struct tas2560_priv *priv)
{
	u8 load_val = priv->load == 8 ? 0x83 : 0x8b;
	const struct tas2560_seq boost[] = {
		{ 0, 0, TAS2560_DR_BOOST_REG_1, 1, { 0x0c } },
		{ 0, 0, TAS2560_DR_BOOST_REG_2, 1, { 0x33 } },
	};
	u8 dev_mode = 0x02;
	u8 offset = 0x01;
	u8 irq_pin = 0x21;
	u8 int1 = 0x00;
	u8 int2 = 0xff;
	u8 clk_err = 0x21;
	u8 pll_d_lsb = 0x00;
	u8 pll_d_msb = 0x00;
	int ret;

	ret = tas2560_write_reg(priv, 0, 0, TAS2560_SW_RESET, (u8[]){ 0x01 }, 1);
	if (ret)
		return ret;
	mdelay(1);

	ret = tas2560_write_table(priv, boost, ARRAY_SIZE(boost));
	if (!ret)
		ret = tas2560_write_reg(priv, 0, 0, TAS2560_CLK_ERR_CFG,
					&clk_err, 1);
	if (!ret)
		ret = tas2560_write_reg(priv, 0, 0, 0x11, &pll_d_lsb, 1);
	if (!ret)
		ret = tas2560_write_reg(priv, 0, 0, 0x12, &pll_d_msb, 1);
	if (!ret)
		ret = tas2560_write_reg(priv, 0, 0, TAS2560_LOAD, &load_val, 1);
	if (!ret)
		ret = tas2560_write_reg(priv, 0, 0, TAS2560_DEV_MODE, &dev_mode, 1);
	if (!ret)
		ret = tas2560_update_bits(priv, 0, 0, TAS2560_SPK_CTRL, 0x0f,
					  priv->gain & 0x0f);
	/* hi6403_16bit: DSP_A, inverted BCLK/WCLK, 16-bit samples.
	 * 0x0e matches the ODM INIT_CHIP sequence (bit1 is required in
	 * addition to BCLKINV/WCLKINV on this board). */
	if (!ret)
		ret = tas2560_update_bits(priv, 0, 0, TAS2560_ASI_CFG_1, 0x3e, 0x0e);
	if (!ret)
		ret = tas2560_write_reg(priv, 0, 0, TAS2560_ASI_OFFSET_1, &offset, 1);
	if (!ret)
		ret = tas2560_update_bits(priv, 0, 0, TAS2560_DAI_FMT, 0x1c, 0x04);
	if (!ret)
		ret = tas2560_update_bits(priv, 0, 0, TAS2560_DAI_FMT, 0x03, 0x00);
	if (!ret)
		ret = tas2560_write_reg(priv, 0, 0, TAS2560_IRQ_PIN_CFG, &irq_pin, 1);
	if (!ret)
		ret = tas2560_write_reg(priv, 0, 0, TAS2560_INT_CFG_1, &int1, 1);
	if (!ret)
		ret = tas2560_write_reg(priv, 0, 0, TAS2560_INT_CFG_2, &int2, 1);

	return ret;
}

static void tas2560_hw_reset(struct tas2560_priv *priv)
{
	if (!priv->reset_gpio)
		return;

	/* reset-gpios is active low: assert, wait, then release. */
	gpiod_set_value_cansleep(priv->reset_gpio, 1);
	msleep(3);
	gpiod_set_value_cansleep(priv->reset_gpio, 0);
	msleep(1);
}

static int tas2560_read_reg(struct tas2560_priv *priv, u8 book, u8 page,
			    u8 reg, unsigned int *val)
{
	int ret;

	mutex_lock(&priv->lock);
	ret = tas2560_set_page(priv, book, page);
	if (!ret)
		ret = regmap_read(priv->regmap, reg, val);
	mutex_unlock(&priv->lock);

	return ret;
}

int tas2560_power_on(void)
{
	struct tas2560_priv *priv = tas2560_dev;
	u8 clk_sel = 0x01;
	u8 set_freq = 0x10;
	u8 mute = 0x41;
	u8 unmute = 0x40;
	u8 sr1 = 0x01;
	u8 sr2 = 0x08;
	u8 sr3 = 0x10;
	u8 clk_det = 0x0b;
	int ret;

	if (!priv)
		return -ENODEV;

	mutex_lock(&priv->lock);
	if (priv->powered) {
		mutex_unlock(&priv->lock);
		return 0;
	}

	ret = tas2560_set_page(priv, 0, 0);
	if (!ret)
		ret = regmap_bulk_write(priv->regmap, TAS2560_CLK_SEL, &clk_sel, 1);
	if (!ret)
		ret = regmap_bulk_write(priv->regmap, TAS2560_SET_FREQ, &set_freq, 1);
	if (!ret)
		ret = regmap_bulk_write(priv->regmap, TAS2560_MUTE, &mute, 1);
	mutex_unlock(&priv->lock);
	if (ret)
		return ret;
	msleep(16);

	ret = tas2560_write_table(priv, tas2560_idle_detect_off,
				  ARRAY_SIZE(tas2560_idle_detect_off));
	if (ret)
		return ret;

	if (priv->use_ppg) {
		ret = tas2560_write_table(priv, tas2560_ppg_data,
					  ARRAY_SIZE(tas2560_ppg_data));
		if (ret)
			return ret;
	}
	ret = tas2560_write_table(priv, tas2560_hpf_data,
				  ARRAY_SIZE(tas2560_hpf_data));
	if (ret)
		return ret;
	ret = tas2560_write_table(priv,
				  priv->load == 6 ? tas2560_6ohm_data :
						    tas2560_8ohm_data,
				  priv->load == 6 ? ARRAY_SIZE(tas2560_6ohm_data) :
						    ARRAY_SIZE(tas2560_8ohm_data));
	if (ret)
		return ret;
	ret = tas2560_write_table(priv, tas2560_boost_headroom_data,
				  ARRAY_SIZE(tas2560_boost_headroom_data));
	if (ret)
		return ret;
	ret = tas2560_write_table(priv, tas2560_thermal_foldback,
				  ARRAY_SIZE(tas2560_thermal_foldback));
	if (ret)
		return ret;
	ret = tas2560_write_table(priv, tas2560_vsense_biquad_data,
				  ARRAY_SIZE(tas2560_vsense_biquad_data));
	if (ret)
		return ret;

	mutex_lock(&priv->lock);
	ret = tas2560_set_page(priv, 0, 0);
	if (!ret)
		ret = regmap_bulk_write(priv->regmap, TAS2560_SR_CTRL1, &sr1, 1);
	if (!ret)
		ret = regmap_bulk_write(priv->regmap, TAS2560_SR_CTRL2, &sr2, 1);
	if (!ret)
		ret = regmap_bulk_write(priv->regmap, TAS2560_SR_CTRL3, &sr3, 1);
	if (!ret)
		ret = regmap_bulk_write(priv->regmap, 0x21, &clk_det, 1);
	if (!ret)
		ret = regmap_bulk_write(priv->regmap, TAS2560_MUTE, &unmute, 1);
	mutex_unlock(&priv->lock);
	if (!ret)
		priv->powered = true;

	if (!ret && hi64xx_debug_log) {
		unsigned int rd_mute = 0, rd_load = 0, rd_asi = 0;
		unsigned int rd_clkdet = 0, rd_clkerr = 0, rd_idle = 0;

		tas2560_read_reg(priv, 0, 0, TAS2560_MUTE, &rd_mute);
		tas2560_read_reg(priv, 0, 0, TAS2560_LOAD, &rd_load);
		tas2560_read_reg(priv, 0, 0, TAS2560_ASI_CFG_1, &rd_asi);
		tas2560_read_reg(priv, 0, 0, 0x21, &rd_clkdet);
		tas2560_read_reg(priv, 0, 0, TAS2560_CLK_ERR_CFG, &rd_clkerr);
		tas2560_read_reg(priv, 0, 50, 0x6c, &rd_idle);
		dev_info(priv->dev,
			 "state: mute=%#x load=%#x asi=%#x clkdet=%#x clkerr=%#x idle=%#x\n",
			 rd_mute, rd_load, rd_asi, rd_clkdet, rd_clkerr, rd_idle);
	}

	return ret;
}
EXPORT_SYMBOL_GPL(tas2560_power_on);

void tas2560_power_off(void)
{
	struct tas2560_priv *priv = tas2560_dev;
	u8 mute = 0x41;
	u8 shutdown = 0x01;

	if (!priv)
		return;

	mutex_lock(&priv->lock);
	if (priv->powered) {
		tas2560_set_page(priv, 0, 0);
		regmap_bulk_write(priv->regmap, TAS2560_MUTE, &mute, 1);
		regmap_bulk_write(priv->regmap, TAS2560_MUTE, &shutdown, 1);
		priv->powered = false;
	}
	mutex_unlock(&priv->lock);
	mdelay(30);
}
EXPORT_SYMBOL_GPL(tas2560_power_off);

static int tas2560_i2c_probe(struct i2c_client *client)
{
	static const struct regmap_config config = {
		.reg_bits = 8,
		.val_bits = 8,
		.max_register = 0x7f,
		.cache_type = REGCACHE_NONE,
	};
	struct tas2560_priv *priv;
	int ret;

	priv = devm_kzalloc(&client->dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	priv->dev = &client->dev;
	priv->regmap = devm_regmap_init_i2c(client, &config);
	if (IS_ERR(priv->regmap))
		return dev_err_probe(&client->dev, PTR_ERR(priv->regmap),
				     "failed to init regmap\n");

	priv->gain = 15;
	priv->load = 8;
	priv->iv_type = 4;
	priv->use_ppg = device_property_read_bool(&client->dev, "ti,ppg");
	device_property_read_u32(&client->dev, "ti,gain", &priv->gain);
	device_property_read_u32(&client->dev, "ti,load", &priv->load);
	device_property_read_u32(&client->dev, "ti,iv-type", &priv->iv_type);

	priv->reset_gpio = devm_gpiod_get_optional(&client->dev, "reset",
						   GPIOD_OUT_HIGH);
	if (IS_ERR(priv->reset_gpio))
		return dev_err_probe(&client->dev, PTR_ERR(priv->reset_gpio),
				     "failed to get reset GPIO\n");

	mutex_init(&priv->lock);
	priv->cur_book = 0xff;
	priv->cur_page = 0xff;
	i2c_set_clientdata(client, priv);

	tas2560_hw_reset(priv);
	ret = tas2560_basic_config(priv);
	if (ret) {
		dev_err(&client->dev, "basic configuration failed: %d\n", ret);
		return ret;
	}

	tas2560_dev = priv;
	dev_info(&client->dev, "TAS2560 configured (gain=%u load=%u iv_type=%u ppg=%d)\n",
		 priv->gain, priv->load, priv->iv_type, priv->use_ppg);

	return 0;
}

static void tas2560_i2c_remove(struct i2c_client *client)
{
	struct tas2560_priv *priv = i2c_get_clientdata(client);

	if (tas2560_dev == priv) {
		tas2560_power_off();
		tas2560_dev = NULL;
	}
	mutex_destroy(&priv->lock);
}

static const struct of_device_id tas2560_of_match[] = {
	{ .compatible = "ti,tas2560" },
	{ }
};
MODULE_DEVICE_TABLE(of, tas2560_of_match);

static const struct i2c_device_id tas2560_i2c_id[] = {
	{ "tas2560", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, tas2560_i2c_id);

static struct i2c_driver tas2560_i2c_driver = {
	.driver = {
		.name = "tas2560",
		.of_match_table = tas2560_of_match,
	},
	.probe = tas2560_i2c_probe,
	.remove = tas2560_i2c_remove,
	.id_table = tas2560_i2c_id,
};
module_i2c_driver(tas2560_i2c_driver);

MODULE_AUTHOR("Texas Instruments Inc.");
MODULE_DESCRIPTION("TAS2560 smart amplifier I2C power-up driver");
MODULE_LICENSE("GPL");
