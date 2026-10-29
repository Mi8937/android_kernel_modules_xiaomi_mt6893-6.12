# SPDX-License-Identifier: GPL-2.0-only
#
# ares (MT6893) TI charge pump chain, built as loadable modules.
#
# The 4.19 original compiled all three objects into one built-in unit and
# pulled tcpc headers from $(srctree)/drivers/misc/mediatek/typec/tcpc_ares/.
# In the 6.12 device-module tree the type-C port lives in
# drivers/misc/mediatek/typec/tcpc/, so that is the include path used here.

subdir-ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/typec/tcpc/inc
subdir-ccflags-y += -I$(src)/../mediatek/include
subdir-ccflags-y += -I$(src)/../mediatek/include/mt-plat

obj-$(CONFIG_ARES_BQ2597X) += bq2597x_charger.o
obj-$(CONFIG_ARES_CP_QC30) += cp_qc30.o
obj-$(CONFIG_ARES_USBPD_PM) += pd_policy_manager.o
