/*	$NetBSD: vmalloc.h,v 1.12 2022/02/26 15:57:22 rillig Exp $	*/

/*-
 * Copyright (c) 2013, 2018 The NetBSD Foundation, Inc.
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

#ifndef _LINUX_VMALLOC_H_
#define _LINUX_VMALLOC_H_

#include <uvm/uvm_extern.h>

#include <linux/mm.h>
#include <linux/mm_types.h>
#include <linux/overflow.h>
#include <linux/slab.h>

#include <asm/page.h>
#include <asm/pgtable.h>

struct notifier_block;

/*
 * vmalloc memory: wired, page-aligned, virtually contiguous, walked page
 * by page (vmalloc_to_page); linux_page.c.  kvmalloc (<linux/mm.h>) gives
 * kmalloc memory up to a page and vmalloc memory beyond, and kvfree
 * frees either.
 */
#define	is_vmalloc_addr		linux_is_vmalloc_addr
#define	vfree			linux_vfree
#define	vmalloc_gfp		linux_vmalloc_gfp
#define	vmalloc_size		linux_vmalloc_size

bool	is_vmalloc_addr(const void *);
void *	vmalloc_gfp(unsigned long, gfp_t);
size_t	vmalloc_size(const void *);
void	vfree(const void *);

static inline void *
vmalloc(unsigned long size)
{
	return vmalloc_gfp(size, GFP_KERNEL);
}

static inline void *
vmalloc_user(unsigned long size)
{
	return vmalloc_gfp(size, GFP_KERNEL | __GFP_ZERO);
}

static inline void *
vzalloc(unsigned long size)
{
	return vmalloc_gfp(size, GFP_KERNEL | __GFP_ZERO);
}

/* n objects of size bytes, NULL if the product overflows.  */
static inline void *
vmalloc_array(size_t n, size_t size)
{

	if (size != 0 && n > SIZE_MAX / size)
		return NULL;
	return vmalloc(n * size);
}

static inline void *
vcalloc(size_t n, size_t size)
{

	if (size != 0 && n > SIZE_MAX / size)
		return NULL;
	return vzalloc(n * size);
}

/*
 * vmap(pages, count, flags, prot): map pages into contiguous kernel
 * virtual space; vunmap(addr) undoes it.  vmap_pfn does the same for
 * page frame numbers (device memory included).  A page with a cache
 * mode other than write-back (set_pages_array_wc, ...) is mapped with
 * its own mode whatever prot says, so that no differently-cached alias
 * exists.  linux_page.c.
 */
#define	VM_MAP		0x0004
#define	VM_IOREMAP	0x0001
#define	VM_USERMAP	0x0008	/* may be mapped by users: no difference */
#define	VM_MAP_PUT_PAGES 0x0200

#define	vmap		linux_vmap
#define	vunmap		linux_vunmap
#define	vmap_pfn	linux_vmap_pfn

void *	vmap(struct page **, unsigned int, unsigned long, pgprot_t);
void	vunmap(const void *);
void *	vmap_pfn(unsigned long *, unsigned int, pgprot_t);

void	linux_page_init(void);
void	linux_page_fini(void);

/* The page behind an address of vmalloc (or any wired kernel) memory.  */
static inline struct page *
vmalloc_to_page(const void *va)
{
	return virt_to_page(va);
}

static inline int
register_vmap_purge_notifier(struct notifier_block *nb __unused)
{
	return 0;
}

static inline int
unregister_vmap_purge_notifier(struct notifier_block *nb __unused)
{
	return 0;
}

#endif  /* _LINUX_VMALLOC_H_ */
