/*	$NetBSD: pagemap.h,v 1.6 2021/12/19 11:33:49 riastradh Exp $	*/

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

#ifndef _LINUX_PAGEMAP_H_
#define _LINUX_PAGEMAP_H_

#include <sys/types.h>

#include <linux/gfp.h>
#include <linux/highmem.h>
#include <linux/fs.h>
#include <linux/uaccess.h>

struct uvm_object;

static inline int
fault_in_multipages_readable(const char *uaddr __unused, size_t len __unused)
{
	return 0;
}

static inline int
fault_in_multipages_writeable(char *uaddr __unused, size_t len __unused)
{
	return 0;
}

/*
 * Per-mapping allocation flags and state (shmem files).  Pages a caller
 * holds references to are wired, so they cannot be evicted whatever the
 * unevictable flag says; the flag is kept for mapping_unevictable.
 */
#define	AS_UNEVICTABLE		__BIT(0)

static inline gfp_t
mapping_gfp_mask(const struct address_space *mapping)
{
	return mapping->a_gfp != 0 ? mapping->a_gfp : GFP_HIGHUSER;
}

static inline void
mapping_set_gfp_mask(struct address_space *mapping, gfp_t gfp)
{
	mapping->a_gfp = gfp;
}

static inline gfp_t
mapping_gfp_constraint(const struct address_space *mapping, gfp_t gfp)
{
	return mapping_gfp_mask(mapping) & gfp;
}

static inline void
mapping_set_unevictable(struct address_space *mapping)
{
	mapping->a_flags |= AS_UNEVICTABLE;
}

static inline void
mapping_clear_unevictable(struct address_space *mapping)
{
	mapping->a_flags &= ~AS_UNEVICTABLE;
}

static inline bool
mapping_unevictable(const struct address_space *mapping)
{
	return (mapping->a_flags & AS_UNEVICTABLE) != 0;
}

/* Drops clean, unused page-cache pages: shmem pages are never clean.  */
static inline unsigned long
invalidate_mapping_pages(struct address_space *mapping __unused,
    pgoff_t start __unused, pgoff_t end __unused)
{
	return 0;
}

/* The page offset, in the mapped file, of user address ADDRESS.  */
static inline pgoff_t
linear_page_index(const struct vm_area_struct *vma, unsigned long address)
{
	return ((address - vma->vm_start) >> PAGE_SHIFT) + vma->vm_pgoff;
}

#endif  /* _LINUX_PAGEMAP_H_ */
