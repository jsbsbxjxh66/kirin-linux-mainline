/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __CLK_KIRIN_MAILBOX_H__
#define __CLK_KIRIN_MAILBOX_H__

#include <linux/types.h>

/* LPM3 clock messages are two cells: <command> <argument>. */
#define KIRIN_CLK_MBOX_CMD_LEN	2

typedef u32 kirin_clk_mbox_msg_t;

int kirin_clk_mbox_send_msg(kirin_clk_mbox_msg_t *msg);
int kirin_clk_mbox_send_msg_sync(kirin_clk_mbox_msg_t *msg);

#endif /* __CLK_KIRIN_MAILBOX_H__ */
