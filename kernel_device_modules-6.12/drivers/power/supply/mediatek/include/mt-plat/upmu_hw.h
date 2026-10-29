/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2021 MediaTek Inc.
 *
 * PMIC register names for the ares (MT6893 / MT6359P) power drivers.
 *
 * The 4.19 tree resolved PMIC register names through <mach/upmu_hw.h>, a
 * per-SoC file of ~39k lines covering every MT6359P register plus the
 * PMU_FLAGS_LIST_ENUM consumed by pmic_get_register_value().  The 6.12 tree
 * carries the same register set in <linux/mfd/mt6359p/registers.h>, but only
 * the registers its upstream consumers need.
 *
 * ares touches five registers.  Three of them are identical in both trees --
 * MT6359P_AUXADC_CON19 is 0x11b2 and MT6359P_BM_TOP_INT_STATUS0 is 0xc4a in
 * either header -- so this table introduces no new register semantics.  It
 * only gives those registers the names the 4.19 callers already use:
 *
 *   name                            4.19 source                 addr    mask   shift
 *   PMIC_HWCID                      MT6359_HWCID                0x0008  0xffff 0
 *   PMIC_AD_BATON_UNDET             MT6359_BATON_ANA_MON0       0x0e0a  0x0001 1
 *   PMIC_AUXADC_ADC_RDY_WAKEUP_CLR  MT6359_AUXADC_CON19         0x11b2  0x0001 0
 *   PMIC_AUXADC_ADC_RDY_PWRON_CLR   MT6359_AUXADC_CON19         0x11b2  0x0001 3
 *   PMIC_RG_INT_STATUS_FG_CUR_H     MT6359_BM_TOP_INT_STATUS0   0x0c4a  0x0001 2
 */

#ifndef __MT_PLAT_UPMU_HW_H__
#define __MT_PLAT_UPMU_HW_H__

#include <linux/mfd/mt6359p/registers.h>

/*
 * Names accepted by pmic_get_register_value()/pmic_set_register_value().
 *
 * 4.19 generated this from every entry of upmu_hw.h (24551 defines, ~1000
 * enumerators).  ares references four of them, so the list stops there
 * instead of dragging in the full PMU_FLAGS_LIST.
 */
enum PMU_FLAGS_LIST {
	PMIC_HWCID,
	PMIC_AD_BATON_UNDET,
	PMIC_AUXADC_ADC_RDY_WAKEUP_CLR,
	PMIC_AUXADC_ADC_RDY_PWRON_CLR,
	PMIC_RG_INT_STATUS_FG_CUR_H,
	PMU_FLAGS_LIST_MAX,
};
#define PMU_FLAGS_LIST_ENUM enum PMU_FLAGS_LIST

/* Field layout of one named register. */
struct upmu_reg_field {
	u16 addr;
	u16 mask;
	u8 shift;
};

/*
 * PMIC_RGS_BATON_UNDET is the pre-MT6359 name for the same bit and is only
 * reachable from the CONFIG_MTK_PMIC_CHIP_MT6358 branch, which ares never
 * takes.  pmic_is_battery_exist() folds both names onto
 * PMIC_AD_BATON_UNDET before it reaches the table.
 */

#endif /* __MT_PLAT_UPMU_HW_H__ */
