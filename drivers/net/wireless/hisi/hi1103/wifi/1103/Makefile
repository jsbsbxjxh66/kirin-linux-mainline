# SPDX-License-Identifier: GPL-2.0

_PRE_PRODUCT_VERSION ?= 1103
HI110X_BOARD_VERSION ?= default
PLAT_DEFCONFIG_FILE ?= wifi_$(_PRE_PRODUCT_VERSION)_$(HI110X_BOARD_VERSION)_defconfig
HI110X_COMM_DEFCONFIG := hi$(_PRE_PRODUCT_VERSION)_comm_defconfig

ifneq ($(filter y m,$(CONFIG_HISI_CONNECTIVITY_HI1103)),)
CONFIG_HI110X_KERNEL_MODULES_BUILD_SUPPORT := yes
export CONFIG_HI110X_KERNEL_MODULES_BUILD_SUPPORT
endif

HI110X_DRIVER_SRC_PATH := $(srctree)/$(src)/../..
HI1102_DRIVER_SRC_PATH := $(HI110X_DRIVER_SRC_PATH)

DRIVER_PATH := $(HI110X_DRIVER_SRC_PATH)/wifi/1103
WIFI_DRIVER_PATH := $(DRIVER_PATH)
PLAT_DRIVER_PATH := $(HI110X_DRIVER_SRC_PATH)/platform

ifneq ($(wildcard $(PLAT_DRIVER_PATH)/$(HI110X_COMM_DEFCONFIG)),)
include $(PLAT_DRIVER_PATH)/$(HI110X_COMM_DEFCONFIG)
include $(DRIVER_PATH)/$(PLAT_DEFCONFIG_FILE)
endif

hmac-objs := hmac_main.o hmac_rx_data.o hmac_tx_amsdu.o hmac_tx_data.o hmac_user.o hmac_vap.o hmac_mgmt_bss_comm.o hmac_mgmt_classifier.o hmac_fsm.o hmac_mgmt_ap.o hmac_mgmt_sta.o hmac_encap_frame_ap.o hmac_encap_frame_sta.o hmac_encap_frame.o hmac_sme_sta.o hmac_11i.o hmac_uapsd.o hmac_config.o hmac_protection.o hmac_frag.o hmac_crypto_tkip.o hmac_chan_mgmt.o hmac_m2u.o hmac_smps.o hmac_opmode.o hmac_data_acq.o hmac_rx_filter.o hmac_proxy_arp.o hmac_hcc_adapt.o hmac_reset.o hmac_scan.o hmac_p2p.o hmac_device.o hmac_resource.o  hmac_wapi_wpi.o hmac_wapi_sms4.o hmac_wapi.o hmac_cali_mgmt.o
hmac-objs += hmac_scan.o hmac_blockack.o hmac_dfs.o hmac_psm_ap.o hmac_dfx.o hmac_edca_opt.o hmac_arp_offload.o hmac_verify/hmac_test_main.o  hmac_tcp_opt.o hmac_auto_adjust_freq.o hmac_roam_alg.o hmac_roam_connect.o hmac_roam_main.o hmac_blacklist.o hmac_isolation.o
hmac-objs += hmac_traffic_classify.o hmac_proxysta.o hmac_wmmac.o
hmac-objs += hmac_btcoex.o hmac_11v.o hmac_m2s.o
hmac-objs := $(addprefix hmac/,$(hmac-objs))

mac-objs := mac_device.o mac_frame.o mac_user.o mac_vap.o mac_regdomain.o mac_ie.o mac_resource.o mac_board.o mac_pm.o mac_data.o
mac-objs := $(addprefix mac/,$(mac-objs))
mac-rom-objs := mac_data_rom.o mac_frame_rom.o mac_ie_rom.o mac_regdomain_rom.o  mac_device_rom.o mac_resource_rom.o mac_board_rom.o mac_user_rom.o mac_vap_rom.o
mac-rom-objs := $(addprefix mac_ec/,$(mac-rom-objs))
hmac-objs += $(mac-objs)
hmac-objs += $(mac-rom-objs)

wal-objs := wal_config.o wal_config_debug.o wal_linux_bridge.o  wal_main.o wal_linux_scan.o wal_linux_rx_rsp.o wal_linux_event.o wal_regdb.o wal_config_acs.o wal_linux_flowctl.o  wal_linux_ioctl.o wal_linux_ioctl_debug.o wal_linux_atcmdsrv.o
wal-objs += wal_linux_cfg80211.o wal_dfx.o wal_linux_cfgvendor.o
wal-objs := $(addprefix wal/,$(wal-objs))

main-objs := main.o
main-objs := $(addprefix main/,$(main-objs))

#wifi.ko

wifi_$(_PRE_PRODUCT_VERSION)-objs := $(wal-objs)

wifi_$(_PRE_PRODUCT_VERSION)-objs += $(main-objs)

wifi_$(_PRE_PRODUCT_VERSION)-objs += $(hmac-objs)

#main.ko
obj-$(CONFIG_HISI_CONNECTIVITY_HI1103) += wifi_$(_PRE_PRODUCT_VERSION).o

HI110X_INCLUDES := -I$(DRIVER_PATH)/inc
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/inc
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/board
HI110X_INCLUDES += -I$(DRIVER_PATH)/inc/hmac
HI110X_INCLUDES += -I$(DRIVER_PATH)/inc/wal
HI110X_INCLUDES += -I$(DRIVER_PATH)/hmac
HI110X_INCLUDES += -I$(DRIVER_PATH)/wal

#HI110X_INCLUDES += -I$(SDK_INC_PATH)

HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/inc/frw
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/inc/oal
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/inc/oal/linux
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/inc/pm
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/inc/oam
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/oam
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/pm
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/oal
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/frw
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/platform/sdt
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/common/customize
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/common/oneimage
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/common/inc
HI110X_INCLUDES += -I$(HI110X_DRIVER_SRC_PATH)/common/chr_log
HI110X_INCLUDES += -I$(DRIVER_PATH)/inc/dmac
HI110X_INCLUDES += -I$(DRIVER_PATH)/inc/hal
HI110X_INCLUDES += -I$(DRIVER_PATH)/hal

HI110X_INCLUDES += -I$(DRIVER_PATH)/hal/hal_verify/
HI110X_INCLUDES += -I$(DRIVER_PATH)/hmac/hmac_verify/

HI110X_INCLUDES += -I$(DRIVER_PATH)/alg/alg_verify
HI110X_INCLUDES += -I$(DRIVER_PATH)/mac
HI110X_INCLUDES += -I$(DRIVER_PATH)/alg

ifneq ($(TARGET_BUILD_VARIANT),user)
CCFLAGS_EXTRA += -DPLATFORM_DEBUG_ENABLE
CCFLAGS_EXTRA += -DPLATFORM_SSI_FULL_LOG
endif

ccflags-y := $(HI110X_INCLUDES)
ccflags-y += $(COPTS)
ccflags-y += $(COMM_COPTS)
ccflags-y += $(CCFLAGS_EXTRA)
ccflags-y += -I$(srctree)/drivers/net/wireless/hisi
