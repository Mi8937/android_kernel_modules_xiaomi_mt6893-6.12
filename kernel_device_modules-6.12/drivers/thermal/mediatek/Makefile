ccflags-y += \
	-I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/include/mt-plat \
	-I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/include/ \
	-I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/sspm/v2 \
	-I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/mcupm/include \
	-I$(DEVICE_MODULES_PATH)/drivers/gpu/mediatek/gpufreq \
	-I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/connectivity/power_throttling \
	-I$(DEVICE_MODULES_PATH)/drivers/leds
CFLAGS_md_cooling.o := -I$(DEVICE_MODULES_PATH)/drivers/thermal
CFLAGS_soc_temp_lvts.o := -I$(DEVICE_MODULES_PATH)/drivers/thermal \
	-I$(srctree)/drivers/thermal
CFLAGS_vtskin_temp.o := -I$(DEVICE_MODULES_PATH)/drivers/thermal
CFLAGS_thermal_trace.o := -I$(DEVICE_MODULES_PATH)/drivers/thermal/mediatek

ifneq ($(CONFIG_MTK_GPU_LEGACY),y)
ifneq ($(CONFIG_MTK_TINYSYS_GPUEB_SUPPORT),)
ccflags-y += \
	-I$(DEVICE_MODULES_PATH)/drivers/gpu/mediatek/gpueb/include/
ccflags-y += -DGPU_POWERCHK
endif
endif

# ares: thermal_interface.c includes <gpufreq_v2.h> for the GPU
# pre-throttle path; the header lives in the GPU gpufreq tree.
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/gpu/mediatek/gpufreq
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/gpu/mediatek/gpufreq/v2/include
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/gpu/mediatek/gpufreq/v2_legacy/include

obj-$(CONFIG_MTK_SOC_THERMAL)	+= soc_temp.o
obj-$(CONFIG_MTK_SOC_THERMAL_LVTS)	+= soc_temp_lvts.o
#obj-$(CONFIG_MTK_MD_THERMAL)	+= md_cooling_all.o
#md_cooling_all-y 		+= md_cooling.o
#md_cooling_all-$(CONFIG_DEBUG_FS) += md_cooling_debugfs.o

#obj-$(CONFIG_MTK_THERMAL_TRACE) += thermal_trace.o

obj-$(CONFIG_MTK_THERMAL_IPI)	+= thermal_ipi.o

obj-$(CONFIG_MTK_THERMAL_INTERFACE)	+= thermal_interface.o

#obj-$(CONFIG_MTK_VTSKIN_THERMAL)	+= vtskin_temp.o

obj-$(CONFIG_MTK_FAN_THERMAL) += fan_cooling.o

obj-m += mtk_thermal_netlink.o

obj-m += mtk_thermal_compat.o
