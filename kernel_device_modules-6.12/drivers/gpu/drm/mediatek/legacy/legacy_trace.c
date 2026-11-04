/* SPDX-License-Identifier: GPL-2.0 */

#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/types.h>
#include <linux/trace.h>
/*
 * The layer tracepoints are now generated from
 * mtk_layer_layout_trace.h through the normal TRACE_EVENT machinery,
 * so the manual definitions that were needed while the header could
 * not be compiled are gone.
 */

/*
 * 4.19 wrote these lines to tracing_mark_write, resolved at run time with
 * kallsyms_lookup_name() plus event_trace_printk().  Neither is available to
 * a 6.12 module (kallsyms_lookup_name lost its export in 5.7 and
 * event_trace_printk was removed), so the same text now goes to trace_printk,
 * which lands in the same trace buffer.  mtk_drm_trace.h only calls this when
 * g_trace_log is set.
 */
void mtk_drm_print_trace(char *fmt, ...)
{
	va_list args;
	char buf[256];

	va_start(args, fmt);
	vscnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);

	trace_printk("%s", buf);
}
