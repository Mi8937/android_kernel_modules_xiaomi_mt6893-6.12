/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Shim for the ported 4.19 display driver: MMDVFS bandwidth voting is a
 * performance hint, so the enums and calls are accepted and ignored until the
 * real integration is ported.
 */
#ifndef __MMDVFS_PMQOS_SHIM_H
#define __MMDVFS_PMQOS_SHIM_H

#include <linux/types.h>

enum mmdvfs_voltage_enum {
	MMDVFS_VOLTAGE_DEFAULT = 0,
	MMDVFS_VOLTAGE_0_650V,
	MMDVFS_VOLTAGE_0_700V,
	MMDVFS_VOLTAGE_0_750V,
	MMDVFS_VOLTAGE_0_800V,
};

/* The display driver only carries pointers to these, so a minimal
 * definition is enough while bandwidth voting is a no-op. */
struct mm_qos_request {
	int comp_id;
	int mode;
	unsigned int bw;
};

struct mmdvfs_pmqos {
	unsigned int mm_freq;
	unsigned int mm_freq_urgent;
	unsigned int cam_freq;
	unsigned int disp_freq;
	unsigned int vdisp_freq;
	unsigned int mdp_freq;
	unsigned int isp_freq;
	unsigned int img_freq;
	unsigned int venc_freq;
	unsigned int vdec_freq;
	unsigned int aisec_freq;
	unsigned int aisec_freq_cnt;
	unsigned int hrt_freq;
	unsigned int hrt_freq_cnt;
	unsigned int hrt_bw;
	unsigned int hrt_bw_cnt;
};

static inline void mm_qos_add_request(struct mm_qos_request *req, int id,
				      unsigned int value)
{
}

static inline void mm_qos_update_request(struct mm_qos_request *req,
					 unsigned int value)
{
}


static inline void mmdvfs_qos_get_freq(int id, unsigned int *freq)
{
	*freq = 0;
}

static inline void mmdvfs_set_fine_step(int *steps, int num)
{
}

static inline void mmdvfs_qos_set_freq(int id, unsigned int freq)
{
}

static inline void mmdvfs_mm_clock_switch(bool enable)
{
}


#if __has_include(<linux/soc/mediatek/mtk-pm-qos.h>)
/* This tree ships the real MTK PM QoS header; use it instead of
 * the fallback below so the two never define the same symbols.
 */
#include <linux/soc/mediatek/mtk-pm-qos.h>
#else
/*
 * MTK PM QoS API, from the 4.19 <linux/soc/mediatek/mtk-pm-qos.h>.
 *
 * This kernel has neither the MTK PM QoS provider nor the display frequency
 * class it registers (PM_QOS_DISP_FREQ), and the generic pm_qos classes are a
 * different interface, so the requests are accepted and dropped.  The values
 * are only bandwidth/frequency hints; nothing reads them back.
 */
struct mtk_pm_qos_request {
	s32 dummy;
};

static inline int mtk_pm_qos_add_request(struct mtk_pm_qos_request *req,
					 int qos_id, s32 value)
{
	return 0;
}

static inline int mtk_pm_qos_update_request(struct mtk_pm_qos_request *req,
					    s32 value)
{
	return 0;
}

static inline int mtk_pm_qos_remove_request(struct mtk_pm_qos_request *req)
{
	return 0;
}

static inline s32 mtk_pm_qos_request(int qos_id)
{
	return 0;
}

#endif /* __has_include(mtk-pm-qos.h) */

#endif /* __MMDVFS_PMQOS_SHIM_H */
