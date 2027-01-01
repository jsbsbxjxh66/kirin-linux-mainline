#ifndef TC_NS_LOG_H_
#define TC_NS_LOG_H_

#include <linux/printk.h>

/*
 * Mainline-style logging: tag every message with the module name instead of
 * the Android "(pid, comm)function: " prefix.  pr_fmt cannot be used here
 * because the macros live in a shared header, so the prefix is spelled out.
 */
enum {
	TZ_DEBUG_VERBOSE = 0,
	TZ_DEBUG_DEBUG,
	TZ_DEBUG_INFO,
	TZ_DEBUG_WARN,
	TZ_DEBUG_ERROR,
};

#ifdef DEF_ENG
#define TEE_LOG_MASK TZ_DEBUG_INFO
#else
#define TEE_LOG_MASK TZ_DEBUG_WARN
#endif

#define tlogv(fmt, args...) /*lint -save -e774*/ \
do { \
	if (TZ_DEBUG_VERBOSE >= TEE_LOG_MASK) \
		pr_info(KBUILD_MODNAME ": " fmt, ## args); \
} while (0) /*lint -restore*/


#define tlogd(fmt, args...) /*lint -save -e774*/ \
do { \
	if (TZ_DEBUG_DEBUG >= TEE_LOG_MASK) \
		pr_info(KBUILD_MODNAME ": " fmt, ## args); \
} while (0) /*lint -restore*/


#define tlogi(fmt, args...) /*lint -save -e774*/ \
do { \
	if (TZ_DEBUG_INFO >= TEE_LOG_MASK) \
		pr_info(KBUILD_MODNAME ": " fmt, ## args); \
} while (0) /*lint -restore*/


#define tlogw(fmt, args...) /*lint -save -e774*/ \
do { \
	if (TZ_DEBUG_WARN >= TEE_LOG_MASK) \
		pr_warn(KBUILD_MODNAME ": " fmt, ## args);\
} while (0) /*lint -restore*/


#define tloge(fmt, args...) \
		pr_err(KBUILD_MODNAME ": " fmt, ## args)

#endif
