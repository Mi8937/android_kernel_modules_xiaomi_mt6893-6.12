/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Shim for the ported 4.19 display driver: the backlight is driven through the
 * vendor leds-mtk stack on 4.19.  The port only registers an init notifier, so
 * make it a no-op until the LED integration is ported.
 */
#ifndef __MTK_LEDS_DRV_SHIM_H
#define __MTK_LEDS_DRV_SHIM_H

#include <linux/notifier.h>

static inline int mtk_leds_register_notifier(struct notifier_block *nb)
{
	return 0;
}

static inline int mtk_leds_unregister_notifier(struct notifier_block *nb)
{
	return 0;
}

#endif /* __MTK_LEDS_DRV_SHIM_H */
