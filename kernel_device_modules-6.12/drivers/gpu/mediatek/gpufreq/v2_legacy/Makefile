#
# Copyright (C) 2019 MediaTek Inc.
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 2 as
# published by the Free Software Foundation.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
# See http://www.gnu.org/licenses/old-licenses/gpl-2.0.html for more details.
#

# ares: this file shipped with every line commented out, so gpufreq/v2_legacy
# produced no module at all and the whole GPU chain lost its gpufreq_* symbols.
# Restored for the wrapper and for mt6893 (the other SoCs stay out until they
# are needed).  gpufreq_v2_legacy.o exports all 15 gpufreq_* entry points that
# ged, mali and gpu_bm link against.
ccflags-y += -I$(DEVICE_MODULES_PATH)/include/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/gpu/mediatek/gpufreq/v2_legacy/include/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/gpu/mediatek/ged/include/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/gpu/mediatek/gpueb/include/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/gpu/mediatek/mt-plat/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/include/mt-plat/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/include/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/base/power/include/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/clk/mediatek/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/power_throttling/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/pbm/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/aee/aed/

ccflags-y += \
	-Wno-unused-variable \
	-Wno-unused-function

mtk_gpufreq_wrapper_legacy-y := \
	gpufreq_v2_legacy.o \
	gpufreq_history_legacy.o \
	gpufreq_debug_legacy.o

mtk_gpufreq_mt6893-y := \
	gpufreq_history_mt6893.o \
	gpuppm_legacy.o \
	gpufreq_mt6893.o

obj-$(CONFIG_MTK_GPU_SUPPORT) += mtk_gpufreq_wrapper_legacy.o

ifneq ($(wildcard $(src)/gpufreq_mt6893.c),)
ifneq ($(wildcard $(src)/gpufreq_history_mt6893.c),)
obj-$(CONFIG_MTK_GPU_MT6893_SUPPORT) += mtk_gpufreq_mt6893.o
endif
endif
