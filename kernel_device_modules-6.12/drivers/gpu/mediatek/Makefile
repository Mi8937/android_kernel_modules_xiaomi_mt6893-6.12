#
# Copyright (C) 2015 MediaTek Inc.
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 2 as
# published by the Free Software Foundation.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#

# ares (MT6893): the platform name selects platform/<name>/ inside the DDK
# and produces -DCONFIG_GPU_MT6893.  Set it here so the build does not
# depend on CONFIG_MTK_PLATFORM being present in the fragment.
MTK_PLATFORM ?= mt6893
export MTK_PLATFORM

ifneq ($(CONFIG_MTK_GPU_VERSION),"")
MTK_GPU_VERSION = $(subst ",,$(CONFIG_MTK_GPU_VERSION))

$(info [MTK GPU] MTK_GPU_VERSION = $(MTK_GPU_VERSION))

ifneq ($(CONFIG_MTK_PLATFORM),)
export MTK_PLATFORM = $(subst ",,$(CONFIG_MTK_PLATFORM))
else ifneq ($(word 4,$(MTK_GPU_VERSION)),)
export MTK_PLATFORM = $(word 4,$(MTK_GPU_VERSION))
endif

ifeq ($(MTK_PLATFORM),mt6873)
subdir-ccflags-y += -DCONFIG_GPU_MT6873
else ifeq ($(MTK_PLATFORM),mt6893)
subdir-ccflags-y += -DCONFIG_GPU_MT6893
else ifeq ($(MTK_PLATFORM),mt6853)
subdir-ccflags-y += -DCONFIG_GPU_MT6853
else ifeq ($(MTK_PLATFORM),mt6768)
subdir-ccflags-y += -DCONFIG_GPU_MT6768
else ifeq ($(MTK_PLATFORM),mt6877)
subdir-ccflags-y += -DCONFIG_GPU_MT6877
else ifeq ($(MTK_PLATFORM),mt6761)
subdir-ccflags-y += -DCONFIG_GPU_MT6761
else ifeq ($(MTK_PLATFORM),mt6765)
subdir-ccflags-y += -DCONFIG_GPU_MT6765
else ifeq ($(MTK_PLATFORM),mt6781)
subdir-ccflags-y += -DCONFIG_GPU_MT6781
else ifeq ($(MTK_PLATFORM),mt6853)
subdir-ccflags-y += -DCONFIG_GPU_MT6853
else ifeq ($(MTK_PLATFORM),mt6833)
subdir-ccflags-y += -DCONFIG_GPU_MT6833
else ifeq ($(MTK_PLATFORM),mt6789)
subdir-ccflags-y += -DCONFIG_GPU_MT6789
endif
endif

ifneq ($(CONFIG_MTK_GPU_SUPPORT),)
    obj-y += ged/
    obj-y += gpufreq/
    obj-y += gpu_bm/
    obj-y += gpu_iommu/
    obj-y += gpueb/
    obj-y += gpu_pdma/
    obj-y += hal/
    # ares: the DDK lives in mali-valhall/ (base/arm + gpu/arm/midgard),
    # the 6.12 layout, not the 4.19 gpu_mali/ tree.
    subdir-ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/gpu/mediatek/mt-plat
    obj-y += mali-valhall/

ifneq ($(CONFIG_MTK_GPU_VERSION),"")
# GPU R5P0
ifeq ($(CONFIG_MTK_GPU_R5P0),y)
    obj-y += $(subst ",,$(CONFIG_MTK_PLATFORM))/
else ifneq ($(word 1,$(MTK_GPU_VERSION)),)
    obj-y += gpu_$(word 1,$(MTK_GPU_VERSION))/
else ifneq ($(CONFIG_MTK_PLATFORM),)
ifneq ($(wildcard $(srctree)/$(src)/$(subst ",,$(CONFIG_MTK_PLATFORM))/Makefile),)
    obj-y += $(subst ",,$(CONFIG_MTK_PLATFORM))/
endif
endif
endif

endif
