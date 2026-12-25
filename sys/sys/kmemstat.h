/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What the kernel tells of its memory allocators.
 */

#ifndef _SYS_KMEMSTAT_H_
#define	_SYS_KMEMSTAT_H_

#include <sys/types.h>

/*
 * sysctl kern.poolstat: one of these for each pool.  Fields are only added,
 * at the end: the next one is ps_len bytes further on, and a field beyond
 * ps_len is not there.  The numbers are read while they change; those that
 * are differences of others are off by what was under way.
 */
struct pool_stat {
	uint32_t	ps_len;
	uint32_t	ps_groupsize;		/* objects in a group; 0: no cache */
	char		ps_name[32];

	/* the pool */
	uint64_t	ps_flags;
	uint64_t	ps_size;		/* of an object */
	uint64_t	ps_pagesize;
	uint64_t	ps_itemsperpage;
	uint64_t	ps_npages;
	uint64_t	ps_nidle;		/* pages without an object in use */
	uint64_t	ps_nitems;		/* free objects in all pages */
	uint64_t	ps_nout;		/* objects out of the pool */
	uint64_t	ps_hardlimit;
	uint64_t	ps_nget;
	uint64_t	ps_nput;
	uint64_t	ps_nfail;
	uint64_t	ps_npagealloc;
	uint64_t	ps_npagefree;
	uint64_t	ps_nshort;		/* pages released soon after they were
					   allocated */
	uint64_t	ps_nagain;		/* pages allocated soon after one was
					   released */
	uint64_t	ps_nlimitwait;		/* sleeps at the hard limit */
	uint64_t	ps_nlockwait;		/* waits for the lock of the pool */
	uint64_t	ps_lockwait_ns;

	/* the cache */
	uint64_t	ps_gets;		/* gets from a group of the CPU */
	uint64_t	ps_puts;
	uint64_t	ps_get_depot;		/* ... that had to fetch one first */
	uint64_t	ps_put_depot;
	uint64_t	ps_get_pool;		/* gets served by the pool */
	uint64_t	ps_put_pool;		/* puts without a group to be had */
	uint64_t	ps_retry_depot;		/* retries on the lists of groups */
	uint64_t	ps_retry_empty;		/* ... and of empty groups */
	uint64_t	ps_from_cpu;		/* groups filled by another CPU */
	uint64_t	ps_from_llc;		/* ... of another last level cache */
	uint64_t	ps_putmore;		/* on CPUs that put more than they
					   got: the surplus */
	uint64_t	ps_nsample;		/* kern.poolsample: objects followed */
	uint64_t	ps_xcpu;		/* ... put on another CPU */
	uint64_t	ps_xllc;		/* ... of another last level cache */
	uint64_t	ps_depotobj;		/* free objects in global groups */
	uint64_t	ps_cpuobj;		/* ... and in those of the CPUs */
	uint64_t	ps_asked;		/* bytes asked for of the objects in
					   use, 0 if that is not counted */
};

/*
 * sysctl kern.vmemstat: one of these for each arena.  Fields are only added,
 * at the end: the next one is vs_len bytes further on.
 */
struct vmem_stat {
	uint32_t	vs_len;
	uint32_t	vs_spare;
	char		vs_name[32];
	uint64_t	vs_quantum;
	uint64_t	vs_size;
	uint64_t	vs_inuse;
	uint64_t	vs_nalloc;
	uint64_t	vs_nfail;
	uint64_t	vs_nfree;
	uint64_t	vs_nimport;	/* segments had from another arena */
	uint64_t	vs_nsleep;	/* sleeps for address space */
	uint64_t	vs_nstep;	/* free segments looked at */
	uint64_t	vs_maxstep;	/* ... most for one allocation */
	uint64_t	vs_nlockwait;	/* waits for the lock of the arena */
	uint64_t	vs_lockwait_ns;
};

/*
 * sysctl kern.kmemstat: allocations that are too large for a pool cache,
 * and how often mappings of the kernel were removed, each time a reason to
 * tell all CPUs.  Fields are only added, at the end.
 */
struct kmem_stat {
	uint64_t	ks_large;	/* allocations */
	uint64_t	ks_large_bytes;	/* asked for, of those in use */
	uint64_t	ks_large_pages;	/* pages of those in use */
	uint64_t	ks_unmap;	/* removals of mappings */
	uint64_t	ks_unmap_pages;	/* pages of these */
};

#endif /* _SYS_KMEMSTAT_H_ */
