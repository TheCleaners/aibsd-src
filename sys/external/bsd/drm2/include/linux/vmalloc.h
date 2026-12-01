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
 * XXX vmalloc and kvmalloc both use kmalloc.  If you change that, be
 * sure to update this so kvfree in <linux/mm.h> still works on vmalloc
 * addresses.
 */

static inline bool
is_vmalloc_addr(void *addr)
{
	return true;
}

static inline void *
vmalloc(unsigned long size)
{
	return kmalloc(size, GFP_KERNEL);
}

static inline void *
vmalloc_user(unsigned long size)
{
	return kzalloc(size, GFP_KERNEL);
}

static inline void *
vzalloc(unsigned long size)
{
	return kzalloc(size, GFP_KERNEL);
}

static inline void
vfree(void *ptr)
{
	kfree(ptr);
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
#define	VM_MAP_PUT_PAGES 0x0200

#define	vmap		linux_vmap
#define	vunmap		linux_vunmap
#define	vmap_pfn	linux_vmap_pfn

void *	vmap(struct page **, unsigned int, unsigned long, pgprot_t);
void	vunmap(const void *);
void *	vmap_pfn(unsigned long *, unsigned int, pgprot_t);

void	linux_page_init(void);
void	linux_page_fini(void);

/* vmalloc memory is kmalloc memory (above): any kernel address.  */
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
