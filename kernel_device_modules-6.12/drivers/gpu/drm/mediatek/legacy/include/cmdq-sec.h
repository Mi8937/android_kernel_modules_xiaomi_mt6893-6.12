/* SPDX-License-Identifier: GPL-2.0 */
/* Secure CMDQ helpers are not needed by the display port; accept and ignore. */
#ifndef __CMDQ_SEC_SHIM_H
#define __CMDQ_SEC_SHIM_H

#include <linux/types.h>

struct cmdq_pkt;

static inline int cmdq_sec_pkt_set_data(struct cmdq_pkt *pkt, u8 engine,
					u8 scramble, u32 addr_meta, u32 size)
{
	return 0;
}

#endif /* __CMDQ_SEC_SHIM_H */
