# SPDX-License-Identifier: GPL-2.0-only
#
# ares (MT6893) 4.19 charger framework, built as loadable modules.
#
# The 4.19 original compiled this directory into vmlinux with obj-y and pulled
# headers from $(srctree)/drivers/misc/mediatek/.  In the 6.12 device-module
# tree those paths do not exist; the ares copies live under
# drivers/power/supply/mediatek/, so the include paths are rewritten to
# $(src)/.. and the module is emitted as a ko.

subdir-ccflags-y += -I$(src)/../include
subdir-ccflags-y += -I$(src)/../include/mt-plat
subdir-ccflags-y += -I$(src)/../battery_ares

ares_mtk_charger-objs := charger_class.o mtk_charger.o mtk_switch_charging.o \
	mtk_pdc_intf.o mtk_chg_type_det.o mtk_pe40_intf.o mtk_linear_charging.o \
	adapter_class.o mtk_pd_adapter.o mtk_switch_charging2.o mtk_intf.o \
	mtk_pe40.o mtk_pdc.o

obj-$(CONFIG_ARES_MTK_CHARGER) += ares_mtk_charger.o

obj-$(CONFIG_MTK_DUAL_CHARGER_SUPPORT) += mtk_dual_switch_charging.o
obj-$(CONFIG_ARES_MTK_PUMP_EXPRESS_PLUS_SUPPORT) += mtk_pe_intf.o
obj-$(CONFIG_MTK_PUMP_EXPRESS_PLUS_20_SUPPORT) += mtk_pe20_intf.o
obj-$(CONFIG_MTK_PUMP_EXPRESS_50_SUPPORT) += mtk_pe50_intf.o mtk_pe50.o
# The four PPS objects form one module.  In 4.19 they were obj-y and merged
# into vmlinux, so only prop_chgalgo_class.c carried module_init/exit; as a ko
# each .o would need its own entry point, so they are linked together here.
ares_prop_chgalgo-objs := prop_chgalgo_class.o pca_pps_ta.o \
			  pca_mtk_chg.o pca_dv2_algo.o
obj-$(CONFIG_RT_PROP_CHGALGO) += ares_prop_chgalgo.o
obj-$(CONFIG_ARES_CHARGER_RT9465) += rt9465.o
obj-$(CONFIG_CHARGER_RT9466) += rt9466.o
obj-$(CONFIG_CHARGER_RT9458) += rt9458.o
obj-$(CONFIG_CHARGER_RT9467) += rt9467.o
obj-$(CONFIG_CHARGER_RT9471) += rt9471.o
obj-$(CONFIG_ARES_CHARGER_RT9759) += rt9759.o
obj-$(CONFIG_CHARGER_HL7005) += hl7005.o
obj-$(CONFIG_CHARGER_BQ25601) += bq25601.o
obj-$(CONFIG_LOAD_SWITCH_RT9750) += rt9750.o
obj-$(CONFIG_CHARGER_MT6362) += mt6362-chg.o
obj-$(CONFIG_ARES_XMUSB350) += xmusb350.o
