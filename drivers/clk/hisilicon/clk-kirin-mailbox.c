// SPDX-License-Identifier: GPL-2.0-only
/*
 * Kirin clock LPM3 mailbox proxy.
 *
 * Ported from the vendor file drivers/clk/hisi/hisi-clk-mailbox.c.  Some
 * clock operations (PPLL enable/disable and DVFS frequency votes) are
 * delegated to the LPM3 firmware with two-cell messages on MBX13.
 */

#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/completion.h>
#include <linux/hisi/hisi_rproc.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/notifier.h>
#include <linux/suspend.h>

#include "clk-kirin-mailbox.h"

#define KIRIN_CLK_MAX_SEND_TRY	3

static bool kirin_clk_mbox_disabled;

static int kirin_clk_mbox_pm_cb(struct notifier_block *nb,
				unsigned long action, void *data)
{
	switch (action) {
	case PM_SUSPEND_PREPARE:
		kirin_clk_mbox_disabled = true;
		break;
	case PM_POST_SUSPEND:
		kirin_clk_mbox_disabled = false;
		break;
	default:
		return NOTIFY_DONE;
	}

	return NOTIFY_OK;
}

static struct notifier_block kirin_clk_mbox_pm_nb = {
	.notifier_call = kirin_clk_mbox_pm_cb,
};

static int kirin_clk_mbox_send_ipc(kirin_clk_mbox_msg_t *msg, bool sync)
{
	const int rproc_id = HISI_RPROC_LPM3_MBX13;
	int ret, loop = KIRIN_CLK_MAX_SEND_TRY;

	if (kirin_clk_mbox_disabled || RPROC_IS_SUSPEND(rproc_id))
		return -ENODEV;

	do {
		if (sync)
			ret = RPROC_SYNC_SEND(rproc_id, msg,
					      KIRIN_CLK_MBOX_CMD_LEN, NULL, 0);
		else
			ret = RPROC_ASYNC_SEND(rproc_id, msg,
					       KIRIN_CLK_MBOX_CMD_LEN);
		loop--;
	} while (ret == -ENOMEM && loop > 0);

	if (ret)
		pr_err("failed to send clock message to LPM3: %d\n", ret);

	return ret;
}

/**
 * kirin_clk_mbox_send_msg - send a clock message to LPM3, no reply expected
 * @msg: two-cell message, <command> <argument>
 *
 * Can be called from atomic context.
 */
int kirin_clk_mbox_send_msg(kirin_clk_mbox_msg_t *msg)
{
	int ret, loop = KIRIN_CLK_MAX_SEND_TRY;

	do {
		ret = kirin_clk_mbox_send_ipc(msg, false);
		loop--;
	} while (ret && loop > 0);

	return ret;
}

/**
 * kirin_clk_mbox_send_msg_sync - send a clock message to LPM3 and wait
 * @msg: two-cell message, <command> <argument>
 *
 * The caller must not hold locks the LPM3 interrupt path needs.
 */
int kirin_clk_mbox_send_msg_sync(kirin_clk_mbox_msg_t *msg)
{
	int ret, loop = KIRIN_CLK_MAX_SEND_TRY;

	do {
		ret = kirin_clk_mbox_send_ipc(msg, true);
		loop--;
	} while (ret && loop > 0);

	return ret;
}

static int __init kirin_clk_mbox_init(void)
{
	kirin_clk_mbox_disabled = false;
	register_pm_notifier(&kirin_clk_mbox_pm_nb);

	return 0;
}
fs_initcall(kirin_clk_mbox_init);
