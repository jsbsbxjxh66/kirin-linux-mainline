/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __IOM3_INPUTHUB_IIO_H__
#define __IOM3_INPUTHUB_IIO_H__

void iom3_iio_report(int tag, const int *value, int length);
int iom3_iio_init(void);
void iom3_iio_exit(void);

#endif
