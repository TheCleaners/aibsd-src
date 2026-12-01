/*	$NetBSD: shrinker.h,v 1.6 2026/05/03 16:02:35 thorpej Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _LINUX_SHRINKER_H_
#define _LINUX_SHRINKER_H_

/*
 * Shrinkers: callbacks the memory manager uses to make a subsystem give
 * memory back.  Each registered shrinker is a UVM reclaim hook
 * (uvm/uvm_reclaim.h): count_objects is its count and scan_objects, in
 * batches, its reclaim, objects counted as pages (DRM's shrinkers count
 * pages).  One NUMA node.  linux_shrinker.c.
 */

#include <sys/types.h>

#include <uvm/uvm.h>
#include <uvm/uvm_reclaim.h>

#include <linux/gfp.h>

struct mem_cgroup;

struct shrink_control {
	gfp_t			gfp_mask;
	int			nid;
	unsigned long		nr_to_scan;
	unsigned long		nr_scanned;
	struct mem_cgroup	*memcg;
};

struct shrinker {
	unsigned long	(*count_objects)(struct shrinker *,
			    struct shrink_control *);
	unsigned long	(*scan_objects)(struct shrinker *,
			    struct shrink_control *);
	long		batch;		/* 0: SHRINK_BATCH */
	int		seeks;
	unsigned	flags;
	void		*private_data;

	/* NetBSD */
	struct uvm_reclaim_hook	s_hook;
	char		*s_name;
	bool		s_registered;
};

#define	SHRINK_STOP	(~0UL)
#define	SHRINK_EMPTY	(~0UL - 1)
#define	SHRINK_BATCH	128
#define	DEFAULT_SEEKS	2

#define	SHRINKER_NUMA_AWARE	__BIT(0)
#define	SHRINKER_MEMCG_AWARE	__BIT(1)
#define	SHRINKER_NONSLAB	__BIT(2)

#define	shrinker_alloc		linux_shrinker_alloc
#define	shrinker_free		linux_shrinker_free
#define	shrinker_register	linux_shrinker_register
#define	synchronize_shrinkers	linux_synchronize_shrinkers

struct shrinker *
	shrinker_alloc(unsigned, const char *, ...) __printflike(2, 3);
void	shrinker_register(struct shrinker *);
void	shrinker_free(struct shrinker *);
void	synchronize_shrinkers(void);

static inline bool
current_is_kswapd(void)
{
	return uvm_lwp_is_pagedaemon(curlwp);
}

/* Free swap, in pages.  */
static inline size_t
get_nr_swap_pages(void)
{
	int64_t n = (int64_t)uvmexp.swpages - uvmexp.swpginuse;

	return n > 0 ? n : 0;
}

#endif  /* _LINUX_SHRINKER_H_ */
