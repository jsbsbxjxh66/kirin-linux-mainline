# SPDX-License-Identifier: GPL-2.0

_PRE_PRODUCT_VERSION ?= 1102a
HI1102_BOARD_VERSION ?= default
PLAT_DEFCONFIG_FILE ?= plat_$(_PRE_PRODUCT_VERSION)_$(HI1102_BOARD_VERSION)_defconfig
HI1102_COMM_DEFCONFIG := hi$(_PRE_PRODUCT_VERSION)_comm_defconfig

ifneq ($(filter y m,$(CONFIG_HISI_CONNECTIVITY_HI1102) $(CONFIG_HISI_CONNECTIVITY_HI1102A)),)
CONFIG_HI110X_KERNEL_MODULES_BUILD_SUPPORT := yes
export CONFIG_HI110X_KERNEL_MODULES_BUILD_SUPPORT
endif

HI1102_DRIVER_SRC_PATH := $(srctree)/$(src)/..
HI110X_DRIVER_SRC_PATH := $(HI1102_DRIVER_SRC_PATH)

PLAT_DRIVER_PATH := $(HI1102_DRIVER_SRC_PATH)/platform
WIFI_DRIVER_PATH := $(HI1102_DRIVER_SRC_PATH)/wifi

ifneq ($(wildcard $(PLAT_DRIVER_PATH)/$(HI1102_COMM_DEFCONFIG)),)
include $(PLAT_DRIVER_PATH)/$(HI1102_COMM_DEFCONFIG)
include $(PLAT_DRIVER_PATH)/$(PLAT_DEFCONFIG_FILE)
endif

oal-objs := oal_bus_if.o oal_main.o oal_mem.o oal_net.o oal_hardware.o oal_schedule.o oal_pci_if.o oal_aes.o oal_kernel_file.o oal_cfg80211.o oal_sdio_host.o oal_profiling.o oal_hcc_host.o oal_hcc_bus.o oal_hcc_test.o oal_softwdt.o oal_dft.o oal_workqueue.o oal_pcie_host.o oal_pcie_linux.o oal_pcie_pm.o oal_fsm.o oal_pcie_firmware.o

oal-objs := $(addprefix oal/,$(oal-objs))

frw-objs := frw_event_deploy.o frw_event_main.o frw_event_sched.o frw_ipc_msgqueue.o frw_main.o frw_task.o frw_timer.o
frw-objs := $(addprefix frw/,$(frw-objs))

oam-objs := oam_main.o oam_alarm.o oam_event.o oam_log.o oam_trace.o oam_statistics.o oam_config.o oam_register.o oam_linux_netlink.o oam_rdr.o
oam-objs := $(addprefix oam/,$(oam-objs))

sdt-objs := sdt_drv.o
sdt-objs := $(addprefix sdt/,$(sdt-objs))

customize-objs := hisi_ini.o hisi_customize_wifi.o
customize-objs := $(addprefix ../common/customize/,$(customize-objs))

chr_devs-objs := chr_devs.o
chr_devs-objs := $(addprefix ../common/chr_log/,$(chr_devs-objs))

main-objs := plat_main.o
main-objs := $(addprefix main/,$(main-objs))
pm-objs :=  plat_firmware.o plat_pm.o  plat_pm_wlan.o plat_cali.o plat_efuse.o platform_common_clk.o

ifeq ($(BFGX_UART_DOWNLOAD_SUPPORT),yes)
CCFLAGS_EXTRA += -DBFGX_UART_DOWNLOAD_SUPPORT
ifeq ($(GNSS_ONLY_ASIC_CHIP),yes)
CCFLAGS_EXTRA += -DGNSS_ONLY_ASIC_CHIP
endif
pm-objs += wireless_patch.o
endif

ifeq ($(CONFIG_HI110X_GPS_REFCLK),y)
ifeq ($(CONFIG_HI110X_GPS_REFCLK_SRC_1),y)
pm-objs += gps_refclk_src_1.o
endif
ifeq ($(CONFIG_HI110X_GPS_REFCLK_SRC_2),y)
pm-objs += gps_refclk_src_2.o
endif
ifeq ($(CONFIG_HI110X_GPS_REFCLK_SRC_3),y)
pm-objs += gps_refclk_src_3.o
endif
endif

pm-objs := $(addprefix pm/,$(pm-objs))

driver-objs :=  plat_sdio.o plat_uart.o
driver-objs := $(addprefix driver/,$(driver-objs))

bfgx-objs := bfgx_low_power.o bfgx_exception_rst.o bfgx_data_parse.o bfgx_dev.o bfgx_user_ctrl.o
bfgx-objs := $(addprefix ../bfgx/,$(bfgx-objs))

board-objs := board.o board-hi1102.o board-hi1103.o board_hi1102a.o
board-objs := $(addprefix board/,$(board-objs))

oneimage-objs := oneimage.o
oneimage-objs := $(addprefix ../common/oneimage/,$(oneimage-objs))

plat-objs += $(oal-objs)

plat-objs += $(frw-objs)

plat-objs += $(oam-objs)

plat-objs += $(sdt-objs)

plat-objs += $(pm-objs)

plat-objs += $(main-objs)

plat-objs += $(bfgx-objs)

plat-objs += $(chr_devs-objs)

plat-objs += $(board-objs)

plat-objs += $(oneimage-objs)

plat-objs += $(customize-objs)

plat-objs += $(driver-objs)

plat_$(_PRE_PRODUCT_VERSION)-objs = $(plat-objs)

#plat ko
obj-$(CONFIG_HISI_CONNECTIVITY_HI1102) += plat_$(_PRE_PRODUCT_VERSION).o
obj-$(CONFIG_HISI_CONNECTIVITY_HI1102A) += plat_$(_PRE_PRODUCT_VERSION).o

HI1102_INCLUDES := -I$(PLAT_DRIVER_PATH)/inc
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/inc/frw
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/inc/oal
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/inc/oal/linux
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/inc/oam
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/inc/pm
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/frw
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/oal
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/oam
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/pm
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/../bfgx
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/sdt
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/board
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/driver
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/../common/oneimage
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/../common/customize
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/../common/inc
HI1102_INCLUDES += -I$(PLAT_DRIVER_PATH)/../common/chr_log

HI1102_INCLUDES += -I$(WIFI_DRIVER_PATH)/inc
HI1102_INCLUDES += -I$(WIFI_DRIVER_PATH)/inc/hal
HI1102_INCLUDES += -I$(WIFI_DRIVER_PATH)/inc/dmac
HI1102_INCLUDES += -I$(WIFI_DRIVER_PATH)/inc/wal
HI1102_INCLUDES += -I$(WIFI_DRIVER_PATH)/hal/hal_verify/
HI1102_INCLUDES += -I$(WIFI_DRIVER_PATH)/hmac/hmac_verify/
HI1102_INCLUDES += -I$(WIFI_DRIVER_PATH)/dmac/dmac_verify/

CCFLAGS_EXTRA += -DPLATFORM_TYPE_FOR_HI110X=0
CCFLAGS_EXTRA += -DPLATFORM_HI110X_k3v2oem1=1
CCFLAGS_EXTRA += -DPLATFORM_HI110X_UEDGE=2

ifneq ($(TARGET_BUILD_VARIANT),user)
CCFLAGS_EXTRA += -DPLATFORM_DEBUG_ENABLE
CCFLAGS_EXTRA += -DPLATFORM_SSI_FULL_LOG
endif

ifneq ($(HAVE_HISI_FEATURE_BT),false)
CCFLAGS_EXTRA += -DHAVE_HISI_BT
endif

ifneq ($(HAVE_HISI_FEATURE_FM),false)
CCFLAGS_EXTRA += -DHAVE_HISI_FM
endif

ifneq ($(HAVE_HISI_FEATURE_GNSS),false)
CCFLAGS_EXTRA += -DHAVE_HISI_GNSS
endif

ifneq ($(HAVE_HISI_FEATURE_IR),false)
CCFLAGS_EXTRA += -DHAVE_HISI_IR
endif

#ifneq ($(HAVE_HISI_FEATURE_NFC),false)
#KBUILD_CFLAGS += -DHAVE_HISI_NFC
#endif

ccflags-y := $(HI1102_INCLUDES)
ccflags-y += $(COMM_COPTS)
ccflags-y += $(COPTS)
ccflags-y += $(CCFLAGS_EXTRA)

ccflags-y += -I$(srctree)/drivers/net/wireless/hisi
