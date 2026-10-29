# SPDX-License-Identifier: GPL-2.0-only
#
# ares (MT6893) power stack.
#
# upmu.o is the PMIC access layer: it keeps the 4.19 pmic_* / upmu_* entry
# points and implements them on the 6.12 regmap and IIO providers.  The three
# subdirectories carry the 4.19 charger, battery and TI charge-pump drivers.

subdir-ccflags-y += -I$(src)/include
subdir-ccflags-y += -I$(src)/include/mt-plat
subdir-ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/typec/tcpc/inc
subdir-ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/usb/usb20
subdir-ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/power_throttling
subdir-ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/include

obj-$(CONFIG_ARES_POWER) += upmu.o mtk_battery_adc_intf.o

obj-y += battery_ares/
obj-y += charger_ares/
