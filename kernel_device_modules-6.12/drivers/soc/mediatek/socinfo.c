// SPDX-License-Identifier: GPL-2.0-only
/*
 * Xiaomi hardware id interface for MediaTek SoCs.
 *
 * Parses "hwversion=<product>.<major>.<minor>" and "hwc=<country>" out of the
 * kernel command line and exports the result to the vendor modules.
 *
 * Imported from the 4.19 ares tree (drivers: soc: Import Xiaomi changes).
 */
#include <linux/export.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/of.h>
#include <linux/module.h>
#include <linux/string.h>
#include <linux/types.h>

#include <soc/mediatek/socinfo.h>

#define HWID_TAG		"[xiaomi socinfo]: "
#define HWINFO_CMDLINE		"hwversion="
#define HWCOUNTRY_CMDLINE	"hwc="

#define HWID_COUNTRY_MAX	16

struct xiaomi_socinfo {
	int hw_product;
	int hw_version_major;
	int hw_version_minor;
	char country[HWID_COUNTRY_MAX];
};

static struct xiaomi_socinfo socinfo;

int get_hw_product(void)
{
	return socinfo.hw_product;
}
EXPORT_SYMBOL(get_hw_product);

int get_hw_version_major(void)
{
	return socinfo.hw_version_major;
}
EXPORT_SYMBOL(get_hw_version_major);

int get_hw_version_minor(void)
{
	return socinfo.hw_version_minor;
}
EXPORT_SYMBOL(get_hw_version_minor);

char *get_hw_country(void)
{
	return socinfo.country;
}
EXPORT_SYMBOL(get_hw_country);

static void socinfo_struct_init(void)
{
	socinfo.hw_product = -1;
	socinfo.hw_version_major = -1;
	socinfo.hw_version_minor = -1;
	memset(socinfo.country, 0, sizeof(socinfo.country));
}


/*
 * saved_command_line is not exported to modules on 6.12; read the same string
 * from the device tree like the other vendor modules do.
 */
static const char *socinfo_bootargs(void)
{
	struct device_node *np;
	const char *args = NULL;

	np = of_find_node_by_path("/chosen");
	if (np) {
		args = of_get_property(np, "bootargs", NULL);
		of_node_put(np);
	}

	return args ? args : "";
}

static int __init socinfo_init(void)
{
	const char *cmdline = socinfo_bootargs();
	const char *hwversion_ptr = strstr(cmdline, HWINFO_CMDLINE);
	const char *hwcountry_ptr = strstr(cmdline, HWCOUNTRY_CMDLINE);
	int n;

	socinfo_struct_init();

	if (hwversion_ptr) {
		n = sscanf(hwversion_ptr, HWINFO_CMDLINE "%d.%d.%d",
			   &socinfo.hw_product, &socinfo.hw_version_major,
			   &socinfo.hw_version_minor);
		if (n == 3) {
			pr_info("%s hw_product = %d, hw_version_major = %d, hw_version_minor = %d\n",
				HWID_TAG, socinfo.hw_product,
				socinfo.hw_version_major, socinfo.hw_version_minor);
		} else {
			pr_info("%s can not get hwversion info for detail!\n",
				HWID_TAG);
			socinfo_struct_init();
		}
	} else {
		pr_info("%s can not get hwversion info from cmdline\n", HWID_TAG);
	}

	if (hwcountry_ptr) {
		sscanf(hwcountry_ptr, HWCOUNTRY_CMDLINE "%15s", socinfo.country);
		socinfo.country[HWID_COUNTRY_MAX - 1] = '\0';
		pr_info("%s hwc = %s\n", HWID_TAG, socinfo.country);
	} else {
		pr_info("%s can not get hwcountry info from cmdline\n", HWID_TAG);
	}

	return 0;
}
module_init(socinfo_init);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Xiaomi HWID interface");
