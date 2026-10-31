/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * Compatibility layer for the 4.19 display driver's MM-QoS hooks.
 *
 * The 4.19 kernel exported the mm_qos_* wrapper API from its mmqos driver.
 * The 6.12 kernel this module targets exposes only the generic interconnect
 * API (icc_set_bw()/icc_get()); the mm_qos_* wrappers are not exported at
 * all, so any reference to them fails to load with -ENOSYS at insmod time.
 *
 * The display driver still needs these entry points to exist (the DDP
 * component io_cmd(PMQOS_SET_BW/SET_HRT) path calls them), so provide them
 * here.  Bandwidth voting on this kernel is performed through the generic
 * interconnect framework, hence the wrappers below only succeed without
 * programming hardware.
 */

#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/list.h>

#include "mtk_legacy_drm_compat.h"

s32 mm_qos_set_bw_request(struct mm_qos_request *req, u32 bw_value,
			  u32 hrt_value, u32 comp_type)
{
	return 0;
}

s32 mm_qos_set_hrt_request(struct mm_qos_request *req, u32 hrt_value)
{
	return 0;
}

void mm_qos_update_all_request(struct list_head *owner_list)
{
}

s32 mm_hrt_get_available_hrt_bw(u32 master_id)
{
	/* Callers treat a negative value as "unknown". */
	return -ENODATA;
}
