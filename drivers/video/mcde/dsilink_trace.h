/*
 * Copyright (C) ST-Ericsson SA 2012
 *
 * DSI link trace events
 *
 * Author: Marcus Lorentzon <marcus.xm.lorentzon@stericsson.com>
 * for ST-Ericsson.
 *
 * License terms: GNU General Public License (GPL), version 2.
 */

#if !defined(_DSILINK_TRACE_H) || defined(TRACE_HEADER_MULTI_READ)
#define _DSILINK_TRACE_H

#undef TRACE_SYSTEM
#define TRACE_SYSTEM dsi
#define TRACE_SYSTEM_STRING __stringify(TRACE_SYSTEM)
#define TRACE_INCLUDE_FILE dsilink_trace

#include <linux/tracepoint.h>

TRACE_EVENT(dsi_wreg,
	TP_PROTO(unsigned int reg, unsigned int val),
	TP_ARGS(reg, val),
	TP_STRUCT__entry(
		__field(	unsigned int,	reg	)
		__field(	unsigned int,	val	)
	),
	TP_fast_assign(
		__entry->reg = reg;
		__entry->val = val;
	),
	TP_printk("[%.8x]<=0x%.8x", __entry->reg, __entry->val)
);

TRACE_EVENT(dsi_rreg,
	TP_PROTO(unsigned int reg, unsigned int val),
	TP_ARGS(reg, val),
	TP_STRUCT__entry(
		__field(	unsigned int,	reg	)
		__field(	unsigned int,	val	)
	),
	TP_fast_assign(
		__entry->reg = reg;
		__entry->val = val;
	),
	TP_printk("[%.8x]=>0x%.8x", __entry->reg, __entry->val)
);

#endif 

#undef TRACE_INCLUDE_PATH
#undef TRACE_INCLUDE_FILE
#define TRACE_INCLUDE_PATH ../../drivers/video/mcde

#define TRACE_INCLUDE_FILE dsilink_trace
#include <trace/define_trace.h>

