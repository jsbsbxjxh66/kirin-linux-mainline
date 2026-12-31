/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _HISI_AUDIO_CLK_H
#define _HISI_AUDIO_CLK_H

#include <linux/clk.h>
#include <linux/clk-provider.h>

/*
 * __clk_get_enable_count() is internal to the clock core and not exported.
 * The vendor audio logs only need to know whether a clock is currently on;
 * __clk_is_enabled() is exported and gives that state.
 */
static inline unsigned int hisi_audio_clk_enable_count(struct clk *clk)
{
	return __clk_is_enabled(clk) ? 1U : 0U;
}

#endif /* _HISI_AUDIO_CLK_H */
