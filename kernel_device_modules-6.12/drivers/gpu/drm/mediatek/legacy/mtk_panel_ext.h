/* SPDX-License-Identifier: GPL-2.0 */
/*
 * ares: the display core and the panel driver must agree on the layout of
 * struct mtk_panel_ext / mtk_panel_params, otherwise the panel driver fills a
 * different structure than the core reads.  The panel driver uses the 6.12
 * header, so the ported core uses the very same one instead of its 4.19 copy.
 */
#ifndef __MTK_LEGACY_PANEL_EXT_FORWARD_H
#define __MTK_LEGACY_PANEL_EXT_FORWARD_H

#include "../mediatek_v2/mtk_panel_ext.h"


/*
 * 4.19 defined these in <drm/mediatek/mtk_panel_ext.h>.  mediatek_v2's 6.12
 * header no longer carries them because its dynamic-FPS path encodes the
 * changed parameter differently, but the ported DSI driver still builds the
 * mask, so keep the 4.19 values.
 */
#ifndef DYNFPS_DSI_HFP
#define DYNFPS_DSI_VFP		1
#define DYNFPS_DSI_HFP		2
#define DYNFPS_DSI_MIPI_CLK	4
#endif

#endif /* __MTK_LEGACY_PANEL_EXT_FORWARD_H */

/*
 * 4.19 declared this here (mtk_panel_ext.h:22): the DSI driver fills it in
 * before notifying mi_disp, and the object itself lives in
 * legacy_port_stubs.c.  mediatek_v2's 6.12 header has no such declaration.
 */
#include "mi_disp_notifier.h"
extern struct mi_disp_notifier g_notify_data;
