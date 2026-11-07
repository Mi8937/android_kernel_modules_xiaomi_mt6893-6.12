/*
 * SPDX-License-Identifier: GPL-2.0
 *
 * MM-QoS hooks for the 4.19 display driver on 6.12.
 *
 * The 4.19 kernel exported the mm_qos_* wrapper API from its mmqos driver.
 * 6.12 exposes only the generic interconnect API, so the wrappers are
 * provided here on top of mtk_icc_set_bw().
 *
 * This is what actually programs the SMI larb ports: without a vote the OVL
 * runs with a minimal number of outstanding reads, cannot finish a frame
 * before EOF (frame underflow) and the DSC compresses torn frames, which the
 * panel then shows as colour noise.  The ICC path names come from the display
 * nodes in the DT ("DDP_COMPONENT_OVL0_qos", "..._hrt_qos", ...).
 */

#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/list.h>
#include <linux/interconnect.h>
#include "mtk-interconnect.h"
#include <linux/of.h>

#include "mtk_legacy_drm_compat.h"
#include "mtk_drm_ddp_comp.h"
#include "mtk_dump.h"

static struct icc_path *ares_icc_qos[DDP_COMPONENT_ID_MAX];
static struct icc_path *ares_icc_hrt[DDP_COMPONENT_ID_MAX];
static struct device *ares_icc_dev[DDP_COMPONENT_ID_MAX];
static bool ares_icc_tried[DDP_COMPONENT_ID_MAX];

static int icc_err_logged;

static struct icc_path *ares_icc_get_one(struct device *dev, const char *id,
					 const char *suffix)
{
	char name[64];
	struct icc_path *p;

	snprintf(name, sizeof(name), "%s_%s", id, suffix);
	p = of_mtk_icc_get(dev, name);
	if (!p || IS_ERR(p)) {
		/*
		 * Name matching is unreliable here (the node has the property and
		 * the strings match, yet of_property_match_string() fails), so
		 * fall back to the index order used by the DT:
		 * 0 = <comp>_qos, 1 = <comp>_fbdc_qos, 2 = <comp>_hrt_qos.
		 */
		int n = dev->of_node ?
			of_count_phandle_with_args(dev->of_node, "interconnects",
						   "#interconnect-cells") : 0;
		int idx = suffix[0] == 'h' ? 2 : 0;

		if (n > idx)
			p = of_icc_get_by_index(dev, idx);
		if (!p || IS_ERR(p)) {
			/*
			 * The display components have no icc path in this DT, so
			 * the lookup fails on every frame.  Reporting that per
			 * frame floods the kernel log (tens of thousands of lines
			 * per boot) and slows the whole system down; report the
			 * first few and then stay quiet.
			 */
			if (icc_err_logged < 8) {
				pr_err("ares: icc %s failed (%ld) n=%d\n", name,
				       (long)PTR_ERR_OR_ZERO(p), n);
				icc_err_logged++;
			}
			return NULL;
		}
		if (icc_err_logged < 8) {
			pr_err("ares: icc %s -> index %d (n=%d)\n", name, idx, n);
			icc_err_logged++;
		}
		return p;
	}

	pr_err("ares: icc path %s ready\n", name);
	return p;
}

void ares_mmqos_icc_init(struct device *dev, enum mtk_ddp_comp_id id)
{
	const char *name;

	if (!dev || id < 0 || id >= DDP_COMPONENT_ID_MAX)
		return;

	name = mtk_dump_comp_str_id(id);
	if (!name)
		return;

	/* remember the device: the mmqos provider may not be up yet when the
	 * display components bind, so the lookup is retried from the vote */
	ares_icc_dev[id] = dev;

	ares_icc_qos[id] = ares_icc_get_one(dev, name, "qos");
	ares_icc_hrt[id] = ares_icc_get_one(dev, name, "hrt_qos");
	ares_icc_tried[id] = true;

	if (!ares_icc_qos[id] && !ares_icc_hrt[id])
		pr_err("ares: icc %s: no path yet (will retry)\n", name);
}

/* lazy retry: the first bind usually happens before mmqos is probed */
static struct icc_path *ares_icc_retry(enum mtk_ddp_comp_id id, bool hrt)
{
	struct device *dev = ares_icc_dev[id];
	const char *name;
	struct icc_path *p;

	if (!dev)
		return NULL;

	name = mtk_dump_comp_str_id(id);
	if (!name)
		return NULL;

	p = ares_icc_get_one(dev, name, hrt ? "hrt_qos" : "qos");
	if (p) {
		if (hrt)
			ares_icc_hrt[id] = p;
		else
			ares_icc_qos[id] = p;
	}
	return p;
}

/*
 * The DDP publishes its bandwidth through a CMDQ slot that PMQOS_UPDATE_BW
 * writes at the end of the packet, but PMQOS_SET_BW (this path) reads it at
 * the start of the very same packet - and is only invoked once, on enable.
 * The value is therefore always 0.  Fall back to what the panel itself needs:
 * 1080x2400x4 bytes at 60 Hz, doubled for blending.  Unit is KB/s.
 */
#define ARES_DISP_MIN_BW_KBPS	(1080 * 2400 * 4 * 60 * 2 / 1000)

/*
 * ares: vote for the display's bandwidth directly, once, when the CRTC is
 * enabled.  The PMQOS_SET_BW io_cmd path never reaches the OVL on this port
 * (kprobe on mm_qos_set_bw_request: zero calls), so the SMI larb ports would
 * otherwise run with their default - minimal - outstanding read depth, the
 * OVL cannot finish a frame before EOF and the DSC compresses torn frames.
 */
void ares_mmqos_vote_all(u32 bw_kbps)
{
	static bool vote_logged;
	int i, voted = 0;

	for (i = 0; i < DDP_COMPONENT_ID_MAX; i++) {
		if (!ares_icc_dev[i])
			continue;

		if (!ares_icc_hrt[i])
			ares_icc_retry(i, true);
		if (!ares_icc_qos[i])
			ares_icc_retry(i, false);

		if (ares_icc_hrt[i]) {
			mtk_icc_set_bw(ares_icc_hrt[i], bw_kbps, bw_kbps);
			voted++;
		}
		if (ares_icc_qos[i])
			mtk_icc_set_bw(ares_icc_qos[i], bw_kbps, bw_kbps);
	}

	{
		int d = 0, q = 0, h = 0;

		for (i = 0; i < DDP_COMPONENT_ID_MAX; i++) {
			if (ares_icc_dev[i])
				d++;
			if (ares_icc_qos[i])
				q++;
			if (ares_icc_hrt[i])
				h++;
		}
		/* one-shot: this runs on every commit */
		if (!vote_logged) {
			pr_info("ares: mmqos vote %u KB/s voted=%d devs=%d qos=%d hrt=%d max=%d\n",
				bw_kbps, voted, d, q, h, DDP_COMPONENT_ID_MAX);
			vote_logged = true;
		}
	}
}

s32 mm_qos_set_bw_request(struct mm_qos_request *req, u32 bw_value,
			  u32 hrt_value, u32 comp_type)
{
	int id = req ? req->comp_id : -1;

	if (id < 0 || id >= DDP_COMPONENT_ID_MAX)
		return 0;

	if (!bw_value)
		bw_value = ARES_DISP_MIN_BW_KBPS;

	if (!ares_icc_qos[id])
		ares_icc_retry(id, false);
	if (ares_icc_qos[id])
		mtk_icc_set_bw(ares_icc_qos[id], bw_value, bw_value);

	return 0;
}

s32 mm_qos_set_hrt_request(struct mm_qos_request *req, u32 hrt_value)
{
	int id = req ? req->comp_id : -1;

	if (id < 0 || id >= DDP_COMPONENT_ID_MAX)
		return 0;

	if (!hrt_value)
		hrt_value = ARES_DISP_MIN_BW_KBPS;

	if (!ares_icc_hrt[id])
		ares_icc_retry(id, true);
	if (ares_icc_hrt[id])
		mtk_icc_set_bw(ares_icc_hrt[id], hrt_value, hrt_value);

	return 0;
}

void mm_qos_update_all_request(struct list_head *owner_list)
{
}

s32 mm_hrt_get_available_hrt_bw(u32 master_id)
{
	/* Callers treat a negative value as "unknown". */
	return -ENODATA;
}
