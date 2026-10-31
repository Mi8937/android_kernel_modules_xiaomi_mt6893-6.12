# SPDX-License-Identifier: GPL-2.0

ifdef CONFIG_GRT_HYPERVISOR
obj-$(CONFIG_MFD_MT6685)	+= hyp-mt6685-core.o
obj-$(CONFIG_MFD_MTK_SPMI_PMIC)	+= hyp-mtk-spmi-pmic.o
endif

obj-$(CONFIG_REGULATOR_MT6362)	+= mt6362-core.o

# xaga: platform module wiring
obj-m += mt6375.o

# xaga: platform module wiring
obj-m += mt6685-audclk.o

# xaga: platform module wiring
obj-m += mt6685-core.o

# xaga: platform module wiring
obj-m += mtk-spmi-pmic.o

# r315 (ares): MT6359P PMIC 的 MFD 父驱动 —— 缺失导致 mt6359p-regulator
# 平台设备从不被创建，ldo-vemc 没有提供者，ufshci/mmc 永久 deferred probe。
# 三个 .o 合成一个模块，避免 modules.load 字母序造成的符号解析顺序问题。
obj-$(CONFIG_DEVICE_MODULES_MFD_MT6397) += mt6397-mfd.o
mt6397-mfd-objs := mt6397-core.o mt6397-irq.o mt6358-irq.o

# MT6360 SubPMIC core (regulator/charger/tcpc/led children)
obj-$(CONFIG_DEVICE_MODULES_MFD_MT6360) += mt6360-core.o
