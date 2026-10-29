# SPDX-License-Identifier: GPL-2.0-only
#
# ares (MT6893) 4.19 battery and gauge framework, built as loadable modules.
#
# The 4.19 original used obj-y plus $(srctree) header paths that do not exist
# in the 6.12 device-module tree.  Includes now resolve relative to $(src).

subdir-ccflags-y += -I$(src)/../include
subdir-ccflags-y += -I$(src)/../include/mt-plat
subdir-ccflags-y += -I$(src)/../charger_ares


ares_mtk_battery-objs := mtk_battery.o mtk_power_misc.o \
	mtk_gauge_coulomb_service.o mtk_gauge_class.o \
	mtk_battery_recovery.o mtk_battery_core.o

obj-$(CONFIG_ARES_MTK_BATTERY) += ares_mtk_battery.o
obj-$(CONFIG_ARES_TI_GAUGE_BQ27Z561) += bq27z561_fg.o
