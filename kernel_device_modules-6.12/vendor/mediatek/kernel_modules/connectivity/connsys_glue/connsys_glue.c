// SPDX-License-Identifier: GPL-2.0
/*
 * connsys_glue - link-time glue for the MediaTek connectivity stack
 *
 * Two pieces of the vendor stack reference symbols that are not part of the
 * module build on this tree:
 *
 * 1) conninfra (conn_drv/connv2/platform/mt6893/mt6893_emi.c) calls
 *    get_smem_phy_start_addr() whenever CONFIG_MTK_ECCCI_DRIVER is enabled.
 *    The implementation lives in eccci/port/port_smem.c, which is only built
 *    through Android.mk in a full AOSP tree.  Forward the call to
 *    ccci_util_lib's mtk_ccci_get_smem_phy_start_addr(), which walks the same
 *    reserved-memory description, so the returned address is identical.
 *
 * 2) wlan_drv_gen4m (mgmt/mddp.c) calls mddp_check_subfeature(),
 *    mddp_drv_attach() and mddp_drv_detach().  MDDP is the modem direct data
 *    path and requires the complete eccci + mddp stack; return -ENODEV so the
 *    driver takes exactly the path it takes when CFG_MTK_MDDP_SUPPORT is 0.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/types.h>
#include <mt-plat/mtk_ccci_common.h>
#include "mddp_export.h"

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("MediaTek connectivity link-time glue");

extern phys_addr_t mtk_ccci_get_smem_phy_start_addr(enum SMEM_USER_ID user_id,
						    int *size_o);

phys_addr_t get_smem_phy_start_addr(int id, enum SMEM_USER_ID user_id, int *size_o)
{
	return mtk_ccci_get_smem_phy_start_addr(user_id, size_o);
}
EXPORT_SYMBOL(get_smem_phy_start_addr);

int32_t mddp_drv_attach(struct mddp_drv_conf_t *conf, struct mddp_drv_handle_t *handle)
{
	pr_info("connsys_glue: MDDP not available, mddp_drv_attach -> -ENODEV\n");
	return -ENODEV;
}
EXPORT_SYMBOL(mddp_drv_attach);

void mddp_drv_detach(struct mddp_drv_conf_t *conf, struct mddp_drv_handle_t *handle)
{
}
EXPORT_SYMBOL(mddp_drv_detach);

bool mddp_check_subfeature(int type, int feat)
{
	return false;
}
EXPORT_SYMBOL(mddp_check_subfeature);

/*
 * wlan_drv_gen4m registers a modem state callback from the MDDP attach path.
 * MDDP never attaches here (see above) and the CCCI core that would deliver
 * the events is not part of this build, so the registration is a no-op.
 */
int mtk_ccci_register_md_state_cb(void (*md_state_cb)(enum MD_STATE old_state,
						      enum MD_STATE new_state))
{
	return 0;
}
EXPORT_SYMBOL(mtk_ccci_register_md_state_cb);
