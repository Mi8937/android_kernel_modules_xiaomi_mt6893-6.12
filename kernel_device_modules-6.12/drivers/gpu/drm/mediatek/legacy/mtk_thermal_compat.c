// SPDX-License-Identifier: GPL-2.0
/*
 * Thermal compatibility layer for the vendor thermal HAL.
 *
 * android.hardware.thermal-service.mediatek resolves its sensors by name
 * through /sys/class/thermal.  /vendor/etc/thermal_info_config.json asks for
 *
 *	mtktscpu, mtktsbattery, mtktsAP, mtktsbtsmdpa
 *
 * plus the matching MTK cooling devices.  Those objects come from the 4.19
 * legacy thermal framework (CONFIG_MTK_LEGACY_THERMAL), which this kernel does
 * not carry, so the kernel currently exposes no thermal zones at all.
 *
 * The HAL then fails with "ThermalHAL could not be initialized properly",
 * never registers android.hardware.thermal.IThermal/default, and SystemServer
 * blocks forever in AServiceManager_waitForService() while starting
 * HardwarePropertiesManagerService - the boot stops at the second splash.
 *
 * Register the zones and coolers under the expected names so the HAL can come
 * up.  Temperatures are synthetic while the real legacy thermal framework is
 * being ported; shim_temp (millidegrees) is writable at runtime.
 */

#include <linux/err.h>
#include <linux/module.h>
#include <linux/thermal.h>

#define SHIM_TZ_NUM	4
#define SHIM_COOL_NUM	10

static const char * const shim_tz_names[SHIM_TZ_NUM] = {
	"mtktscpu",
	"mtktsbattery",
	"mtktsAP",
	"mtktsbtsmdpa",
};

static const char * const shim_cool_names[SHIM_COOL_NUM] = {
	"mtk-cl-cam00",
	"mtk-cl-cam01",
	"mtk-cl-cam02",
	"mtk-cl-cam-urgent",
	"mtk-cl-kshutdown00",
	"mtk-cl-kshutdown01",
	"mtk-cl-kshutdown02",
	"mtk-cl-kshutdown03",
	"mtk-cl-kshutdown04",
	"mtktsbattery-sysrst",
};

static struct thermal_zone_device *shim_tz[SHIM_TZ_NUM];
static struct thermal_cooling_device *shim_cool[SHIM_COOL_NUM];

static int shim_temp = 30000;	/* millidegrees Celsius */
module_param(shim_temp, int, 0644);
MODULE_PARM_DESC(shim_temp, "Reported temperature for the compatibility zones");

static int shim_tz_get_temp(struct thermal_zone_device *tz, int *temp)
{
	*temp = shim_temp;
	return 0;
}

static const struct thermal_zone_device_ops shim_tz_ops = {
	.get_temp = shim_tz_get_temp,
};

static int shim_cool_max(struct thermal_cooling_device *cdev, unsigned long *s)
{
	*s = 1;
	return 0;
}

static int shim_cool_cur(struct thermal_cooling_device *cdev, unsigned long *s)
{
	*s = 0;
	return 0;
}

static int shim_cool_set(struct thermal_cooling_device *cdev, unsigned long s)
{
	return 0;
}

static const struct thermal_cooling_device_ops shim_cool_ops = {
	.get_max_state = shim_cool_max,
	.get_cur_state = shim_cool_cur,
	.set_cur_state = shim_cool_set,
};

int mtk_thermal_compat_init(void)
{
	int i, tz_ok = 0, cool_ok = 0;

	for (i = 0; i < SHIM_TZ_NUM; i++) {
		shim_tz[i] = thermal_tripless_zone_device_register(
				shim_tz_names[i], NULL, &shim_tz_ops, NULL);
		if (IS_ERR(shim_tz[i])) {
			pr_err("thermal-compat: zone %s failed: %ld\n",
			       shim_tz_names[i], PTR_ERR(shim_tz[i]));
			shim_tz[i] = NULL;
		} else {
			tz_ok++;
		}
	}

	for (i = 0; i < SHIM_COOL_NUM; i++) {
		shim_cool[i] = thermal_cooling_device_register(
				shim_cool_names[i], NULL, &shim_cool_ops);
		if (IS_ERR(shim_cool[i])) {
			pr_err("thermal-compat: cooler %s failed: %ld\n",
			       shim_cool_names[i], PTR_ERR(shim_cool[i]));
			shim_cool[i] = NULL;
		} else {
			cool_ok++;
		}
	}

	pr_info("thermal-compat: %d/%d zones, %d/%d coolers\n",
		tz_ok, SHIM_TZ_NUM, cool_ok, SHIM_COOL_NUM);
	return tz_ok ? 0 : -ENODEV;
}
