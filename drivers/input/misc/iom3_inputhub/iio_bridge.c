// SPDX-License-Identifier: GPL-2.0-only
/*
 * Mainline IIO front-end for the ported Huawei IOM3 sensorhub stack.
 *
 * The vendor inputhub driver delivers sensor samples through
 * report_sensor_event_batch(); this file exposes the five MCU-managed
 * sensors (accelerometer, gyroscope, magnetometer, ambient light,
 * proximity) as standard IIO devices:
 *
 *   in_accel_{x,y,z}_{raw,scale}      in_accel_sampling_frequency
 *   in_anglvel_{x,y,z}_{raw,scale}    in_anglvel_sampling_frequency
 *   in_magn_{x,y,z}_{raw,scale}       in_magn_sampling_frequency
 *   in_illuminance_{raw,scale}        in_illuminance_sampling_frequency
 *   in_proximity_{raw,scale}          in_proximity_sampling_frequency
 *
 * Writing a non-zero sampling frequency (Hz) enables the sensor and sets
 * the MCU report period through inputhub_sensor_setdelay(); writing 0
 * disables it through inputhub_sensor_enable().
 *
 * Scale values follow the vendor MCU units:
 *   accel: MCU reports micro-g      -> m/s^2  (9.80665e-6 per LSB)
 *   gyro:  MCU reports 0.001 deg/s  -> rad/s  (1.7453e-5 per LSB)
 *   magn:  MCU reports 0.01 uT      -> gauss  (1e-4 per LSB)
 *   light: MCU reports 0.1 lux      (ALS_MCU_HAL_CONVER = 10 in sensor_feima.h)
 *   prox:  0 = near, 1 = far        (MCU x field, see process_ps_report())
 */
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include "iom3_log.h"

#include <linux/err.h>
#include <linux/iio/iio.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/spinlock.h>

#include "protocol.h"
#include "contexthub_route.h"
#include "iom3_iio.h"

#define IOM3_IIO_MAX_VALS	4

struct iom3_iio_sensor {
	int			tag;
	const char		*name;
	const struct iio_chan_spec *chans;
	int			num_chans;
	int			scale_int;
	int			scale_nano;
	bool			scale_int_only;

	spinlock_t		lock;		/* raw[] / has_data */
	s32			raw[IOM3_IIO_MAX_VALS];
	int			num_vals;
	bool			has_data;

	struct mutex		cfg_lock;	/* period_ms / enabled */
	unsigned int		period_ms;
	bool			enabled;

	struct iio_dev		*indio;
};

struct iom3_iio_desc {
	int			tag;
	const char		*name;
	const struct iio_chan_spec *chans;
	int			num_chans;
	int			scale_int;
	int			scale_nano;
	bool			scale_int_only;
	unsigned int		default_period_ms;
};

#define IOM3_IIO_AXIS_CHAN(_type, _idx, _mod) {			\
	.type = (_type),						\
	.modified = 1,							\
	.channel = (_idx),						\
	.channel2 = (_mod),						\
	.info_mask_separate = BIT(IIO_CHAN_INFO_RAW),			\
	.info_mask_shared_by_type = BIT(IIO_CHAN_INFO_SCALE) |		\
				    BIT(IIO_CHAN_INFO_SAMP_FREQ),	\
}

#define IOM3_IIO_SINGLE_CHAN(_type) {					\
	.type = (_type),						\
	.info_mask_separate = BIT(IIO_CHAN_INFO_RAW) |			\
			      BIT(IIO_CHAN_INFO_SCALE) |		\
			      BIT(IIO_CHAN_INFO_SAMP_FREQ),		\
}

static const struct iio_chan_spec iom3_accel_chans[] = {
	IOM3_IIO_AXIS_CHAN(IIO_ACCEL, 0, IIO_MOD_X),
	IOM3_IIO_AXIS_CHAN(IIO_ACCEL, 1, IIO_MOD_Y),
	IOM3_IIO_AXIS_CHAN(IIO_ACCEL, 2, IIO_MOD_Z),
};

static const struct iio_chan_spec iom3_gyro_chans[] = {
	IOM3_IIO_AXIS_CHAN(IIO_ANGL_VEL, 0, IIO_MOD_X),
	IOM3_IIO_AXIS_CHAN(IIO_ANGL_VEL, 1, IIO_MOD_Y),
	IOM3_IIO_AXIS_CHAN(IIO_ANGL_VEL, 2, IIO_MOD_Z),
};

static const struct iio_chan_spec iom3_mag_chans[] = {
	IOM3_IIO_AXIS_CHAN(IIO_MAGN, 0, IIO_MOD_X),
	IOM3_IIO_AXIS_CHAN(IIO_MAGN, 1, IIO_MOD_Y),
	IOM3_IIO_AXIS_CHAN(IIO_MAGN, 2, IIO_MOD_Z),
};

static const struct iio_chan_spec iom3_als_chans[] = {
	IOM3_IIO_SINGLE_CHAN(IIO_LIGHT),
};

static const struct iio_chan_spec iom3_prox_chans[] = {
	IOM3_IIO_SINGLE_CHAN(IIO_PROXIMITY),
};

static const struct iom3_iio_desc iom3_iio_descs[] = {
	{
		.tag = TAG_ACCEL,
		.name = "iom3-accel",
		.chans = iom3_accel_chans,
		.num_chans = ARRAY_SIZE(iom3_accel_chans),
		.scale_int = 0,
		.scale_nano = 9807,	/* 9.80665e-6 m/s^2 per micro-g */
		.default_period_ms = 100,
	},
	{
		.tag = TAG_GYRO,
		.name = "iom3-gyro",
		.chans = iom3_gyro_chans,
		.num_chans = ARRAY_SIZE(iom3_gyro_chans),
		.scale_int = 0,
		.scale_nano = 17453,	/* 1.7453e-5 rad/s per 0.001 deg/s */
		.default_period_ms = 100,
	},
	{
		.tag = TAG_MAG,
		.name = "iom3-mag",
		.chans = iom3_mag_chans,
		.num_chans = ARRAY_SIZE(iom3_mag_chans),
		.scale_int = 0,
		.scale_nano = 100000,	/* 1e-4 gauss per 0.01 uT */
		.default_period_ms = 100,
	},
	{
		.tag = TAG_ALS,
		.name = "iom3-light",
		.chans = iom3_als_chans,
		.num_chans = ARRAY_SIZE(iom3_als_chans),
		.scale_int = 0,
		.scale_nano = 100000000,/* 0.1 lux per LSB */
		.default_period_ms = 500,
	},
	{
		.tag = TAG_PS,
		.name = "iom3-prox",
		.chans = iom3_prox_chans,
		.num_chans = ARRAY_SIZE(iom3_prox_chans),
		.scale_int = 1,
		.scale_int_only = true,
		.default_period_ms = 500,
	},
};

static struct iom3_iio_sensor *iom3_iio_devs[ARRAY_SIZE(iom3_iio_descs)];

static struct iom3_iio_sensor *iom3_iio_find(int tag)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(iom3_iio_devs); i++) {
		if (iom3_iio_devs[i] && iom3_iio_devs[i]->tag == tag)
			return iom3_iio_devs[i];
	}
	return NULL;
}

void iom3_iio_report(int tag, const int *value, int length)
{
	struct iom3_iio_sensor *s = iom3_iio_find(tag);
	unsigned long flags;
	int i, n;

	if (!s || !value)
		return;

	n = length / (int)sizeof(int);
	if (n > IOM3_IIO_MAX_VALS)
		n = IOM3_IIO_MAX_VALS;
	if (n <= 0)
		return;

	spin_lock_irqsave(&s->lock, flags);
	for (i = 0; i < n; i++)
		s->raw[i] = value[i];
	s->num_vals = n;
	s->has_data = true;
	spin_unlock_irqrestore(&s->lock, flags);
}

static int iom3_iio_read_raw(struct iio_dev *indio_dev,
			     struct iio_chan_spec const *chan,
			     int *val, int *val2, long mask)
{
	struct iom3_iio_sensor *s = iio_priv(indio_dev);
	unsigned long flags;
	int idx;

	switch (mask) {
	case IIO_CHAN_INFO_RAW:
		idx = (s->num_chans > 1) ? chan->channel : 0;
		if (idx >= IOM3_IIO_MAX_VALS)
			return -EINVAL;
		spin_lock_irqsave(&s->lock, flags);
		*val = s->has_data ? s->raw[idx] : 0;
		spin_unlock_irqrestore(&s->lock, flags);
		return IIO_VAL_INT;

	case IIO_CHAN_INFO_SCALE:
		if (s->scale_int_only) {
			*val = s->scale_int;
			return IIO_VAL_INT;
		}
		*val = s->scale_int;
		*val2 = s->scale_nano;
		return IIO_VAL_INT_PLUS_NANO;

	case IIO_CHAN_INFO_SAMP_FREQ:
		mutex_lock(&s->cfg_lock);
		*val = (s->enabled && s->period_ms) ? 1000 / s->period_ms : 0;
		mutex_unlock(&s->cfg_lock);
		return IIO_VAL_INT;

	default:
		return -EINVAL;
	}
}

static int iom3_iio_write_raw(struct iio_dev *indio_dev,
			      struct iio_chan_spec const *chan,
			      int val, int val2, long mask)
{
	struct iom3_iio_sensor *s = iio_priv(indio_dev);
	interval_param_t param;
	unsigned int period;
	int ret = 0;

	if (mask != IIO_CHAN_INFO_SAMP_FREQ)
		return -EINVAL;
	if (val < 0)
		return -EINVAL;

	mutex_lock(&s->cfg_lock);
	if (val == 0) {
		if (s->enabled) {
			ret = inputhub_sensor_enable(s->tag, false);
			if (!ret)
				s->enabled = false;
		}
		goto out;
	}

	period = 1000 / val;
	if (!period)
		period = 1;

	memset(&param, 0, sizeof(param));
	param.period = period;
	param.batch_count = 1;
	param.mode = AUTO_MODE;

	if (!s->enabled) {
		ret = inputhub_sensor_enable(s->tag, true);
		if (ret)
			goto out;
		s->enabled = true;
	}
	ret = inputhub_sensor_setdelay(s->tag, &param);
	if (!ret)
		s->period_ms = period;
out:
	mutex_unlock(&s->cfg_lock);
	return ret;
}

static const struct iio_info iom3_iio_info = {
	.read_raw = iom3_iio_read_raw,
	.write_raw = iom3_iio_write_raw,
};

int iom3_iio_init(void)
{
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(iom3_iio_descs); i++) {
		const struct iom3_iio_desc *d = &iom3_iio_descs[i];
		struct iom3_iio_sensor *s;
		struct iio_dev *indio;

		indio = iio_device_alloc(NULL, sizeof(*s));
		if (!indio) {
			ret = -ENOMEM;
			goto err;
		}

		s = iio_priv(indio);
		spin_lock_init(&s->lock);
		mutex_init(&s->cfg_lock);
		s->tag = d->tag;
		s->name = d->name;
		s->chans = d->chans;
		s->num_chans = d->num_chans;
		s->scale_int = d->scale_int;
		s->scale_nano = d->scale_nano;
		s->scale_int_only = d->scale_int_only;
		s->period_ms = d->default_period_ms;
		s->indio = indio;

		indio->name = d->name;
		indio->info = &iom3_iio_info;
		indio->modes = INDIO_DIRECT_MODE;
		indio->channels = d->chans;
		indio->num_channels = d->num_chans;

		ret = iio_device_register(indio);
		if (ret) {
			pr_err("failed to register IIO device %s: %d\n",
			       d->name, ret);
			iio_device_free(indio);
			goto err;
		}

		iom3_iio_devs[i] = s;
		pr_info("registered IIO device %s\n", d->name);
	}

	return 0;

err:
	iom3_iio_exit();
	return ret;
}

void iom3_iio_exit(void)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(iom3_iio_devs); i++) {
		struct iom3_iio_sensor *s = iom3_iio_devs[i];

		if (!s)
			continue;
		iio_device_unregister(s->indio);
		iio_device_free(s->indio);
		iom3_iio_devs[i] = NULL;
	}
}
