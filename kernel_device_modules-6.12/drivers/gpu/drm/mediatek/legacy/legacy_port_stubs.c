#include "mtk_legacy_drm_compat.h"
// SPDX-License-Identifier: GPL-2.0
/*
 * Minimal implementations for symbols the 4.19 display driver referenced from
 * components that are not part of this port yet (Android HWC fences, the
 * session/mode interface, PanelMaster and the mi_disp event helpers).
 *
 * None of them are needed to bring the panel up: they only carry HWC fence
 * bookkeeping and debug plumbing.  Each can be replaced by the real
 * implementation when the corresponding component is ported.
 */
#include <linux/kernel.h>
#include <linux/ktime.h>

#include <drm/drm_device.h>

int hwc_pid;

int mtk_fence_init(void)
{
	return 0;
}

int mtk_release_present_fence(unsigned int session_id, unsigned int fence_idx,
			      ktime_t time)
{
	return 0;
}

int mtk_release_sf_present_fence(unsigned int session_id,
				 unsigned int fence_idx, ktime_t time)
{
	return 0;
}

void mtk_release_layer_fence(unsigned int session_id, unsigned int layer_id)
{
}

int mtk_session_set_mode(struct drm_device *dev, unsigned int session_mode)
{
	return 0;
}

void PanelMaster_probe(void)
{
}

int mi_disp_feature_init(void)
{
	return 0;
}

int mi_disp_log_init(void)
{
	return 0;
}

/* Remaining init hooks from components not ported yet. */
#define ARES_STUB_RET0(name)	int name(void) { return 0; }
#define ARES_STUB_VOID(name)	void name(void) { }

ARES_STUB_RET0(disp_dts_gpio_init)
ARES_STUB_VOID(PanelMaster_Init)
ARES_STUB_VOID(PanelMaster_Deinit)
ARES_STUB_VOID(mtk_drm_idlemgr_kick)
ARES_STUB_VOID(mtk_disp_esd_check_switch)
ARES_STUB_RET0(mtk_drm_assert_layer_init)

/*
 * Placeholder platform_driver objects for display components that this port
 * does not include (WDMA/RSZ/MERGE/POSTMASK/DMDP-AAL).  The DDP component
 * table references them at link time; with empty drivers the corresponding
 * hardware simply never probes, which is fine for the primary panel path.
 */


int mtk_drm_session_create_ioctl(void *dev, void *data, unsigned int cmd)
{
	return 0;
}




/*
 * ioctl / debug glue that lived in 4.19 files outside this port
 * (mtk_drm_session, mtk_layering_rule_base, mtk_debug, mtk_disp_addon).
 * They are exercised only by HWC ioctl paths, which recovery does not use.
 */
struct mtk_ddp_comp;

int mtk_drm_session_destroy_ioctl(void *a, void *b, unsigned int c)
{
	return 0;
}


int mtk_drm_ioctl_pq_get_persist_property(void *a, void *b)
{
	return 0;
}

int mtk_disp_ioctl_debug_log_switch(void *a, void *b)
{
	return 0;
}

int mtk_dump_reg(struct mtk_ddp_comp *comp)
{
	return 0;
}

int mtk_dump_analysis(struct mtk_ddp_comp *comp)
{
	return 0;
}

int mtk_addon_get_scenario_data(void *a, void *b)
{
	return 0;
}

int mtk_addon_get_scenario_data_dual(void *a, void *b, void *c)
{
	return 0;
}

int mtk_addon_module_get_path(int module)
{
	return 0;
}

unsigned int m_new_pq_persist_property[32];

/* Panel notifier object referenced by the 4.19 panel parameter header. */
struct mi_disp_notifier {
	int dummy;
};
struct mi_disp_notifier g_notify_data;

struct drm_crtc *mtkfb_get_drmcrtc(void)
{
	return NULL;
}

long mtk_addon_disconnect_after(void) { return 0; }
long mtk_drm_get_idle_check_interval(void *crtc) { return 1000000; }
long mtk_fence_get_output_timeline_id(void) { return 0; }

/*
 * Symbols the 4.19 core expected from neighbouring MTK display modules.  They
 * are not exported by anything loaded on this system (mediatek_v2 does not
 * provide them at runtime), so the port carries its own copies.
 */


int mtk_drm_is_idle(void) { return 0; }

void mtk_drm_refresh_tag_start(void) { }
void mtk_drm_refresh_tag_end(void) { }

int MMPathTraceDRM(void *a, ...);
int MMPathTraceDRM(void *a, ...) { return 0; }

/* More helpers expected from neighbouring MTK modules. */
int mipi_volt(void *a, ...);
int mipi_volt(void *a, ...) { return 0; }

int mtk_cust_dump_reg(void *a, ...);
int mtk_cust_dump_reg(void *a, ...) { return 0; }



/* mi_disp feature hooks used by the 4.19 core. */
int mi_disp_err_flag_esd_check_switch(void *a, ...);
int mi_disp_err_flag_esd_check_switch(void *a, ...) { return 0; }

int mi_dsi_panel_mi_cfg_state_update(void *a, ...);
int mi_dsi_panel_mi_cfg_state_update(void *a, ...) { return 0; }

int mi_disp_feature_attach_display(void *a, ...);
int mi_disp_feature_attach_display(void *a, ...) { return 0; }

int mi_disp_feature_detach_display(void *a, ...);
int mi_disp_feature_detach_display(void *a, ...) { return 0; }

/* auto stubs round 1 */
char g_fence_log[8192];
char g_irq_log[8192];
char g_trace_log[8192];
int mi_disp_esd_chk_init(void *a, ...) { return 0; }
int mi_disp_feature_event_notify(void *a, ...) { return 0; }
int mi_dsi_display_set_brightness(void *a, ...) { return 0; }
int mi_dsi_display_wakeup_pending_doze_work(void *a, ...) { return 0; }
int mtk_disp_chk_recover_init(void *a, ...) { return 0; }
int mtk_drm_assert_fb_init(void *a, ...) { return 0; }
int mtk_drm_idlemgr_init(void *a, ...) { return 0; }
char mtk_drm_print_trace[8192];
int mtk_drm_set_idle_check_interval(void *a, ...) { return 0; }
int mtk_drm_set_idlemgr(void *a, ...) { return 0; }
int mtk_dump_comp_str(void *a, ...) { return 0; }
int mtk_dump_comp_str_id(void *a, ...) { return 0; }
int mtk_fence_get_layer_info(void *a, ...) { return 0; }
int mtk_fence_get_present_timeline_id(void *a, ...) { return 0; }
int mtk_fence_get_sf_present_timeline_id(void *a, ...) { return 0; }
int mtk_fence_prepare_buf(void *a, ...) { return 0; }
int mtk_fence_session_mode_spy(void *a, ...) { return 0; }
int mtk_serial_dump_reg(void *a, ...) { return 0; }

/* auto stubs round 2 */
int drm_set_dal(void *a, ...) { return 0; }
int mtk_addon_connect_after(void *a, ...) { return 0; }
int mtk_addon_connect_between(void *a, ...) { return 0; }
int mtk_addon_disconnect_between(void *a, ...) { return 0; }
int mtk_drm_dal_enable(void *a, ...) { return 0; }
int mtk_fence_get_interface_timeline_id(void *a, ...) { return 0; }
int mtk_get_session_id(void *a, ...) { return 0; }
int mtk_release_fence(void *a, ...) { return 0; }

/* auto stubs round 1 */

/*
 * Placeholder platform drivers for the display components this port does not
 * carry (WDMA/RSZ/MERGE/POSTMASK/DMDP-AAL).  The component framework requires
 * every component listed by the display master to register itself, otherwise
 * the master bind never runs, so these drivers publish trivial component ops
 * instead of doing nothing.
 */
#include <linux/component.h>
#include <linux/of.h>
#include <linux/platform_device.h>

static int ares_stub_comp_bind(struct device *dev, struct device *master,
			       void *data)
{
	ARES_MARK("ARESDBG bind: stub %s\n",
	       dev->of_node ? dev->of_node->full_name : "?");
	return 0;
}

static void ares_stub_comp_unbind(struct device *dev, struct device *master,
				  void *data)
{
}

static const struct component_ops ares_stub_comp_ops = {
	.bind = ares_stub_comp_bind,
	.unbind = ares_stub_comp_unbind,
};

static int ares_stub_comp_probe(struct platform_device *pdev)
{
	return component_add(&pdev->dev, &ares_stub_comp_ops);
}

static void ares_stub_comp_remove(struct platform_device *pdev)
{
	component_del(&pdev->dev, &ares_stub_comp_ops);
}



#define ARES_DECL_STUB_DRIVER(n, compat) \
	static const struct of_device_id n##_of_ids[] = { \
		{ .compatible = compat }, \
		{ } \
	}; \
	struct platform_driver n = { \
		.probe = ares_stub_comp_probe, \
		.remove = ares_stub_comp_remove, \
		.driver = { \
			.name = #n, \
			.of_match_table = n##_of_ids, \
		}, \
	};

ARES_DECL_STUB_DRIVER(mtk_dmdp_aal_driver, "mediatek,mt6885-dmdp-aal")

/*
 * Symbols the 6.12 panel/gateic/leds modules import from the display core.
 * The gateic module exports the mtk_drm_gateic_* family itself; only the
 * panel-extension helpers and the debug/leds hooks have to be provided here.
 */
int mtk_dprec_logger_pr(void *a, ...);
int mtk_dprec_logger_pr(void *a, ...) { return 0; }

int mtk_lcm_dsi_ddic_handler(void *a, ...);
int mtk_lcm_dsi_ddic_handler(void *a, ...) { return 0; }

/*
 * DDIC DSI read/write helpers live in 4.19's mtk_debug.c.  The panel driver
 * only uses them for panel id / dimming debug, so provide the ABI with a
 * no-op implementation.
 */
struct mtk_ddic_dsi_msg;

int mtk_ddic_dsi_send_cmd(struct mtk_ddic_dsi_msg *cmd_msg, bool block,
			  bool sec);
int mtk_ddic_dsi_send_cmd(struct mtk_ddic_dsi_msg *cmd_msg, bool block,
			  bool sec)
{
	return 0;
}

int mtk_ddic_dsi_read_cmd(struct mtk_ddic_dsi_msg *cmd_msg);
int mtk_ddic_dsi_read_cmd(struct mtk_ddic_dsi_msg *cmd_msg)
{
	return 0;
}

/*
 * These three used to be imported from mediatek-drm (v2), which made depmod
 * report a dependency cycle:
 *   mediatek_drm -> mediatek_drm_legacy -> mediatek_drm
 * The cycle left modules.dep ungenerated and modules.load empty, so the port
 * carries its own copies instead.
 */
bool g_mobile_log;
EXPORT_SYMBOL(g_mobile_log);
bool g_detail_log;
EXPORT_SYMBOL(g_detail_log);

struct mi_disp_notifier;

int mi_disp_notifier_call_chain(unsigned long val, void *v);
int mi_disp_notifier_call_chain(unsigned long val, void *v)
{
	return 0;
}

/*
 * The kernel does not export free_reserved_area() to modules; the 4.19 driver
 * only used it to release a boot splash region, which we do not reserve.
 * Keep a local definition with the exact in-kernel prototype so the module
 * still links against its own copy.
 */
unsigned long free_reserved_area(void *start, void *end, int poison,
				 const char *name)
{
	return 0;
}

/* Provided for panel/gateic/panel-drv once mediatek_v2 is disabled. */
EXPORT_SYMBOL(mtk_ddic_dsi_read_cmd);
EXPORT_SYMBOL(mtk_ddic_dsi_send_cmd);
EXPORT_SYMBOL(mtk_dprec_logger_pr);
EXPORT_SYMBOL(mtk_lcm_dsi_ddic_handler);

/*
 * Backlight routing helpers that mediatek_v2 provided to the leds drivers.
 * Without them leds-mtk-pwm / leds-mtk-disp are pruned at staging time.
 */
int mtkfb_set_backlight_level(unsigned int level, unsigned int params,
			      unsigned int params_flag)
{
	return 0;
}
EXPORT_SYMBOL(mtkfb_set_backlight_level);

int mtk_drm_set_conn_backlight_level(unsigned int conn_id, unsigned int level,
				     unsigned int params, unsigned int params_flag)
{
	return 0;
}
EXPORT_SYMBOL(mtk_drm_set_conn_backlight_level);

unsigned int mtk_drm_get_conn_obj_id_from_idx(unsigned int disp_idx, int flag)
{
	return disp_idx;
}
EXPORT_SYMBOL(mtk_drm_get_conn_obj_id_from_idx);
