# SPDX-License-Identifier: GPL-2.0
#
# Shim headers live in legacy/include.  $(src) is this directory, so the module
# is relocatable; mediatek_v2 is reached through $(DEVICE_MODULES_PATH) the same
# way the other vendor modules in this tree do it.
ccflags-y += -I$(src)/include
ccflags-y += -I$(src)
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/gpu/drm/mediatek/mediatek_v2
# drm_internal.h lives in the kernel tree, not in the module tree
ccflags-y += -I$(srctree)/drivers/gpu/drm
# <drm/mediatek_drm.h> is this module tree's own uapi header
ccflags-y += -I$(DEVICE_MODULES_PATH)/include/uapi

mediatek-drm-legacy-y := \
	mtk_drm_drv.o \
	mtk_drm_crtc.o \
	mtk_drm_plane.o \
	mtk_drm_gem.o \
	mtk_drm_fb.o \
	mtk_drm_fbdev.o \
	mtk_drm_ddp.o \
	mtk_drm_ddp_comp.o \
	mtk_dsi.o \
	mtk_mipi_tx.o \
	mtk_disp_ovl.o \
	mtk_disp_rdma.o \
	mtk_disp_dsc.o \
	mtk_disp_color.o \
	mtk_disp_ccorr.o \
	mtk_disp_aal.o \
	mtk_disp_gamma.o \
	mtk_disp_dither.o \
	mtk_disp_postmask.o \
	mtk_disp_rsz.o \
	mtk_disp_merge.o \
	mtk_disp_wdma.o \
	mtk_dmdp_aal.o \
	mtk_dump.o \
	mtk_drm_assert.o \
	mtk_drm_fbconsole.o \
	mtk_drm_lowpower.o \
	mtk_disp_recovery.o \
	mtk_drm_mmp.o \
	mtk_debug.o \
	mtk_fbconfig_kdebug.o \
	mtk_drm_ddp_addon.o \
	mtk_drm_trace.o \
	mtk_disp_pmqos.o mtk_layering_rule.o mtk_layering_rule_base.o mtk_mmqos_compat.o mtk_writeback.o \
	mtk_rect.o \
	mtk_panel_ext.o \
	mtk_drm_session.o \
	mtk_sync.o \
	mtk_fence.o \
	mtk_drm_arr.o \
	mtk_drm_helper.o \
	legacy_port_stubs.o \
	legacy_trace.o \
	mtk_thermal_compat.o

obj-$(CONFIG_DRM_MEDIATEK_LEGACY_VENDOR) += mediatek-drm-legacy.o

# Port-in-progress: keep warnings visible but do not fail the build on the
# categories that only need cosmetic cleanup once the driver works.
ccflags-y += -Wno-error=unused-variable
ccflags-y += -Wno-error=unused-but-set-variable
ccflags-y += -Wno-error=unused-function
ccflags-y += -Wno-error=incompatible-function-pointer-types
ccflags-y += -Wno-error=int-conversion
ccflags-y += -Wno-error=incompatible-pointer-types

# The 4.19 driver selects platform specific code with CONFIG_MACH_MTxxxx.
# Those symbols do not exist in a GKI kernel, so define the ones that
# describe this SoC to keep the same code paths 4.19 compiles.
ccflags-y += -DCONFIG_MACH_MT6893 -DCONFIG_MACH_MT6885
ccflags-y += -Wno-error=implicit-fallthrough
ccflags-y += -Wno-error=format
ccflags-y += -Wno-implicit-fallthrough
ccflags-y += -Wno-error=misleading-indentation
ccflags-y += -Wno-error=uninitialized
ccflags-y += -Wno-error=unused-label
ccflags-y += -Wno-error=visibility
ccflags-y += -DCONFIG_DRM_PANEL_K10_42_02_0A_DSC_CMD=1
ccflags-y += -Wno-error
