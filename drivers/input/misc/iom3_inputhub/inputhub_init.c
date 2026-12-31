// SPDX-License-Identifier: GPL-2.0-only
/*
 * Single module entry point for the ported Huawei inputhub stack.
 *
 * The vendor builds each source as a separate object in vmlinux, so every
 * file has its own late_initcall()/late_initcall_sync().  A loadable module
 * can only have one module_init(), so the calls are made explicitly here in
 * the same order the vendor link order produced: the boot/route init is the
 * late_initcall(), the rest are the late_initcall_sync() users after it.
 */
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/module.h>
#include <linux/init.h>

#include "iom3_log.h"

#ifdef CONFIG_IOM3_INPUTHUB_IIO
#include "iom3_iio.h"
#endif

bool iom3_log_verbose;
module_param_named(verbose, iom3_log_verbose, bool, 0644);
MODULE_PARM_DESC(verbose, "Enable verbose IOM3 inputhub informational logs (default 0)");

int inputhub_mcu_init(void);
void inputhub_mcu_exit(void);
int sensorhub_logbuff_init(void);
void sensorhub_logbuff_exit(void);
int sensorhub_debug_init(void);
void sensorhub_debug_exit(void);
int sensorhub_init(void);
void sensorhub_exit(void);
int motionhub_init(void);
void motionhub_exit(void);
int sensor_input_info_init(void);
int sensors_feima_init(void);
void sensors_feima_exit(void);
int cahub_init(void);
void cahub_exit(void);
int fingerprinthub_init(void);
void fingerprinthub_exit(void);
int fingerprinthub_ud_init(void);
void fingerprinthub_ud_exit(void);
int vibratorhub_init(void);
void vibratorhub_exit(void);
int iomcu_big_data_init(void);
#ifdef CONFIG_IOM3_INPUTHUB_IIO
int iom3_iio_init(void);
void iom3_iio_exit(void);
#endif

static int __init iom3_inputhub_init(void)
{
	int ret;

	/* vendor late_initcall(): boot the MCU and install the handlers */
	ret = inputhub_mcu_init();
	if (ret)
		return ret;

	/* vendor late_initcall_sync() set, in link order */
	sensorhub_logbuff_init();
	sensorhub_debug_init();
	sensorhub_init();
	motionhub_init();
	sensor_input_info_init();
	sensors_feima_init();
	cahub_init();
	fingerprinthub_init();
	fingerprinthub_ud_init();
	vibratorhub_init();
	iomcu_big_data_init();

#ifdef CONFIG_IOM3_INPUTHUB_IIO
	ret = iom3_iio_init();
	if (ret)
		pr_err("IIO bridge init failed: %d\n", ret);
#endif

	return 0;
}

static void __exit iom3_inputhub_exit(void)
{
#ifdef CONFIG_IOM3_INPUTHUB_IIO
	iom3_iio_exit();
#endif
	vibratorhub_exit();
	fingerprinthub_ud_exit();
	fingerprinthub_exit();
	cahub_exit();
	sensors_feima_exit();
	sensorhub_exit();
	motionhub_exit();
	sensorhub_debug_exit();
	sensorhub_logbuff_exit();
	inputhub_mcu_exit();
}

late_initcall(iom3_inputhub_init);
module_exit(iom3_inputhub_exit);

MODULE_AUTHOR("Huawei inputhub (ported)");
MODULE_DESCRIPTION("IOM3 sensorhub stack ported from vendor kirin970 inputhub");
MODULE_LICENSE("GPL");
