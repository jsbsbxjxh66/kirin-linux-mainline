# Ported Huawei inputhub sensor stack (vendor drivers/huawei_platform/inputhub/kirin970).
# Built as one module because the vendor sources share many non-exported symbols.
obj-$(CONFIG_IOM3_INPUTHUB) += iom3_inputhub.o

iom3_inputhub-y := \
	contexthub_boot.o \
	contexthub_route.o \
	sensor_config.o \
	sensor_detect.o \
	sensor_channel.o \
	motion_channel.o \
	sensor_sysfs.o \
	sensor_feima.o \
	contexthub_ext_log.o \
	contexthub_pm.o \
	shmem.o \
	common.o \
	contexthub_recovery.o \
	contexthub_debug.o \
	contexthub_logbuff.o \
	big_data_channel.o \
	ca_channel.o \
	fingerprint_channel.o \
	fingerprint_ud_channel.o \
	vibrator_channel.o \
	inputhub_init.o

iom3_inputhub-$(CONFIG_IOM3_INPUTHUB_IIO) += iio_bridge.o

ccflags-y += -I$(src) \
	     -I$(srctree)/include/linux/hisi/kirin970 \
	     -DCONFIG_INPUTHUB_20=1 \
	     -DCONFIG_CONTEXTHUB_SHMEM=1 \
	     -DCONFIG_HISI_SYSCOUNTER=1
