/* SPDX-License-Identifier: GPL-2.0 */
/*
 * The 4.19 display driver includes <drm/drmP.h>, which was removed from the
 * kernel in 5.5.  Pull in the individual headers that drmP.h used to provide.
 */
#ifndef __MTK_LEGACY_DRM_COMPAT_H
#define __MTK_LEGACY_DRM_COMPAT_H

#include <drm/drm_atomic.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_atomic_uapi.h>
#include <drm/drm_blend.h>
#include <drm/drm_bridge.h>
#include <drm/drm_connector.h>
#include <drm/drm_crtc.h>
#include <drm/drm_crtc_helper.h>
#include <drm/drm_device.h>
#include <drm/drm_drv.h>
#include <drm/drm_encoder.h>
#include <drm/drm_fb_helper.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_gem.h>
#include <drm/drm_gem_dma_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_managed.h>
#include <drm/drm_modes.h>
#include <drm/drm_modeset_helper_vtables.h>
#include <drm/drm_plane.h>
#include <drm/drm_print.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_property.h>
#include <drm/drm_vblank.h>


/*
 * drm_format_plane_cpp() was removed in 6.x; derive it from drm_format_info()
 * the same way the old helper did.
 */
static inline int mtk_legacy_format_plane_cpp(u32 format, int plane)
{
	const struct drm_format_info *info = drm_format_info(format);

	if (!info || plane < 0 || plane >= info->num_planes)
		return 0;

	return info->cpp[plane];
}

#define drm_format_plane_cpp(format, plane) \
	mtk_legacy_format_plane_cpp((format), (plane))

/* DRM_PLANE_HELPER_NO_SCALING was renamed when the helpers were introduced. */
#ifndef DRM_PLANE_HELPER_NO_SCALING
#define DRM_PLANE_HELPER_NO_SCALING DRM_PLANE_NO_SCALING
#endif

#include "mtk_dprec_shim.h"

/* 4.19 kernel header; mediatek_v2/mi_disp keeps the same definitions but
 * the legacy display core includes it directly. */
#include "mi_disp_notifier.h"

#include <linux/delay.h>
#include <linux/sched/clock.h>
#include <linux/time.h>
#include <linux/time_types.h>
#include <linux/timekeeping.h>

/* Symbols the 4.19 display driver expects from vendor headers. */
#define PM_QOS_DISP_FREQ	0
#define HW_LP			1
#define SRCLKEN0		0
#define SRCLKEN2		1

static inline int pmic_ldo_vio18_lp(int src, int on, int lp, int mode)
{
	return 0;
}

static inline void set_swpm_disp_active(bool active) { }



/*
 * struct timeval is no longer available to kernel code.  The 4.19 driver only
 * uses it to hold vblank timestamps, so a compatible definition plus a
 * do_gettimeofday() shim are enough.
 */
#ifndef __kernel_timeval_defined
#define __kernel_timeval_defined
struct timeval {
	long tv_sec;
	long tv_usec;
};
#endif

static inline void mtk_legacy_gettimeofday(struct timeval *tv)
{
	struct timespec64 ts;

	ktime_get_real_ts64(&ts);
	tv->tv_sec = ts.tv_sec;
	tv->tv_usec = ts.tv_nsec / 1000;
}

#define do_gettimeofday(tv) mtk_legacy_gettimeofday(tv)

#ifndef VIRTUAL_DISP
#define VIRTUAL_DISP 2
#endif
#ifndef MAX_FREQ_STEP
#define MAX_FREQ_STEP 5
#endif
#ifndef DRIVER_PRIME
#define DRIVER_PRIME 0
#endif



#include <linux/vmalloc.h>

#define PM_QOS_MM_FREQ_DEFAULT_VALUE	0

static inline void timeval_to_ktime_shim(struct timeval tv) { }
#define timeval_to_ktime(tv) (ktime_set((tv).tv_sec, (tv).tv_usec * 1000))
#define ktime_to_timeval(kt) ({ struct timeval __tv; \
	__tv.tv_sec = ktime_divns((kt), NSEC_PER_SEC); \
	__tv.tv_usec = (ktime_to_ns((kt)) % NSEC_PER_SEC) / 1000; __tv; })

static inline int get_virtual_port(int id) { return 0; }

static inline int mmdvfs_qos_get_freq_steps(int id, ...) { return 0; }

#define disp_dbg_init(...) 0
#define disp_dbg_deinit(...) do { } while (0)



/* LFR debug knobs: not present in 6.12, return neutral values. */
static inline int mtk_dbg_get_lfr_dbg_value(void) { return 0; }
static inline int mtk_dbg_get_lfr_mode_value(void) { return 0; }
static inline int mtk_dbg_get_lfr_type_value(void) { return 0; }
static inline int mtk_dbg_get_lfr_enable_value(void) { return 0; }
static inline int mtk_dbg_get_lfr_vse_dis_value(void) { return 0; }
static inline int mtk_dbg_get_lfr_skip_num_value(void) { return 0; }

/* arm64 virtual counter read (arch_counter_get_cntvct() is not exported). */
static inline u64 mtk_legacy_cntvct(void)
{
	u64 v;

	asm volatile("mrs %0, cntvct_el0" : "=r" (v));
	return v;
}
#define arch_counter_get_cntvct() mtk_legacy_cntvct()


#define disp_dbg_probe(...) 0
static inline int dsi_panel_fps_count(void *p, ...) { return 0; }
static inline int dsi_panel_set_disp_param(void *p, ...) { return 0; }


/* Provided by the port stubs; declared here for the display core. */
struct drm_crtc;
struct drm_crtc *mtkfb_get_drmcrtc(void);

/*
 * Bring-up marker: printk() to a console is asynchronous, so a hard hang can
 * lose the last messages.  Give the console a moment to drain after each
 * marker so the diagnostics survive a GCE/hardware stall.
 */
/* Removed in 6.12: ioctls are unlocked by default now. */
#ifndef DRM_UNLOCKED
#define DRM_UNLOCKED 0
#endif

/*
 * Use KERN_EMERG so the marker survives even when everything else is drowned
 * out: /proc/sys/kernel/printk can be set to "1 ..." so only these lines reach
 * the console (and therefore the pstore console-ramoops buffer).
 */
/*
 * Bring-up tracing is disabled now that the DRM path works.  It used to
 * print at emergency level and sleep 2 ms per call.
 */
#define ARES_MARK(...) do { } while (0)

#endif /* __MTK_LEGACY_DRM_COMPAT_H */
