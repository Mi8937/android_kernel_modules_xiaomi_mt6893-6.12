/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Shim for the ported 4.19 DSI driver.
 *
 * 4.19's mi_disp carried mi_dsi_panel_count.c: per-panel sysfs counters
 * (state / HBM / backlight / fps) built around its own struct lcm.  The 6.12
 * mi_disp in mediatek_v2 is a newer generation and does not have it -- it
 * counts through mi_disp_feature instead -- so the implementation is gone.
 *
 * The ported mtk_dsi.c calls exactly one entry point from it,
 * dsi_panel_fps_count(), which legacy_port_stubs.c provides as a no-op.  The
 * 4.19 header cannot be reused as-is: it redefines struct lcm, which collides
 * with the panel struct in mtk_dsi.h.
 */
#ifndef __MI_DSI_PANEL_COUNT_SHIM_H
#define __MI_DSI_PANEL_COUNT_SHIM_H

#endif /* __MI_DSI_PANEL_COUNT_SHIM_H */
