/*
 * blackbox header file (blackbox: kernel run data recorder.)
 *
 * Copyright (c) 2013 Hisilicon Technologies CO., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef __BB_PRINTER_H__
#define __BB_PRINTER_H__

#include <linux/types.h>

#define BB_PRINT_PN(fmt, ...)    pr_info(fmt, ##__VA_ARGS__)
#define BB_PRINT_ERR(fmt, ...)   pr_err(fmt, ##__VA_ARGS__)
#define BB_PRINT_DBG(fmt, ...)   pr_debug(fmt, ##__VA_ARGS__)
#define BB_PRINT_START(args...)  pr_debug("%s: enter\n", __func__)
#define BB_PRINT_END(args...)    pr_debug("%s: exit\n", __func__)

void rdr_print_all_ops(void);
void rdr_print_all_exc(void);

#endif /* End #define __BB_PRINTER_H__ */
