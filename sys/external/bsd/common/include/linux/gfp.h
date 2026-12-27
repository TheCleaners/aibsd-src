/*	$NetBSD: gfp.h,v 1.3 2021/12/19 11:03:32 riastradh Exp $	*/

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

#ifndef	_LINUX_GFP_H_
#define	_LINUX_GFP_H_

/* GFP: `Get Free Page' */

#include <sys/param.h>
#include <sys/cdefs.h>

/* Unsigned, as Linux's: masks such as ~__GFP_RECLAIM are values of it.  */
typedef unsigned int gfp_t;

#define	GFP_ATOMIC	(__GFP_HIGH)
#define	GFP_DMA32	(__GFP_DMA32)
#define	GFP_HIGHUSER	(__GFP_FS | __GFP_HARDWALL | __GFP_HIGHMEM | \
			    __GFP_IO | __GFP_WAIT)
#define	GFP_KERNEL	(__GFP_FS | __GFP_IO | __GFP_WAIT)
#define	GFP_TEMPORARY	(__GFP_FS | __GFP_IO | __GFP_RECLAIMABLE | __GFP_WAIT)
#define	GFP_USER	(__GFP_FS | __GFP_HARDWALL | __GFP_IO | __GFP_WAIT)

#define	GFP_NOWAIT	(GFP_ATOMIC & ~__GFP_HIGH)

#define	__GFP_COMP		((gfp_t)1 << 0)
#define	__GFP_DMA32		((gfp_t)1 << 1)

/*
 * The physical address __GFP_DMA32 allocations stay below: 4GB, or all
 * of physical memory where a physical address has 32 bits.
 */
#define	LINUX_DMA32_LIMIT						      \
	((paddr_t)MIN((uint64_t)1 << 32, (uint64_t)~(paddr_t)0))
#define	__GFP_FS		((gfp_t)1 << 2)
#define	__GFP_HARDWALL		((gfp_t)1 << 3)
#define	__GFP_HIGH		((gfp_t)1 << 4)
#define	__GFP_HIGHMEM		((gfp_t)1 << 5)
#define	__GFP_IO		((gfp_t)1 << 6)
#define	__GFP_NORETRY		((gfp_t)1 << 7)
#define	__GFP_NOWARN		((gfp_t)1 << 8)
#define	__GFP_NO_KSWAPD		((gfp_t)1 << 9)
#define	__GFP_RECLAIMABLE	((gfp_t)1 << 10)
#define	__GFP_WAIT		((gfp_t)1 << 11)
#define	__GFP_ZERO		((gfp_t)1 << 12)
#define	__GFP_RETRY_MAYFAIL	((gfp_t)1 << 13)
#define	__GFP_KSWAPD_RECLAIM	((gfp_t)1 << 14)
#define	__GFP_NOMEMALLOC	((gfp_t)1 << 15)
#define	__GFP_THISNODE		((gfp_t)1 << 16)
#define	__GFP_MOVABLE		((gfp_t)1 << 17)
#define	__GFP_ACCOUNT		((gfp_t)1 << 18)

/* Linux's "may sleep to reclaim" is our __GFP_WAIT.  */
#define	__GFP_DIRECT_RECLAIM	__GFP_WAIT
#define	__GFP_RECLAIM		(__GFP_DIRECT_RECLAIM | __GFP_KSWAPD_RECLAIM)

/*
 * XXX Linux sez nobody should be using this in new code.  We never
 * fail in the wait case anyway, so the point is moot.
 */
#define	__GFP_NOFAIL		0

/*
 * __GFP_NORETRY: one attempt, do not wait.  __GFP_RETRY_MAYFAIL: wait
 * for reclaim while it can still free memory, then fail rather than
 * wait forever (alloc_pages); kmalloc treats it as a sleeping
 * allocation, since kmem(9) has no bounded wait.
 */

struct page;

/*
 * Pages: alloc_pages(gfp, order) returns 2^order physically contiguous
 * pages, aligned to their size, as Linux's buddy allocator does.
 * __GFP_DMA32 keeps them below 4GB, __GFP_ZERO zeroes them,
 * __GFP_HIGH may use UVM's reserve.  Implemented in linux_page.c
 * (drmkms_linux).
 */
#define	PAGE_ALLOC_COSTLY_ORDER	3
#define	MAX_PAGE_ORDER		10

#define	alloc_pages		linux_alloc_pages
#define	__free_pages		linux___free_pages
#define	__get_free_pages	linux___get_free_pages
#define	free_pages		linux_free_pages

struct page *	alloc_pages(gfp_t, unsigned int);
void		__free_pages(struct page *, unsigned int);
unsigned long	__get_free_pages(gfp_t, unsigned int);
void		free_pages(unsigned long, unsigned int);

#define	alloc_page(gfp)			alloc_pages((gfp), 0)
#define	alloc_pages_node(nid, gfp, order)	alloc_pages((gfp), (order))
#define	__free_page(page)		__free_pages((page), 0)
#define	__get_free_page(gfp)		__get_free_pages((gfp), 0)
#define	get_zeroed_page(gfp)		__get_free_pages((gfp) | __GFP_ZERO, 0)
#define	free_page(addr)			free_pages((addr), 0)

static inline bool
gfpflags_allow_blocking(gfp_t gfp)
{
	return (gfp & (__GFP_WAIT|__GFP_NORETRY)) == __GFP_WAIT;
}

/* No memory cgroups: accounted allocations are ordinary ones.  */
#define	GFP_KERNEL_ACCOUNT	(GFP_KERNEL | __GFP_ACCOUNT)

#endif	/* _LINUX_GFP_H_ */
