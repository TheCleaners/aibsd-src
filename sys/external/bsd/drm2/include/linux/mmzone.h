/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef	_LINUX_MMZONE_H_
#define	_LINUX_MMZONE_H_

#include <uvm/uvm_extern.h>

/*
 * Page allocation orders.  TTM's page pool keeps one free list per
 * order 0 .. MAX_PAGE_ORDER, i.e. NR_PAGE_ORDERS lists; it allocates
 * runs of up to 2^MAX_PAGE_ORDER pages.  10 (4 MiB with 4 KiB pages)
 * is Linux's default.
 */
#define	MAX_PAGE_ORDER	10
#define	NR_PAGE_ORDERS	(MAX_PAGE_ORDER + 1)

/*
 * Nodes and zones.  Linux divides each NUMA node's memory into zones
 * (DMA, DMA32, Normal, ...); code that sizes itself to the machine
 * sums a node's zones.  Here the one node (<linux/numa.h>) has one
 * zone holding every page UVM manages.
 */
#define	MAX_NR_ZONES	1

struct zone {
	int	__z_unused;
};

typedef struct pglist_data {
	struct zone	node_zones[MAX_NR_ZONES];
} pg_data_t;

extern pg_data_t linux_node_data;

#define	NODE_DATA(nid)	(&linux_node_data)

static inline unsigned long
zone_managed_pages(const struct zone *zone)
{
	(void)zone;
	return uvmexp.npages;
}

/*
 * Per-node page counters, shown by Linux in /proc/vmstat and per-memcg
 * statistics.  Only the items drivers update are listed; nothing
 * reads them here (see mod_lruvec_page_state, <linux/vmstat.h>).
 */
enum node_stat_item {
	NR_GPU_ACTIVE,		/* pages GPU drivers hold */
	NR_GPU_RECLAIM,		/* pages in GPU drivers' reclaimable pools */
	NR_VM_NODE_STAT_ITEMS
};

#include <linux/topology.h>

#endif	/* _LINUX_MMZONE_H_ */
