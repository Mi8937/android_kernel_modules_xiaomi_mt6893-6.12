# SPDX-License-Identifier: GPL-2.0

ifeq (m, $(CONFIG_DRM_MEDIATEK_DUMMY))
obj-$(CONFIG_DRM_MEDIATEK_DUMMY) += dummy_drm/
else ifeq (y, $(filter y, $(CONFIG_DRM_MEDIATEK_V2)))
obj-$(CONFIG_DEVICE_MODULES_DRM_MEDIATEK) += mediatek_v2/
obj-$(CONFIG_DEVICE_MODULES_DRM_MEDIATEK) += mediatek_v2/v1/
obj-$(CONFIG_DEVICE_MODULES_DRM_MEDIATEK) += mml/
else

# ares: mediatek_v2 disabled; the upstream sources are not present in this
# tree, the display driver is provided by legacy/ below.
endif

#obj-$(CONFIG_MTK_DPC) += dpc/

# Vendor 4.19 display driver port (independent of mediatek_v2)
obj-$(CONFIG_DRM_MEDIATEK_LEGACY_VENDOR) += legacy/
