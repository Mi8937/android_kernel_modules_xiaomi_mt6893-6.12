#
# Makefile for ST21NFC
#

ccflags-$(CONFIG_NFC_ST21NFC) += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/include/mt-plat
obj-$(CONFIG_NFC_ST21NFC) += st21nfc.o
ccflags-$(CONFIG_NFC_DEBUG) := -DDEBUG

# 6.12 removed clk_buf_ctrl()/CLK_BUF_NFC from the clkbuf driver
ccflags-$(CONFIG_NFC_ST21NFC) += -DNO_MTK_CLK_MANAGEMENT
