// SPDX-License-Identifier: GPL-2.0
/*
 * Minimal NETLINK_TAD responder for the vendor thermal daemon.
 *
 * /vendor/bin/thermalloadalgod and the thermal HAL open a netlink socket with
 * protocol 27 (NETLINK_TAD).  On 4.19 that protocol is served by
 * drivers/misc/mediatek/thermal/common/coolers/mtk_ta.c; this kernel carries no
 * legacy thermal framework, so socket() fails with EPROTONOSUPPORT and the
 * daemon reports
 *
 *	thermal_src: get control socket error, reason: Protocol not supported
 *
 * The HAL then aborts with 'ThermalHAL could not be initialized properly',
 * never registers android.hardware.thermal.IThermal/default, and SystemServer
 * blocks forever in AServiceManager_waitForService(), stopping the boot at the
 * second splash.
 *
 * Register the protocol and answer the daemon's control commands so it can
 * come up.  Temperatures are synthetic; this only unblocks the bring-up.
 */

#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/netlink.h>
#include <linux/skbuff.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <net/net_namespace.h>
#include <net/sock.h>

#define TAD_NL_PROTO		27
#define TAD_NL_MSG_HDR_LEN	12
#define TAD_NL_MSG_MAX_LEN	512

struct tad_nl_msg {
	u32 cmd;
	u32 data_len;
	u32 ret_data_len;
	char data[TAD_NL_MSG_MAX_LEN];
};

enum tad_cmd {
	TAD_CMD_GET_INIT_FLAG = 0,
	TAD_CMD_SET_DAEMON_PID,
	TAD_CMD_NOTIFY_DAEMON,
	TAD_CMD_NOTIFY_DAEMON_CATMINIT,
	TAD_CMD_SET_TTJ,
	TAD_CMD_GET_TPCB,
	TAD_CMD_GET_TI,
	TAD_CMD_GET_DCTM_DRCCFG,
	TAD_CMD_GET_DTCM,
	TAD_CMD_GET_TSCPU,
};

static struct sock *tad_sock;
static u32 tad_daemon_pid;
static int tad_temp = 35000;	/* millidegree Celsius */
module_param(tad_temp, int, 0644);
MODULE_PARM_DESC(tad_temp, "Temperature reported for TSCPU/TI requests");

static void tad_reply(u32 pid, int seq, struct tad_nl_msg *msg)
{
	struct sk_buff *skb;
	struct nlmsghdr *nlh;
	int size = TAD_NL_MSG_HDR_LEN + msg->ret_data_len;
	void *data;

	skb = alloc_skb(NLMSG_SPACE(size), GFP_ATOMIC);
	if (!skb)
		return;

	nlh = nlmsg_put(skb, pid, seq, 0, size, 0);
	if (!nlh) {
		kfree_skb(skb);
		return;
	}

	data = NLMSG_DATA(nlh);
	memcpy(data, msg, size);

	NETLINK_CB(skb).portid = 0;	/* from kernel */
	NETLINK_CB(skb).dst_group = 0;	/* unicast */

	if (netlink_unicast(tad_sock, skb, pid, MSG_DONTWAIT) < 0)
		pr_debug("thermal-netlink: reply to %u dropped\n", pid);
}

static void tad_input(struct sk_buff *skb)
{
	struct nlmsghdr *nlh = (struct nlmsghdr *)skb->data;
	struct tad_nl_msg *in, *out;
	u32 pid = NETLINK_CB(skb).portid;
	int seq;

	if (!nlh || nlh->nlmsg_len < NLMSG_HDRLEN + TAD_NL_MSG_HDR_LEN)
		return;

	seq = nlh->nlmsg_seq;
	in = (struct tad_nl_msg *)NLMSG_DATA(nlh);

	out = kzalloc(sizeof(*out), GFP_ATOMIC);
	if (!out)
		return;

	out->cmd = in->cmd;
	out->data_len = in->data_len;

	switch (in->cmd) {
	case TAD_CMD_GET_INIT_FLAG:
		out->data[0] = 1;
		out->ret_data_len = 1;
		break;
	case TAD_CMD_SET_DAEMON_PID:
		if (in->data_len >= sizeof(u32))
			memcpy(&tad_daemon_pid, in->data, sizeof(u32));
		break;
	case TAD_CMD_SET_TTJ:
	case TAD_CMD_NOTIFY_DAEMON:
	case TAD_CMD_NOTIFY_DAEMON_CATMINIT:
		break;
	case TAD_CMD_GET_TSCPU:
	case TAD_CMD_GET_TI:
		memcpy(out->data, &tad_temp, sizeof(tad_temp));
		out->ret_data_len = sizeof(tad_temp);
		break;
	default:
		out->ret_data_len = min_t(u32, in->data_len, TAD_NL_MSG_MAX_LEN);
		if (out->ret_data_len)
			memcpy(out->data, in->data, out->ret_data_len);
		break;
	}

	tad_reply(pid, seq, out);
	kfree(out);
}

static int __init tad_init(void)
{
	struct netlink_kernel_cfg cfg = {
		.input = tad_input,
	};

	tad_sock = netlink_kernel_create(&init_net, TAD_NL_PROTO, &cfg);
	if (!tad_sock) {
		pr_err("thermal-netlink: cannot register protocol %d\n",
		       TAD_NL_PROTO);
		return -ENOMEM;
	}

	pr_info("thermal-netlink: NETLINK_TAD(%d) registered\n", TAD_NL_PROTO);
	return 0;
}

static void __exit tad_exit(void)
{
	if (tad_sock) {
		netlink_kernel_release(tad_sock);
		tad_sock = NULL;
	}
}

module_init(tad_init);
module_exit(tad_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Minimal NETLINK_TAD responder for the vendor thermal daemon");
