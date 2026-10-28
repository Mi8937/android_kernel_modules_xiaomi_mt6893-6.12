/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Xiaomi hardware id (hwversion / hwc) interface for MediaTek SoCs.
 *
 * Parsed once from the kernel command line by the socinfo driver
 * ("hwversion=<product>.<major>.<minor> hwc=<country>") and exported to the
 * vendor modules that need the hardware revision.
 */
#ifndef _SOC_MEDIATEK_XIAOMI_SOCINFO_H_
#define _SOC_MEDIATEK_XIAOMI_SOCINFO_H_

int get_hw_product(void);
int get_hw_version_major(void);
int get_hw_version_minor(void);
char *get_hw_country(void);

#endif /* _SOC_MEDIATEK_XIAOMI_SOCINFO_H_ */
