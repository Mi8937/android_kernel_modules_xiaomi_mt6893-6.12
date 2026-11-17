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
#subdir-ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/aee/mrdump/
#subdir-ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/mtprof/
#subdir-ccflags-y += -I$(srctree)/kernel/

#obj-$(CONFIG_MTK_DRAM_LOG_STORE) += log_store.o

# xaga: platform module wiring
# Disabled: this module takes its SRAM window from a /chosen property
# that the bootloader does not provide on this platform.  init then maps
# address 0, the magic check fails, and the driver keeps a NULL header
# while its PM notifier stays registered, so the first suspend crashes.
# No module links against its exported symbols.
# obj-m += log_store.o
