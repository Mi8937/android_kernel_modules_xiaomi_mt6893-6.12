/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Shim for the ported 4.19 display driver: it registers a fault callback with
 * the MTK IOMMU so that display faults can be attributed to a port.  The port
 * only needs this for diagnostics, so accept and ignore the registration until
 * the real IOMMU fault reporting is wired up.
 */
#ifndef __MTK_IOMMU_EXT_SHIM_H
#define __MTK_IOMMU_EXT_SHIM_H

#include <linux/types.h>

enum mtk_iommu_callback_ret_t {
	MTK_IOMMU_DUMP_PAGE = 0,
	MTK_IOMMU_CALLBACK_HANDLED,
};

struct mtk_iommu_fault_data {
	unsigned long iova;
	unsigned int port;
	void *cb_data;
};

typedef enum mtk_iommu_callback_ret_t
	(*mtk_iommu_fault_callback_t)(struct mtk_iommu_fault_data *data);

static inline int mtk_iommu_register_fault_callback(int port,
	mtk_iommu_fault_callback_t callback, void *cb_data, bool need_lock)
{
	return 0;
}

#endif /* __MTK_IOMMU_EXT_SHIM_H */
