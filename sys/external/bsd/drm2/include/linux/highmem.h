/*	$NetBSD: highmem.h,v 1.6 2021/12/19 10:51:24 riastradh Exp $	*/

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

#ifndef _LINUX_HIGHMEM_H_
#define _LINUX_HIGHMEM_H_

#include <sys/types.h>
#include <sys/queue.h>

#include <uvm/uvm_extern.h>

#include <linux/kernel.h>
#include <linux/mm.h>
#include <linux/mm_types.h>

#include <asm/page.h>
#include <asm/pgtable.h>

/*
 * Renamed for greppable nm output.  Object-like, so that Linux code
 * with members of these names (nouveau's memory ops have a kmap) is
 * renamed consistently instead of expanded as calls.
 */
#define	kmap			linux_kmap
#define	kmap_atomic		linux_kmap_atomic
#define	kunmap			linux_kunmap
#define	kunmap_atomic		linux_kunmap_atomic

/* XXX Kludge!  */
#define	kmap_atomic_prot(page, prot)	kmap_atomic(page)

int	linux_kmap_init(void);
void	linux_kmap_fini(void);

void *	kmap_atomic(struct page *);
void	kunmap_atomic(void *);

void *	kmap(struct page *);
void	kunmap(struct page *);

/* 64-bit kernels have no high memory: every page has a direct mapping.  */
#define	PageHighMem(page)	false

/*
 * kmap_local_page: a short-lived mapping, valid in this thread.  It is
 * the direct map wherever there is one (amd64, aarch64), which already
 * has the page's cache mode; elsewhere it falls back to kmap_atomic,
 * which does not nest.
 */
static inline void *
kmap_local_page(struct page *page)
{
	void *va = page_address(page);

	return va != NULL ? va : kmap_atomic(page);
}

static inline void *
kmap_local_page_prot(struct page *page, pgprot_t prot __unused)
{
	return kmap_local_page(page);
}

/* Any address inside the mapped page will do, as on Linux.  */
static inline void
kunmap_local(const void *addr)
{
	vaddr_t va = trunc_page((vaddr_t)addr);
	struct page *page = virt_to_page((const void *)va);

	if (page == NULL || page_address(page) != (void *)va)
		kunmap_atomic((void *)va);
}

/* From the panic handler: only if no lock or mapping is needed.  */
static inline void *
kmap_local_page_try_from_panic(struct page *page)
{
	return page_address(page);
}

static inline void
copy_highpage(struct page *to, struct page *from)
{
	char *dst = kmap_local_page(to);
	char *src = kmap_local_page(from);

	memcpy(dst, src, PAGE_SIZE);
	kunmap_local(src);
	kunmap_local(dst);
}

static inline void
clear_highpage(struct page *page)
{
	char *va = kmap_local_page(page);

	memset(va, 0, PAGE_SIZE);
	kunmap_local(va);
}

static inline void
memcpy_from_page(char *to, struct page *page, size_t offset, size_t len)
{
	char *from = kmap_local_page(page);

	KASSERT(offset + len <= PAGE_SIZE);
	memcpy(to, from + offset, len);
	kunmap_local(from);
}

static inline void
memcpy_to_page(struct page *page, size_t offset, const char *from,
    size_t len)
{
	char *to = kmap_local_page(page);

	KASSERT(offset + len <= PAGE_SIZE);
	memcpy(to + offset, from, len);
	kunmap_local(to);
}

#endif  /* _LINUX_HIGHMEM_H_ */
