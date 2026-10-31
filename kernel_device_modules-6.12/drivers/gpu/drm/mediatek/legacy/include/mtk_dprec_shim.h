/* SPDX-License-Identifier: GPL-2.0 */
/* Display pre-format debug dump helpers: not ported, accept and ignore. */
#ifndef __MTK_DPREC_SHIM_H
#define __MTK_DPREC_SHIM_H
#include <linux/types.h>
struct mtk_drm_crtc;
static inline void mtk_dprec_mmp_dump_ovl_layer(void *layer, ...) { }
static inline void mtk_drm_cwb_backup_copy_size(void) { }
#endif
