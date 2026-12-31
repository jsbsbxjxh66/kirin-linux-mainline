#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/hisi/hi64xx/hi64xx_utils.h>
#include <linux/proc_fs.h>
#include <linux/vmalloc.h>
/*lint -e750 -e679*/

static struct utils_config *s_utils_config = NULL;
static unsigned int cdc_type = HI64XX_CODEC_TYPE_BUTT;

/*
 * Verbose-log switch for the whole Hi64xx/HiFi audio stack.  Defaults to 0
 * so normal boots keep the kernel log small; firmware log dumps and
 * per-period diagnostics are only emitted when this is 1.  Runtime writable:
 *   echo 1 > /sys/module/snd_soc_hi64xx/parameters/debug_log
 */
int hi64xx_debug_log;
EXPORT_SYMBOL_GPL(hi64xx_debug_log);
module_param_named(debug_log, hi64xx_debug_log, int, 0644);
MODULE_PARM_DESC(debug_log, "Enable verbose Hi64xx/HiFi debug logging (0=quiet)");

extern void hi64xx_resmgr_dump(struct hi64xx_resmgr *resmgr);

/*
 * The vendor BSP's snd_soc_component_read()/write() did not take
 * component->io_mutex.  Mainline ASoC added that lock, and the hi64xx PLL
 * resmgr callbacks (invoked from inside hi6403_reg_read()/hi6403_reg_write())
 * recursively use this helper.  Call the codec callbacks directly to keep the
 * vendor lockless semantics and avoid a self-deadlock on io_mutex.
 */
static unsigned int hi64xx_component_read_raw(struct snd_soc_component *codec,
		unsigned int reg)
{
	if (codec && codec->driver && codec->driver->read)
		return codec->driver->read(codec, reg);
	return 0;
}

static int hi64xx_component_write_raw(struct snd_soc_component *codec,
		unsigned int reg, unsigned int val)
{
	if (codec && codec->driver && codec->driver->write)
		return codec->driver->write(codec, reg, val);
	return 0;
}

int hi64xx_update_bits(struct snd_soc_component *codec, unsigned int reg,
                unsigned int mask, unsigned int value)
{
	int change;
	unsigned int old, new;

	old = hi64xx_component_read_raw(codec, reg);
	new = (old & ~mask) | (value & mask);
	change = old != new;
	if (change)
		hi64xx_component_write_raw(codec, reg, new);

	return change;
}
EXPORT_SYMBOL_GPL(hi64xx_update_bits);




int hi64xx_utils_init(struct snd_soc_component *codec, struct hi_cdc_ctrl *cdc_ctrl, const struct utils_config *config,
	struct hi64xx_resmgr* resmgr, unsigned int codec_type)
{

	s_utils_config = kzalloc(sizeof(struct utils_config), GFP_KERNEL);
	if (!s_utils_config) {
		pr_err("hi64xx_utils_init: Failed to kzalloc s_utils_config\n");
		goto error_exit;
	}
	memcpy(s_utils_config, config, sizeof(struct utils_config));

	cdc_type = codec_type;

	return 0;

error_exit:
	if (!s_utils_config) {
		kfree(s_utils_config);
		s_utils_config = NULL;
	}

	return 0;
}
EXPORT_SYMBOL(hi64xx_utils_init);

void hi64xx_utils_deinit(void)
{
	if (!s_utils_config) {
		kfree(s_utils_config);
		s_utils_config = NULL;
	}
}
EXPORT_SYMBOL(hi64xx_utils_deinit);

int hisi_codec_get_dieid(char *dieid, unsigned int len);
int hisi_codec_get_dieid(char *dieid, unsigned int len)
{
	return -1;
}

