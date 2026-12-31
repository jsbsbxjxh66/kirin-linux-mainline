# SPDX-License-Identifier: GPL-2.0-only
#
# Hi3670/Hi6403 audio stack, split into functional modules following the
# ASoC snd-soc-<component> naming convention.  The vendor subdrivers are
# compiled as separate modules so each layer can be loaded/unloaded on its
# own; remaining cross-layer hooks are registered through callbacks.

ccflags-y += -I$(srctree)/sound/soc/hisilicon
ccflags-y += -I$(srctree)/sound/soc/hisilicon/slimbus
ccflags-y += -I$(srctree)/sound/soc/hisilicon/slimbus/vendor/candance
ccflags-y += -I$(srctree)/sound/soc/hisilicon/slimbus/vendor/candance/include
ccflags-y += -I$(srctree)/sound/soc/hisilicon/hifi_dsp
ccflags-y += -I$(srctree)/sound/soc/hisilicon/hifi_dsp/dsm_audio
ccflags-y += -I$(srctree)/sound/soc/hisilicon/hifi_dsp/voice_proxy
ccflags-y += -I$(srctree)/sound/soc/hisilicon/hifi_mailbox
ccflags-y += -I$(srctree)/sound/soc/hisilicon/hifi_mailbox/mailbox
ccflags-y += -I$(srctree)/sound/soc/hisilicon/hifi_mailbox/ipcm
ccflags-y += -I$(srctree)/sound/soc/hisilicon/hi64xx
ccflags-y += -I$(srctree)/sound/soc/hisilicon/hi64xx_dsp
ccflags-y += -I$(srctree)/sound/soc/hisilicon/soundtrigger
ccflags-y += -I$(srctree)/sound/soc/codecs/hisi
ccflags-y += -I$(srctree)/sound/soc/codecs/hisi/anc_hs_module
ccflags-y += -I$(srctree)/sound/soc/codecs/hisi/hs_auto_calib
ccflags-y += -I$(srctree)/sound/usb/hifi
ccflags-y += -I$(srctree)/include/linux/hisi
ccflags-y += -I$(srctree)/include/linux/hisi/hi64xx
ccflags-y += -I$(srctree)/include/linux/hisi/kirin970
ccflags-y += -I$(srctree)/drivers/soc/hisilicon
ccflags-y += -I$(srctree)/drivers/soc/hisilicon/rdr/blackbox
ccflags-y += -I$(srctree)/drivers/soc/hisilicon/rdr/blackbox/platform_hifi
ccflags-y += -DBSP_CORE_APP
ccflags-y += -I$(srctree)/drivers/tee/hisilicon
ccflags-y += -DSECOS_RELOAD_HIFI -DRDR_SOCHIFI -DRDR_CODECDSP
ifeq ($(TARGET_VERSION_MODE),factory)
ccflags-y += -DAUDIO_FACTORY_MODE
endif
ifneq ($(filter y m,$(CONFIG_HIFI_IPC_3660)),)
ccflags-y += -DPLATFORM_HI3660
endif
ccflags-y += -Wno-missing-prototypes -Wno-missing-declarations
ccflags-y += -Wno-enum-conversion -Wno-ignored-qualifiers

# SLIMbus controller (Hi6403 framer)
snd-soc-hisilicon-slimbus-y := slimbus/vendor/candance/cps_bm.o
snd-soc-hisilicon-slimbus-y += slimbus/vendor/candance/src/csmi.o
snd-soc-hisilicon-slimbus-y += slimbus/vendor/candance/slimbus_drv.o
snd-soc-hisilicon-slimbus-y += slimbus/slimbus.o slimbus/slimbus_utils.o
snd-soc-hisilicon-slimbus-y += slimbus/slimbus_64xx.o slimbus/slimbus_6403.o
obj-$(CONFIG_HISILICON_PLATFORM_SLIMBUS) += snd-soc-hisilicon-slimbus.o

# HiFi mailbox / IPC
snd-soc-hisi-hifi-mailbox-y := hifi_mailbox/mailbox/drv_mailbox_table.o
snd-soc-hisi-hifi-mailbox-y += hifi_mailbox/mailbox/drv_mailbox_gut.o
snd-soc-hisi-hifi-mailbox-y += hifi_mailbox/mailbox/drv_mailbox_msg.o
snd-soc-hisi-hifi-mailbox-y += hifi_mailbox/mailbox/drv_mailbox_debug.o
snd-soc-hisi-hifi-mailbox-y += hifi_mailbox/mailbox/drv_mailbox_port_linux.o
snd-soc-hisi-hifi-mailbox-y += hifi_mailbox/mailbox/drv_mailbox.o
snd-soc-hisi-hifi-mailbox-y += hifi_mailbox/ipcm/bsp_ipc.o
obj-$(CONFIG_HIFI_MAILBOX) += snd-soc-hisi-hifi-mailbox.o

# Hi64xx codec controller core (cdc controller, IRQ, resmgr, VAD, ASP DMA)
snd-soc-hi64xx-y := hi64xx/hi_cdc_ctrl.o hi64xx/hi_cdc_ssi.o
snd-soc-hi64xx-y += hi64xx/hi64xx_resmgr.o hi64xx/hi64xx_irq.o
snd-soc-hi64xx-y += hi64xx/hi64xx_compat.o hi64xx/hi64xx_utils.o
snd-soc-hi64xx-y += hi64xx/hi64xx_vad.o hi64xx/asp_dma.o
obj-$(CONFIG_HI6403_CODEC) += snd-soc-hi64xx.o

# HiFi low-power protocol / misc platform
snd-soc-hi64xx-hifi-y := hifi_dsp/hifi_lpp.o hifi_dsp/hifi_om.o
snd-soc-hi64xx-hifi-y += hifi_dsp/usbaudio_stub.o
obj-$(CONFIG_HIFI_DSP_ONE_TRACK) += snd-soc-hi64xx-hifi.o

# Hi64xx HiFi DSP messaging / firmware support
snd-soc-hi64xx-dsp-y := hi64xx_dsp/hi64xx_hifi_misc.o
snd-soc-hi64xx-dsp-y += hi64xx_dsp/hi6403_hifi_config.o
snd-soc-hi64xx-dsp-y += hi64xx_dsp/hi64xx_hifi_img_dl.o
snd-soc-hi64xx-dsp-y += hi64xx_dsp/hi64xx_hifi_om.o
snd-soc-hi64xx-dsp-y += hi64xx_dsp/hi64xx_hifi_anc_beta.o
obj-$(CONFIG_HI6402_HIFI_MISC) += snd-soc-hi64xx-dsp.o

# Sound trigger DMA / capture support
snd-soc-hisi-soundtrigger-y := soundtrigger/mlib_ringbuffer.o
snd-soc-hisi-soundtrigger-y += soundtrigger/mlib_static_ringbuffer.o
snd-soc-hisi-soundtrigger-y += soundtrigger/soundtrigger_dma_drv.o
snd-soc-hisi-soundtrigger-y += soundtrigger/soundtrigger_event.o
snd-soc-hisi-soundtrigger-y += soundtrigger/soundtrigger_socdsp_mailbox.o
snd-soc-hisi-soundtrigger-y += soundtrigger/soundtrigger_socdsp_pcm.o
obj-$(CONFIG_SOUND_TRIGGER) += snd-soc-hisi-soundtrigger.o

# Optional audio blackbox/RDR support
snd-soc-hisi-audio-rdr-y := ../../../drivers/soc/hisilicon/rdr/blackbox/platform_hifi/rdr_hisi_audio_adapter.o
snd-soc-hisi-audio-rdr-y += ../../../drivers/soc/hisilicon/rdr/blackbox/platform_hifi/rdr_hisi_audio_codec.o
snd-soc-hisi-audio-rdr-y += ../../../drivers/soc/hisilicon/rdr/blackbox/platform_hifi/rdr_hisi_audio_soc.o
obj-$(CONFIG_SND_SOC_HISI_AUDIO_RDR) += snd-soc-hisi-audio-rdr.o

# TAS2560 smart amplifier I2C power-up driver
snd-soc-tas2560-y := ../codecs/tas2560.o
obj-$(CONFIG_SND_SOC_TAS2560) += snd-soc-tas2560.o

# Hi6403 ASoC codec driver plus its MBHC/ANC/headset helpers
snd-soc-hi6403-y := ../codecs/hisi/hi6403.o
snd-soc-hi6403-y += ../codecs/hisi/anc_hs_module/anc_hs_interface.o
snd-soc-hi6403-y += ../codecs/hisi/hs_auto_calib/hs_auto_calib.o
snd-soc-hi6403-y += hi64xx/hi64xx_mbhc.o
obj-$(CONFIG_SND_SOC_HI6403) += snd-soc-hi6403.o

# Hi6210/Hi3670 HiFi PCM platform
snd-soc-hi6210-y := hisi_pcm_hifi.o
obj-$(CONFIG_SND_SOC_PCM_HI6210) += snd-soc-hi6210.o

# SLIMbus CPU DAI
snd-soc-hisilicon-slimbus-dai-y := slimbus_dai.o
obj-$(CONFIG_SND_SOC_HISILICON_SLIMBUS_DAI) += snd-soc-hisilicon-slimbus-dai.o

# Hi3660-Hi6403 machine driver
snd-soc-hi3660-hi6403-y := hi3660_hi6403.o
obj-$(CONFIG_SND_SOC_HI3660_HI6403) += snd-soc-hi3660-hi6403.o

# Hi6210 I2S CPU DAI (not used on COR-AL00)
snd-soc-hi6210-i2s-y := hi6210-i2s.o
obj-$(CONFIG_SND_I2S_HI6210_I2S) += snd-soc-hi6210-i2s.o
