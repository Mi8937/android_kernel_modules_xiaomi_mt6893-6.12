// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2021 MediaTek Inc.
 *
 * PMIC access layer for the ares (MT6893 / MT6359P) power drivers.
 *
 * In 4.19 this lived in drivers/misc/mediatek/pmic/: upmu.c implemented
 * pmic_get_register_value()/pmic_set_register_value() over pmic_wrap,
 * mtk_battery_adc_intf.c implemented the battery ADC helpers, and the
 * register names came from <mach/upmu_hw.h>.
 *
 * 6.12 makes the PMIC an MFD device whose children inherit chip->regmap from
 * mt6397-core, and routes PMIC ADC channels through the standard IIO
 * provider.  This file keeps the 4.19 entry points and their semantics and
 * re-implements the bodies on those two mechanisms.
 *
 * Every address below is taken from <linux/mfd/mt6359p/registers.h>, so no
 * register number is transcribed by hand.
 */

#include <linux/device.h>
#include <linux/err.h>
#include <linux/iio/consumer.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>

#include <linux/mfd/mt6359p/registers.h>

#include <mt-plat/mtk_auxadc_intf.h>
#include <mt-plat/upmu_common.h>

/*
 * Field layout per named register.
 *
 * Address, mask and shift for PMIC_HWCID, PMIC_AD_BATON_UNDET and
 * PMIC_AUXADC_ADC_RDY_PWRON_CLR come straight from the 6.12 header; they
 * match the 4.19 upmu_hw.h values recorded in <mt-plat/upmu_hw.h>.
 *
 * Two entries have no 6.12 enum of their own:
 *
 *   PMIC_AUXADC_ADC_RDY_WAKEUP_CLR shares register 0x11b2 with
 *   PMIC_AUXADC_ADC_RDY_PWRON_CLR and sits at bit 0, exactly as in 4.19
 *   (MT6359_AUXADC_CON19, shift 0).
 *
 *   PMIC_RG_INT_STATUS_FG_CUR_H is bit 2 of MT6359_BM_TOP_INT_STATUS0,
 *   which 6.12 exposes as MT6359P_BM_TOP_INT_STATUS0 = 0xc4a.
 */
static const struct upmu_reg_field upmu_fields[PMU_FLAGS_LIST_MAX] = {
	[PMIC_HWCID] = {
		.addr = PMIC_HWCID_ADDR,
		.mask = PMIC_HWCID_MASK,
		.shift = PMIC_HWCID_SHIFT,
	},
	[PMIC_AD_BATON_UNDET] = {
		.addr = PMIC_AD_BATON_UNDET_ADDR,
		.mask = PMIC_AD_BATON_UNDET_MASK,
		.shift = PMIC_AD_BATON_UNDET_SHIFT,
	},
	[PMIC_AUXADC_ADC_RDY_WAKEUP_CLR] = {
		.addr = MT6359P_AUXADC_CON19,
		.mask = 0x1,
		.shift = 0,
	},
	[PMIC_AUXADC_ADC_RDY_PWRON_CLR] = {
		.addr = PMIC_AUXADC_ADC_RDY_PWRON_CLR_ADDR,
		.mask = PMIC_AUXADC_ADC_RDY_PWRON_CLR_MASK,
		.shift = PMIC_AUXADC_ADC_RDY_PWRON_CLR_SHIFT,
	},
	[PMIC_RG_INT_STATUS_FG_CUR_H] = {
		.addr = MT6359P_BM_TOP_INT_STATUS0,
		.mask = 0x1,
		.shift = 2,
	},
};

static struct regmap *upmu_map;
static DEFINE_MUTEX(upmu_lock);

int upmu_set_regmap(struct regmap *map)
{
	if (IS_ERR_OR_NULL(map))
		return -EINVAL;

	upmu_map = map;
	return 0;
}
EXPORT_SYMBOL_GPL(upmu_set_regmap);

struct regmap *upmu_get_regmap(void)
{
	return upmu_map;
}
EXPORT_SYMBOL_GPL(upmu_get_regmap);

unsigned int pmic_config_interface(unsigned int RegNum, unsigned int val,
				   unsigned int MASK, unsigned int SHIFT)
{
	int ret;

	if (!upmu_map)
		return (unsigned int)-ENODEV;

	mutex_lock(&upmu_lock);
	ret = regmap_update_bits(upmu_map, RegNum, MASK << SHIFT,
				 (val & MASK) << SHIFT);
	mutex_unlock(&upmu_lock);

	return ret ? (unsigned int)ret : 0;
}
EXPORT_SYMBOL_GPL(pmic_config_interface);

unsigned int pmic_read_interface(unsigned int RegNum, unsigned int *val,
				 unsigned int MASK, unsigned int SHIFT)
{
	unsigned int reg_val = 0;
	int ret;

	if (!val)
		return (unsigned int)-EINVAL;
	if (!upmu_map)
		return (unsigned int)-ENODEV;

	mutex_lock(&upmu_lock);
	ret = regmap_read(upmu_map, RegNum, &reg_val);
	mutex_unlock(&upmu_lock);
	if (ret)
		return (unsigned int)ret;

	*val = (reg_val >> SHIFT) & MASK;
	return 0;
}
EXPORT_SYMBOL_GPL(pmic_read_interface);

unsigned short pmic_get_register_value(PMU_FLAGS_LIST_ENUM flagname)
{
	const struct upmu_reg_field *field;
	unsigned int value = 0;

	if (flagname >= PMU_FLAGS_LIST_MAX || !upmu_map)
		return 0;

	field = &upmu_fields[flagname];
	if (pmic_read_interface(field->addr, &value, field->mask, field->shift))
		return 0;

	return (unsigned short)value;
}
EXPORT_SYMBOL_GPL(pmic_get_register_value);

unsigned short pmic_set_register_value(PMU_FLAGS_LIST_ENUM flagname,
				       unsigned int val)
{
	const struct upmu_reg_field *field;

	if (flagname >= PMU_FLAGS_LIST_MAX || !upmu_map)
		return 0;

	field = &upmu_fields[flagname];
	if (pmic_config_interface(field->addr, val, field->mask, field->shift))
		return 0;

	return (unsigned short)val;
}
EXPORT_SYMBOL_GPL(pmic_set_register_value);

/*
 * Raw charger-present bit.  4.19 read PMIC_RGS_CHRDET; 6.12 defines the same
 * field as MT6359P_RGS_CHRDET on MT6359P_CHR_CON0, so the read is identical.
 */
unsigned int upmu_get_rgs_chrdet(void)
{
	unsigned int value = 0;

	if (pmic_read_interface(MT6359P_RGS_CHRDET_ADDR, &value,
				MT6359P_RGS_CHRDET_MASK,
				MT6359P_RGS_CHRDET_SHIFT))
		return 0;

	return value;
}
EXPORT_SYMBOL_GPL(upmu_get_rgs_chrdet);

bool upmu_is_chr_det(void)
{
	return upmu_get_rgs_chrdet() != 0;
}
EXPORT_SYMBOL_GPL(upmu_is_chr_det);

int pmic_chrdet_status(void)
{
	return upmu_is_chr_det() ? 1 : 0;
}
EXPORT_SYMBOL_GPL(pmic_chrdet_status);

/*
 * PMIC ADC channels.  4.19 already read these through IIO
 * (iio_read_channel_processed on a consumer resolved from the board DTS),
 * so only the channel numbering differs; mtk_auxadc_iio_channel() bridges
 * the legacy identifiers onto the 6.12 channel indices.
 */
/* One slot per legacy identifier; ISENSE is the highest in the 4.19 enum. */
#define UPMU_AUXADC_NR (AUXADC_LIST_ISENSE + 1)
static struct iio_channel *upmu_auxadc[UPMU_AUXADC_NR];

static struct iio_channel *upmu_auxadc_get(int legacy_channel)
{
	if (legacy_channel < 0 || legacy_channel >= UPMU_AUXADC_NR)
		return ERR_PTR(-EINVAL);

	return upmu_auxadc[legacy_channel];
}

bool is_isense_supported(void)
{
	/* MT6359P routes ISENSE on AUXADC channel 1. */
	return true;
}
EXPORT_SYMBOL_GPL(is_isense_supported);

int pmic_get_auxadc_value(int legacy_channel)
{
	struct iio_channel *chan = upmu_auxadc_get(legacy_channel);
	int value = 0;
	int ret;

	if (IS_ERR(chan))
		return (int)PTR_ERR(chan);
	if (!chan)
		return -ENODEV;

	ret = iio_read_channel_processed(chan, &value);
	if (ret < 0)
		return ret;

	return value;
}
EXPORT_SYMBOL_GPL(pmic_get_auxadc_value);

/*
 * Resolve the board's ADC sources once at probe time.  The names come from
 * the device tree, so a board that does not route a channel simply leaves
 * that consumer unset instead of reading an unrelated source.
 */
static const char *const upmu_auxadc_names[UPMU_AUXADC_NR] = {
	[AUXADC_LIST_BATADC] = "pmic_battery_voltage",
	[AUXADC_LIST_VCDT] = "pmic_vcdt_voltage",
	[AUXADC_LIST_BATTEMP] = "pmic_battery_temp",
	[AUXADC_LIST_ISENSE] = "pmic_isense_voltage",
};

static int upmu_auxadc_init(struct device *dev)
{
	int i;

	for (i = 0; i < UPMU_AUXADC_NR; i++) {
		if (!upmu_auxadc_names[i])
			continue;
		upmu_auxadc[i] = devm_iio_channel_get(dev, upmu_auxadc_names[i]);
		if (IS_ERR(upmu_auxadc[i])) {
			int ret = PTR_ERR(upmu_auxadc[i]);

			upmu_auxadc[i] = NULL;
			if (ret == -EPROBE_DEFER)
				return ret;
			/* A board may route only a subset; keep going. */
		}
	}

	return 0;
}

int pmic_enable_interrupt(unsigned int irq, bool enable)
{
	if (enable) {
		enable_irq(irq);
		return 0;
	}

	disable_irq(irq);
	return 0;
}
EXPORT_SYMBOL_GPL(pmic_enable_interrupt);

static int upmu_probe(struct platform_device *pdev)
{
	struct regmap *map;
	int ret;

	map = dev_get_regmap(pdev->dev.parent, NULL);
	if (IS_ERR_OR_NULL(map)) {
		/* The PMIC MFD may not have finished probing yet. */
		return -EPROBE_DEFER;
	}

	ret = upmu_set_regmap(map);
	if (ret)
		return ret;

	return upmu_auxadc_init(&pdev->dev);
}

static void upmu_remove(struct platform_device *pdev)
{
	upmu_map = NULL;
}

static const struct of_device_id upmu_of_match[] = {
	{ .compatible = "mediatek,upmu" },
	{ }
};
MODULE_DEVICE_TABLE(of, upmu_of_match);

static struct platform_driver upmu_driver = {
	.probe = upmu_probe,
	.remove = upmu_remove,
	.driver = {
		.name = "mt-plat-upmu",
		.of_match_table = upmu_of_match,
	},
};
module_platform_driver(upmu_driver);

MODULE_AUTHOR("MediaTek Inc.");
MODULE_DESCRIPTION("MediaTek PMIC access layer for ares power drivers");
MODULE_LICENSE("GPL");
