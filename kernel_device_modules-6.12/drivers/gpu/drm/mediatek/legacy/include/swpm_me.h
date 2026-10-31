/* SPDX-License-Identifier: GPL-2.0 */
/* SWPM performance counters are a profiling feature; nothing to do here. */
#ifndef __SWPM_ME_SHIM_H
#define __SWPM_ME_SHIM_H

#include <linux/types.h>

static inline void swpm_me_init(void) { }
static inline void swpm_me_enable(bool enable) { }

static inline void set_swpm_disp_work(void) { }

#endif /* __SWPM_ME_SHIM_H */
