/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _HISI_AUDIO_SCHED_H
#define _HISI_AUDIO_SCHED_H

#include <linux/sched.h>
#include <uapi/linux/sched/types.h>

/*
 * sched_setscheduler() is not exported to modules; sched_setattr_nocheck()
 * is.  Keep the vendor call sites' (task, policy, sched_param) shape.
 */
static inline int hisi_audio_sched_setscheduler(struct task_struct *p,
						int policy,
						const struct sched_param *param)
{
	struct sched_attr attr = {
		.size = sizeof(attr),
		.sched_policy = policy,
		.sched_priority = param ? param->sched_priority : 0,
	};

	return sched_setattr_nocheck(p, &attr);
}

#endif /* _HISI_AUDIO_SCHED_H */
