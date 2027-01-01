// SPDX-License-Identifier: GPL-2.0-only
/*
 * Single module entry point for the ported Hisilicon Balong 765 modem
 * driver.  The vendor tree registers each subsystem with its own
 * core/arch/subsys/device/late initcall; a loadable module can only have
 * one module_init, so the same functions are called here in the vendor
 * initcall order (initcall level, then object link order).
 */
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/module.h>
#include <linux/init.h>

extern int sysctrl_init(void);
extern int bsp_shared_mem_init(void);
extern int bsp_slice_init(void);
extern int fiq_init(void);
extern int hi_timer_init(void);
extern int bsp_softtimer_init(void);
extern int hi_ipc_init(void);
extern int bsp_icc_init(void);
extern int socp_logbuffer_mmap(void);
extern int bsp_udi_init(void);
extern int bsp_pm_om_dump_init(void);
extern int hwadp_init(void);
extern int bsp_mem_init_mperf_info(void);
extern int bsp_reset_init(void);
extern int socp_init(void);
extern int socp_debug_init(void);
extern int bsp_dump_init(void);
extern int nv_init_dev(void);
extern int his_modem_init_driver(void);
extern int bsp_version_acore_init(void);
extern int diag_ring_buffer_init(void);
extern int SCM_SoftDecodeCfgRcvTaskInit(void);
extern int PPM_InitPhyPort(void);
extern int CPM_PortAssociateInit(void);
extern int scm_init(void);
extern int diag_vcom_init(void);
extern int bsp_hds_init(void);
extern int ipf_pltfm_driver_init(void);
extern int psam_pltfm_driver_init(void);
extern int thermal_up_init(void);
extern int bsp_mem_init(void);
extern int bsp_modem_boot_init(void);
extern int bsp_efuse_agent_init(void);
extern int bsp_pm_om_log_init(void);
extern int modem_log_init(void);
extern int pmic_modem_ocp_init(void);
extern int ADS_PlatDevInit(void);
extern int APP_VCOM_Init(void);
extern int RNIC_InitNetCard(void);
extern int RNIC_InitBindProc(void);
extern int NM_CTRL_Init(void);
extern int DMS_InitPorCfgFile(void);
extern int DMS_InitGetSliceFile(void);
extern int DMS_InitModemStatusFile(void);
extern int act_cdev_init(void);
extern int mdmcp_coresight_init(void);
extern int his_boot_init(void);

extern void act_cdev_exit(void);
extern void ADS_PlatDevExit(void);
extern void diag_vcom_exit(void);
extern void psam_pltfm_driver_exit(void);
extern void ipf_pltfm_driver_exit(void);
extern void his_modem_exit_driver(void);
extern void bsp_ipc_exit(void);

static int __init balong_modem_init(void)
{
	sysctrl_init();
	bsp_shared_mem_init();
	bsp_slice_init();
	fiq_init();
	hi_timer_init();
	bsp_softtimer_init();
	hi_ipc_init();
	bsp_icc_init();
	socp_logbuffer_mmap();
	bsp_udi_init();
	bsp_pm_om_dump_init();
	hwadp_init();
	bsp_mem_init_mperf_info();
	bsp_reset_init();
	socp_init();
	socp_debug_init();
	bsp_dump_init();
	nv_init_dev();
	his_modem_init_driver();
	bsp_version_acore_init();
	diag_ring_buffer_init();
	SCM_SoftDecodeCfgRcvTaskInit();
	PPM_InitPhyPort();
	CPM_PortAssociateInit();
	scm_init();
	diag_vcom_init();
	bsp_hds_init();
	ipf_pltfm_driver_init();
	psam_pltfm_driver_init();
	thermal_up_init();
	bsp_mem_init();
	bsp_modem_boot_init();
	bsp_efuse_agent_init();
	bsp_pm_om_log_init();
	modem_log_init();
	pmic_modem_ocp_init();
	ADS_PlatDevInit();
	APP_VCOM_Init();
	RNIC_InitNetCard();
	RNIC_InitBindProc();
	NM_CTRL_Init();
	DMS_InitPorCfgFile();
	DMS_InitGetSliceFile();
	DMS_InitModemStatusFile();
	act_cdev_init();
	mdmcp_coresight_init();
	his_boot_init();

	pr_info("Balong 765 modem AP side initialized\n");
	return 0;
}

static void __exit balong_modem_exit(void)
{
	act_cdev_exit();
	ADS_PlatDevExit();
	diag_vcom_exit();
	psam_pltfm_driver_exit();
	ipf_pltfm_driver_exit();
	his_modem_exit_driver();
	bsp_ipc_exit();
}

module_init(balong_modem_init);
module_exit(balong_modem_exit);

MODULE_DESCRIPTION("Hisilicon Balong 765 modem AP-side driver (vendor port)");
MODULE_LICENSE("GPL");
