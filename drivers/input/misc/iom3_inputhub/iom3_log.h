/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __IOM3_INPUTHUB_LOG_H__
#define __IOM3_INPUTHUB_LOG_H__

#include <linux/types.h>

extern bool iom3_log_verbose;

/*
 * Informational chatter of the ported vendor stack.  It is off by default;
 * enable it at boot with iom3_inputhub.verbose=1 (or /sys/module/.../parameters
 * when built as a module).  Errors and warnings always go out through pr_err()
 * and pr_warn().
 */
#define iom3_log_info(fmt, ...)						\
	do {								\
		if (iom3_log_verbose)					\
			pr_info(fmt, ##__VA_ARGS__);			\
	} while (0)

#endif
