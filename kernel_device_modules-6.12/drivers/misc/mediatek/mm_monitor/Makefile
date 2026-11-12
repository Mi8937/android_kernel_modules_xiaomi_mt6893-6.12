# SPDX-License-Identifier: GPL-2.0
# xaga: platform module wiring (alps BUILD.bazel mtk-mm-monitor-controller +
# mm-monitor-platform-mt6895; exports mtk_mmmc_* for mmqos-common)
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/iommu/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/iommu/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/include/
ccflags-y += -I$(src)

obj-m += mtk-mm-monitor-controller.o
# ares: 这一份全是空实现(全部 return 0 / return), 但 mtk-mm-monitor-controller
# 要它导出 8 个符号(get_mmmc_subsys_max / get_power_domains / emi_moniter_settings ...),
# 否则整个 mmqos -> mediatek-drm -> panel 链都加载不了(ares 4.19 侧根本没有 mm_monitor,
# 所以空实现就是正确语义)。原来这里用 CONFIG_MTK_BOARD_MT6893 关掉了, 是错的。
obj-m += mm-monitor-platform-mt6895.o
