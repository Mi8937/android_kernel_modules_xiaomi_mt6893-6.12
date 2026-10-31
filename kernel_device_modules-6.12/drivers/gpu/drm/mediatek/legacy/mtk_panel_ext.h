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

#endif /* __MTK_LEGACY_PANEL_EXT_FORWARD_H */
