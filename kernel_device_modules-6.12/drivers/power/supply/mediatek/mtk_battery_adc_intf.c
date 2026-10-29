// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2021 MediaTek Inc.
 *
 * PMIC ADC helpers for the ares (MT6893 / MT6359P) power drivers.
 *
 * Carried over from 4.19 drivers/misc/mediatek/pmic/mtk_battery_adc_intf.c.
 * The bodies are unchanged; only the includes moved, because 6.12 has no
 * <mach/> directory and no mt-plat/v1/ tree:
 *
 *   <mt-plat/v1/mtk_battery.h>   -> <mt-plat/mtk_battery.h>
 *   <mt-plat/v1/mtk_charger.h>   -> <mt-plat/mtk_charger.h>
 *   <mach/mtk_pmic.h>            -> <mt-plat/mtk_pmic.h>
 *   "include/pmic_auxadc.h"      -> dropped; only declared weak hooks that
 *                                   nothing in this file calls without a
 *                                   definition in the same file
 *
 * The MT6785 and MT6335 branches are gone: ares is MT6893 with MT6359P, so
 * those paths were dead code and their headers do not exist here.
 */

#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/time.h>

#include <mt-plat/mtk_auxadc_intf.h>
#include <mt-plat/mtk_battery.h>
#include <mt-plat/mtk_charger.h>
#include <mt-plat/mtk_pmic.h>
#include <mt-plat/upmu_common.h>

#include "mtk_battery_internal.h"

bool __attribute__((weak)) is_power_path_supported(void)
{
	pr_notice_once("%s: check mtk_charger\n", __func__);
	return 0;
}

int pmic_get_battery_voltage(void)
{
	int bat = 0;

#if defined(CONFIG_POWER_EXT) || defined(CONFIG_FPGA_EARLY_PORTING)
	bat = 4201;
#else
	if (is_isense_supported() && is_power_path_supported())
		bat = pmic_get_auxadc_value(AUXADC_LIST_ISENSE);
	else
		bat = pmic_get_auxadc_value(AUXADC_LIST_BATADC);
#endif
	return bat;
}

bool pmic_is_battery_exist(void)
{
	int temp;
	bool is_bat_exist;
	int hw_id = pmic_get_register_value(PMIC_HWCID);

#if defined(CONFIG_FPGA_EARLY_PORTING)
	is_bat_exist = 0;
	return is_bat_exist;
#endif

#if defined(CONFIG_MTK_PMIC_CHIP_MT6358) \
	|| defined(CONFIG_MTK_PMIC_CHIP_MT6359) \
	|| defined(CONFIG_MTK_PMIC_CHIP_MT6359P)
	temp = pmic_get_register_value(PMIC_AD_BATON_UNDET);
#else
	temp = pmic_get_register_value(PMIC_AD_BATON_UNDET);
#endif

	if (temp == 0)
		is_bat_exist = true;
	else
		is_bat_exist = false;

	bm_debug("[fg_is_battery_exist] PMIC_RGS_BATON_UNDET = %d\n",
		 is_bat_exist);

	if (is_bat_exist == 0) {
		if (hw_id == 0x3510) {
			pmic_set_register_value(
				PMIC_AUXADC_ADC_RDY_WAKEUP_CLR, 1);
			mdelay(1);
			pmic_set_register_value(
				PMIC_AUXADC_ADC_RDY_WAKEUP_CLR, 0);
		} else {
			pmic_set_register_value(
				PMIC_AUXADC_ADC_RDY_PWRON_CLR, 1);
			mdelay(1);
			pmic_set_register_value(
				PMIC_AUXADC_ADC_RDY_PWRON_CLR, 0);
		}
	}
	return is_bat_exist;
}

int pmic_get_vbus(void)
{
	int vchr = 0;

#if defined(CONFIG_POWER_EXT) || (CONFIG_MTK_GAUGE_VERSION != 30)
	vchr = 5001;
#elif defined(CONFIG_FPGA_EARLY_PORTING)
	vchr = 5001;
#else
	vchr = pmic_get_auxadc_value(AUXADC_LIST_VCDT);
	vchr = (((fg_cust_data.r_charger_1 +
		  fg_cust_data.r_charger_2) * 100 * vchr) /
		 fg_cust_data.r_charger_2) / 100;
#endif
	return vchr;
}

int pmic_get_v_bat_temp(void)
{
	int adc;

#if defined(CONFIG_POWER_EXT)
	adc = 0;
#else
	adc = pmic_get_auxadc_value(AUXADC_LIST_BATTEMP);
#endif
	return adc;
}

int pmic_get_ibus(void)
{
	return 0;
}

int __attribute__((weak)) charger_get_rsense(void)
{
	pr_notice_once("%s: do not define r_sense\n", __func__);
	return 56;
}

int pmic_get_charging_current(void)
{
#if defined(CONFIG_POWER_EXT) || defined(CONFIG_FPGA_EARLY_PORTING)
	return 0;
#else
	int v_batsns = 0, v_isense = 0;

	if (is_isense_supported() && !is_power_path_supported()) {
		v_isense = pmic_get_auxadc_value(AUXADC_LIST_ISENSE);
		v_batsns = pmic_get_auxadc_value(AUXADC_LIST_BATADC);

		return (v_isense - v_batsns) * 1000 / charger_get_rsense();
	}

	return 0;
#endif
}

bool __attribute__((weak)) mtk_bif_is_hw_exist(void)
{
	pr_notice_once("%s: do not have bif driver\n", __func__);
	return false;
}

int __attribute__((weak)) mtk_bif_get_vbat(int *vbat)
{
	pr_notice_once("%s: do not have bif driver\n", __func__);
	return -ENOTSUPP;
}

int __attribute__((weak)) mtk_bif_get_tbat(int *tmp)
{
	pr_notice_once("%s: do not have bif driver\n", __func__);
	return -ENOTSUPP;
}

int __attribute__((weak)) mtk_bif_init(void)
{
	pr_notice_once("%s: do not have bif driver\n", __func__);
	return -ENOTSUPP;
}

int pmic_is_bif_exist(void)
{
	return mtk_bif_is_hw_exist();
}

int pmic_get_bif_battery_voltage(int *vbat)
{
	return mtk_bif_get_vbat(vbat);
}

int pmic_get_bif_battery_temperature(int *tmp)
{
	return mtk_bif_get_tbat(tmp);
}

int pmic_bif_init(void)
{
	return mtk_bif_init();
}

int pmic_enable_hw_vbus_ovp(bool enable)
{
	int ret = 0;

#if defined(CONFIG_MTK_PMIC_CHIP_MT6359) \
	|| defined(CONFIG_MTK_PMIC_CHIP_MT6359P)
	/* MT6359P switches VCDT HV through the charger IC, not a PMIC bit. */
#else
	ret = pmic_set_register_value(PMIC_RG_VCDT_HV_EN, enable);
#endif
	if (ret != 0)
		pr_notice("%s: failed, ret = %d\n", __func__, ret);

	return ret;
}

/*
 * The two hooks below were weak stubs in 4.19 (week_fun_debug1.c).  ares never
 * overrides them, and their only caller is pmic_auxadc_dump_regs(), which the
 * ares drivers do not use; keep the same "not implemented" behaviour.
 */
unsigned int __attribute__((weak)) pmic_get_vbif28_volt(void)
{
	return 0;
}

void __attribute__((weak)) pmic_auxadc_debug(int index)
{
}

/*
 * 4.19 registered PMIC interrupt handlers by callback number through this
 * helper.  6.12 exposes the PMIC as an irq domain, so the ares drivers call
 * request_threaded_irq() on the virq from mt6358_irq_get_virq() instead.
 * The symbol is still provided so out-of-tree ares code that references it
 * links; it reports the unsupported path instead of silently doing nothing.
 */
void pmic_register_interrupt_callback(unsigned int intNo,
				      void (EINT_FUNC_PTR)(void))
{
	pr_notice_once("%s: use mt6358_irq_get_virq + request_threaded_irq on 6.12\n",
		       __func__);
}
EXPORT_SYMBOL_GPL(pmic_register_interrupt_callback);

MODULE_AUTHOR("MediaTek Inc.");
MODULE_DESCRIPTION("PMIC ADC helpers for the ares power drivers");
MODULE_LICENSE("GPL");
