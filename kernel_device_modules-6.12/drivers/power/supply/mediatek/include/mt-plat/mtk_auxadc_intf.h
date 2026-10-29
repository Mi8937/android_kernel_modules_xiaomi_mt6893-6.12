/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (c) 2021 MediaTek Inc.
 *
 * PMIC AUXADC access for the ares (MT6893 / MT6359P) power drivers.
 *
 * The channel identifiers keep their 4.19 names and numeric values, so the
 * drivers that call pmic_get_auxadc_value(AUXADC_LIST_*) read the same source
 * they read on 4.19: the enum lives in <mt-plat/mtk_pmic.h>, exactly as it did
 * in the 4.19 tree.
 *
 * The 6.12 tree indexes PMIC ADC channels differently -- its IIO provider
 * numbers ISENSE as 1 and VCDT as 2, while the 4.19 enum puts VCDT second and
 * ISENSE last.  The translation happens once, in mtk_auxadc_iio_channel(),
 * so no caller has to know about the difference.
 */

#ifndef __MT_PLAT_MTK_AUXADC_INTF_H__
#define __MT_PLAT_MTK_AUXADC_INTF_H__

#include <dt-bindings/iio/mt635x-auxadc.h>
#include <linux/types.h>

#include <mt-plat/mtk_pmic.h>

/*
 * Legacy channel identifier -> 6.12 IIO channel.  Returns a negative value
 * for channels the board does not route, so a caller can skip them instead
 * of reading an unrelated source.
 */
static inline int mtk_auxadc_iio_channel(int legacy)
{
	switch (legacy) {
	case AUXADC_LIST_BATADC:
		return AUXADC_BATADC;
	case AUXADC_LIST_VCDT:
		return AUXADC_VCDT;
	case AUXADC_LIST_BATTEMP:
		return AUXADC_BAT_TEMP;
	case AUXADC_LIST_ISENSE:
		return AUXADC_ISENSE;
	default:
		return -1;
	}
}

int pmic_get_auxadc_value(int legacy_channel);
bool is_isense_supported(void);

#endif /* __MT_PLAT_MTK_AUXADC_INTF_H__ */
