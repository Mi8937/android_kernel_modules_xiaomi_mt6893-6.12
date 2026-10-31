/* SPDX-License-Identifier: GPL-2.0 */
/*
 * DVFSRC OPP table used by the 4.19 display driver for bandwidth/voltage
 * mapping.  The port does not vote for DVFS yet, so provide the few symbols
 * the driver references with neutral values.
 */
#ifndef __HELIO_DVFSRC_OPP_MT6885_SHIM_H
#define __HELIO_DVFSRC_OPP_MT6885_SHIM_H

#include <linux/types.h>

#define DVFSRC_OPP_LEVEL_NUM		0
#define DVFSRC_OPP_MM_FREQ_NUM		0

static inline void dvfsrc_opp_level_mapping(u32 level, u32 *mm_freq)
{
	if (mm_freq)
		*mm_freq = 0;
}

static inline u32 dvfsrc_get_opp_level(void)
{
	return 0;
}

#endif /* __HELIO_DVFSRC_OPP_MT6885_SHIM_H */
