/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2021 MediaTek Inc.
 *
 * PMIC access interface for the ares (MT6893 / MT6359P) power drivers.
 *
 * 4.19 split this across two layers: <mt-plat/upmu_common.h> declared the
 * pmic_* / upmu_* helpers, while each SoC's mach/upmu_hw.h supplied the
 * registers and pmic_wrap_* did the low-level access.  6.12 makes the PMIC a
 * standard MFD device, so register access goes through the regmap that
 * mt6397-core publishes on its children.  Only the helper prototypes survive
 * here; mtk_battery_adc_intf.c implements them with regmap on chip->regmap.
 *
 * Callers are unchanged: they include <mt-plat/upmu_common.h> and call the
 * same names as in 4.19.
 */

#ifndef __MT_PLAT_UPMU_COMMON_H__
#define __MT_PLAT_UPMU_COMMON_H__

#include <linux/regmap.h>

#include <mt-plat/upmu_hw.h>

/* Regmap used for every PMIC register access on this chip family. */
int upmu_set_regmap(struct regmap *map);
struct regmap *upmu_get_regmap(void);

unsigned short pmic_get_register_value(PMU_FLAGS_LIST_ENUM flagname);
unsigned short pmic_set_register_value(PMU_FLAGS_LIST_ENUM flagname,
				       unsigned int val);

/* Direct field access for registers that have no enumerator. */
unsigned int pmic_config_interface(unsigned int RegNum, unsigned int val,
				   unsigned int MASK, unsigned int SHIFT);
unsigned int pmic_read_interface(unsigned int RegNum, unsigned int *val,
				 unsigned int MASK, unsigned int SHIFT);

bool pmic_is_bif_exist(void);
bool pmic_is_battery_exist(void);
int pmic_get_battery_voltage(void);
int pmic_get_bif_battery_voltage(void);
int pmic_get_v_bat_temp(void);
int pmic_get_vbus(void);
int pmic_get_ibus(void);
int pmic_get_charging_current(void);
int pmic_enable_hw_vbus_ovp(bool enable);

/*
 * Charger-present status: upmu_get_rgs_chrdet() is the raw hardware bit,
 * upmu_is_chr_det() the same value as a bool, pmic_chrdet_status() the
 * cached view the charger consumers poll.
 */
unsigned int upmu_get_rgs_chrdet(void);
bool upmu_is_chr_det(void);
int pmic_chrdet_status(void);

int pmic_enable_interrupt(unsigned int irq, bool enable);

/*
 * 4.19 registered PMIC interrupt handlers by callback number.  6.12 exposes
 * the PMIC as an irq domain, so the ares drivers move to
 * mt6358_irq_get_virq() + request_threaded_irq(); this keeps the symbol for
 * any remaining caller and reports the unsupported path.
 */
void pmic_register_interrupt_callback(unsigned int intNo,
				      void (EINT_FUNC_PTR)(void));

/* Weak hooks that were stubs in 4.19 (week_fun_debug1.c). */
unsigned int pmic_get_vbif28_volt(void);
void pmic_auxadc_debug(int index);

#endif /* __MT_PLAT_UPMU_COMMON_H__ */
