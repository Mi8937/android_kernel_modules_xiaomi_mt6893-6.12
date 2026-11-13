// SPDX-License-Identifier: GPL-2.0
/*
 * bt_drv_stub - minimal Bluetooth sub-driver for conninfra
 *
 * conninfra's opfunc_pre_cal_prepare() only schedules the pre-calibration work
 * when both the BT and the Wi-Fi sub-driver have registered a do_cal_cb:
 *
 *     if (bt_drv->ops_cb.pre_cal_cb.do_cal_cb == NULL ||
 *         wifi_drv->ops_cb.pre_cal_cb.do_cal_cb == NULL)
 *             return 0;
 *
 * The vendor BT driver (bt_drv_6893) is a prebuilt blob for the 4.14 kernel and
 * cannot be loaded here, so do_cal_cb stays NULL and pre-calibration never
 * runs.  wlan_drv_gen4m then times out in wlan_func_on_by_chrdev() waiting for
 * is_cal_flow_finished() and Wi-Fi never powers on.
 *
 * Register a sub-driver with no-op callbacks so the pre-calibration flow can
 * complete.  Bluetooth itself stays unavailable.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <conninfra.h>

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Minimal Bluetooth sub-driver for conninfra");

static int bt_stub_pwr_on(void)
{
	return 0;
}

static int bt_stub_do_cal(void)
{
	pr_info("bt_drv_stub: do_cal_cb called\n");
	return 0;
}

static int bt_stub_get_cal_result(unsigned int *offset, unsigned int *size)
{
	if (offset)
		*offset = 0;
	if (size)
		*size = 0;
	return 0;
}

static int bt_stub_pre_rst(enum consys_drv_type drv, char *reason)
{
	return 0;
}

static int bt_stub_post_rst(void)
{
	return 0;
}

static int bt_stub_thermal(void)
{
	return 0;
}

static void bt_stub_time_change(void)
{
}

static struct sub_drv_ops_cb bt_stub_cb = {
	.rst_cb = {
		.pre_whole_chip_rst = bt_stub_pre_rst,
		.post_whole_chip_rst = bt_stub_post_rst,
	},
	.pre_cal_cb = {
		.pwr_on_cb = bt_stub_pwr_on,
		.do_cal_cb = bt_stub_do_cal,
		.get_cal_result_cb = bt_stub_get_cal_result,
	},
	.thermal_qry = bt_stub_thermal,
	.time_change_notify = bt_stub_time_change,
};

static int __init bt_drv_stub_init(void)
{
	int ret = conninfra_sub_drv_ops_register(CONNDRV_TYPE_BT, &bt_stub_cb);

	pr_info("bt_drv_stub: conninfra_sub_drv_ops_register(BT) = %d\n", ret);
	return 0;
}

static void __exit bt_drv_stub_exit(void)
{
	conninfra_sub_drv_ops_unregister(CONNDRV_TYPE_BT);
}

module_init(bt_drv_stub_init);
module_exit(bt_drv_stub_exit);
