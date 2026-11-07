// SPDX-License-Identifier: GPL-2.0
/*
 * Thermal objects for the vendor thermal HAL.
 *
 * The HAL in this ROM is android.hardware.thermal-service.mediatek.  It parses
 * /vendor/etc/thermal_info_config.json and then resolves everything by name in
 * sysfs, as its own log states:
 *
 *   6 Sensors parsed successfully
 *   E pixel-thermal: Could not find mtktscpu in sysfs
 *   E pixel-thermal: Failed to initialize sensor map
 *   E pixel-thermal: Could not find mtk-cl-scg-off in sysfs
 *   E pixel-thermal: Failed to initialize cooling device map
 *   F pixel-thermal: ThermalHAL could not be initialized properly.
 *
 * Those objects are normally created by the 4.19 legacy thermal framework
 * (CONFIG_MTK_LEGACY_THERMAL), which this kernel does not carry, so the HAL
 * aborts, never registers android.hardware.thermal.IThermal/default, and
 * SystemServer blocks forever in AServiceManager_waitForService() while
 * starting HardwarePropertiesManagerService - the boot stops at the second
 * splash.
 *
 * In-tree LVTS cannot cover this yet: soc_temp_lvts is a module that depends on
 * mtk_peak_power_budget, which prune_unloadable.py drops because one of its own
 * dependencies has unresolved symbols, so the module and the zones it would
 * create never load.
 *
 * Register the same names the vendor config asks for.  Zones carry a trip and a
 * polling delay because the HAL sets the polling delay while attaching.
 * Temperatures are synthetic during bring-up (see zone_temp).
 */

#include <linux/err.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/thermal.h>
#include <linux/workqueue.h>

#define N_ZONES		4
#define N_COOLERS	88

static const char * const zone_names[N_ZONES] = {
	"mtktscpu",
	"mtktsbattery",
	"mtktsAP",
	"mtktsbtsmdpa",
};

static const char * const cooler_names[N_COOLERS] = {
	"mtktsbattery-sysrst",
	"mtk-cl-cam00",
	"mtk-cl-cam01",
	"mtk-cl-cam02",
	"mtk-cl-cam-urgent",
	"mtk-cl-kshutdown00",
	"mtk-cl-kshutdown01",
	"mtk-cl-kshutdown02",
	"mtk-cl-kshutdown03",
	"mtk-cl-kshutdown04",
	"mtk-cl-kshutdown05",
	"mtk-cl-kshutdown06",
	"mtk-cl-kshutdown07",
	"mtk-cl-shutdown00",
	"mtk-cl-shutdown01",
	"mtk-cl-shutdown02",
	"mtktsbuck-sysrst",
	"mtktsAP-sysrst",
	"mt6359dcxo-sysrst",
	"mt6359tsx-sysrst",
	"mt6359vcore-sysrst",
	"mt6359vgpu-sysrst",
	"mt6359vproc-sysrst",
	"mtktscharger-sysrst",
	"tzimgs0-sysrst",
	"tzimgs1-sysrst",
	"tzimgs2-sysrst",
	"tzimgs3-sysrst",
	"tzimgs4-sysrst",
	"tzimgs5-sysrst",
	"mtktspmic-sysrst",
	"mtktswmt-sysrst",
	"mtktswmt-pa1",
	"mtktswmt-pa2",
	"cpu_adaptive_0",
	"cpu_adaptive_1",
	"cpu_adaptive_2",
	"cpu00",
	"cpu01",
	"cpu02",
	"cpu03",
	"cpu04",
	"cpu05",
	"cpu06",
	"cpu07",
	"cpu08",
	"cpu09",
	"cpu10",
	"cpu11",
	"cpu12",
	"cpu13",
	"cpu14",
	"cpu15",
	"cpu16",
	"cpu17",
	"cpu18",
	"cpu19",
	"cpu20",
	"cpu21",
	"cpu22",
	"cpu23",
	"cpu24",
	"cpu25",
	"cpu26",
	"cpu27",
	"cpu28",
	"cpu29",
	"cpu30",
	"cpu31",
	"cpu32",
	"cpu33",
	"mtktscpu-sysrst",
	"mtk-cl-mutt00",
	"mtk-cl-mutt01",
	"mtk-cl-mutt02",
	"mtk-cl-mutt03",
	"mtk-cl-mutt04",
	"mtk-cl-mutt05",
	"mtk-cl-mutt06",
	"mtk-cl-mutt07",
	"mtk-cl-noIMS",
	"mtk-cl-mdoff",
	"mtk-cl-adp-mutt",
	"mtk-cl-tx-pwr00-nr",
	"mtk-cl-tx-pwr01-nr",
	"mtk-cl-tx-pwr02-nr",
	"mtk-cl-scg-off",
	"mtktspa-sysrst",
};

static struct thermal_zone_device *zones[N_ZONES];
static struct thermal_cooling_device *coolers[N_COOLERS];

static int zone_temp = 30000;	/* millidegree Celsius */
module_param(zone_temp, int, 0644);
MODULE_PARM_DESC(zone_temp, "Reported temperature for the compatibility zones");

static int compat_zone_get_temp(struct thermal_zone_device *tz, int *temp)
{
	*temp = zone_temp;
	return 0;
}

static const struct thermal_zone_device_ops compat_zone_ops = {
	.get_temp = compat_zone_get_temp,
};

static const struct thermal_trip compat_trips[] = {
	{ .temperature = 117000, .hysteresis = 2000, .type = THERMAL_TRIP_CRITICAL },
};

static int compat_cool_max(struct thermal_cooling_device *cdev, unsigned long *state)
{
	*state = 1;
	return 0;
}

static int compat_cool_cur(struct thermal_cooling_device *cdev, unsigned long *state)
{
	*state = 0;
	return 0;
}

static int compat_cool_set(struct thermal_cooling_device *cdev, unsigned long state)
{
	return 0;
}

static const struct thermal_cooling_device_ops compat_cool_ops = {
	.get_max_state = compat_cool_max,
	.get_cur_state = compat_cool_cur,
	.set_cur_state = compat_cool_set,
};

static void thermal_compat_verify(struct work_struct *work)
{
	int i;

	for (i = 0; i < N_ZONES; i++) {
		struct thermal_zone_device *tz;

		int t = 0;

		tz = thermal_zone_get_zone_by_name(zone_names[i]);
		if (IS_ERR(tz)) {
			pr_info("thermal-compat: verify %s -> not found (%ld)\n",
				zone_names[i], PTR_ERR(tz));
			continue;
		}
		if (thermal_zone_get_temp(tz, &t))
			pr_info("thermal-compat: verify %s -> found, temp unreadable\n",
				zone_names[i]);
		else
			pr_info("thermal-compat: verify %s -> found, temp %d\n",
				zone_names[i], t);
	}
}

static DECLARE_DELAYED_WORK(thermal_compat_work, thermal_compat_verify);

static int __init thermal_compat_init(void)
{
	int i, nz = 0, nc = 0;

	for (i = 0; i < N_ZONES; i++) {
		zones[i] = thermal_zone_device_register_with_trips(
				zone_names[i], compat_trips,
				ARRAY_SIZE(compat_trips), NULL, &compat_zone_ops,
				NULL, 1000, 1000);
		if (IS_ERR(zones[i])) {
			pr_err("thermal-compat: zone %s failed: %ld\n",
			       zone_names[i], PTR_ERR(zones[i]));
			zones[i] = NULL;
		} else {
			nz++;
		}
	}

	for (i = 0; i < N_COOLERS; i++) {
		coolers[i] = thermal_cooling_device_register(
				cooler_names[i], NULL, &compat_cool_ops);
		if (IS_ERR(coolers[i])) {
			pr_err("thermal-compat: cooler %s failed: %ld\n",
			       cooler_names[i], PTR_ERR(coolers[i]));
			coolers[i] = NULL;
		} else {
			nc++;
		}
	}

	pr_info("thermal-compat: %d/%d zones, %d/%d coolers\n",
		nz, N_ZONES, nc, N_COOLERS);

	schedule_delayed_work(&thermal_compat_work, 20 * HZ);
	return nz ? 0 : -ENODEV;
}

static void __exit thermal_compat_exit(void)
{
	int i;

	cancel_delayed_work_sync(&thermal_compat_work);

	for (i = 0; i < N_ZONES; i++)
		if (zones[i])
			thermal_zone_device_unregister(zones[i]);

	for (i = 0; i < N_COOLERS; i++)
		if (coolers[i])
			thermal_cooling_device_unregister(coolers[i]);
}

module_init(thermal_compat_init);
module_exit(thermal_compat_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Thermal zones and cooling devices expected by the vendor thermal HAL");
