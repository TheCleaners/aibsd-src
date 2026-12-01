/*	$NetBSD: mm.h,v 1.25 2026/10/16 14:50:25 riastradh Exp $	*/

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

#ifndef _LINUX_MM_H_
#define _LINUX_MM_H_

#include <dev/mm.h>

#include <uvm/uvm_extern.h>
#include <uvm/uvm_object.h>

#include <asm/page.h>

#include <linux/pfn.h>
#include <linux/shrinker.h>
#include <linux/slab.h>
#include <linux/sizes.h>
#include <linux/types.h>

struct file;
struct address_space;

/*
 * Remove user mappings of [holebegin, holebegin + holelen) of a file's
 * address space (for DRM: the device's mmap offset space), e.g. when
 * TTM moves a buffer.  NOT YET IMPLEMENTED: panics, rather than leave
 * stale mappings behind silently.  See linux_mm.c.
 */
#define	unmap_mapping_range	linux_unmap_mapping_range
void	unmap_mapping_range(struct address_space *, loff_t, loff_t, int);

/* XXX Ugh bletch!  Whattakludge!  Linux's sense is reversed...  */
#undef	PAGE_MASK
#define	PAGE_MASK	(~(PAGE_SIZE-1))

/*
 * UVM's round_page and trunc_page are written with NetBSD's PAGE_MASK
 * (PAGE_SIZE - 1); with Linux's above they would silently compute
 * garbage (round_page(12289) == 1).  Define them without it.
 */
#undef	round_page
#undef	trunc_page
#define	round_page(x)	(((x) + (PAGE_SIZE - 1)) & ~(PAGE_SIZE - 1))
#define	trunc_page(x)	((x) & ~(PAGE_SIZE - 1))

#define	PAGE_ALIGN(x)		(((x) + (PAGE_SIZE-1)) & ~(PAGE_SIZE-1))
#define	offset_in_page(x)	((uintptr_t)(x) & (PAGE_SIZE-1))

#define	untagged_addr(x)	(x)

struct sysinfo {
	unsigned long totalram;
	unsigned long totalhigh;
	uint32_t mem_unit;
};

static inline void
si_meminfo(struct sysinfo *si)
{

	si->totalram = uvmexp.npages;
	si->totalhigh = 0;
	si->mem_unit = PAGE_SIZE;
	/* XXX Fill in more as needed.  */
}

static inline size_t
si_mem_available(void)
{

	/* XXX ? */
	return uvmexp.free;
}

static inline unsigned long
vm_mmap(struct file *file __unused, unsigned long base __unused,
    unsigned long size __unused, unsigned long prot __unused,
    unsigned long flags __unused, unsigned long token __unused)
{

	return -ENODEV;
}

static inline unsigned long
totalram_pages(void)
{

	return uvmexp.npages;
}

static inline unsigned long
get_num_physpages(void)
{

	return uvmexp.npages;
}

static inline void *
kvmalloc(size_t size, gfp_t gfp)
{

	return kmalloc(size, gfp);
}

static inline void *
kvzalloc(size_t size, gfp_t gfp)
{

	return kmalloc(size, gfp | __GFP_ZERO);
}

static inline void *
kvcalloc(size_t nelem, size_t elemsize, gfp_t gfp)
{

	KASSERT(elemsize > 0);
	if (SIZE_MAX/elemsize < nelem)
		return NULL;
	return kvzalloc(nelem * elemsize, gfp);
}

static inline void *
kvmalloc_array(size_t nelem, size_t elemsize, gfp_t gfp)
{

	KASSERT(elemsize != 0);
	if (nelem > SIZE_MAX/elemsize)
		return NULL;
	return kmalloc(nelem * elemsize, gfp);
}

/*
 * XXX kvfree must additionally work on kmalloc (linux/slab.h) and
 * vmalloc (linux/vmalloc.h).  If you change either of those, be sure
 * to change this too.
 */

static inline void
kvfree(void *ptr)
{
	kfree(ptr);
}

static inline void
set_page_dirty(struct page *page)
{
	struct vm_page *pg = &page->p_vmp;

	/* XXX */
	if (pg->uobject != NULL) {
		rw_enter(pg->uobject->vmobjlock, RW_WRITER);
		uvm_pagemarkdirty(pg, UVM_PAGE_STATUS_DIRTY);
		rw_exit(pg->uobject->vmobjlock);
	} else {
		uvm_pagemarkdirty(pg, UVM_PAGE_STATUS_DIRTY);
	}
}

/* As k{m,z}alloc_obj{,s} in <linux/slab.h>, for large objects.  */
#define	kvmalloc_obj(VAR, ...)						      \
	((__typeof__(VAR) *)kvmalloc(sizeof(VAR),			      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
#define	kvzalloc_obj(VAR, ...)						      \
	((__typeof__(VAR) *)kvzalloc(sizeof(VAR),			      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
#define	kvmalloc_objs(VAR, N, ...)					      \
	((__typeof__(VAR) *)kvmalloc_array((N), sizeof(VAR),		      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
#define	kvzalloc_objs(VAR, N, ...)					      \
	((__typeof__(VAR) *)kvcalloc((N), sizeof(VAR),			      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))

static inline void *
kvrealloc(const void *ptr, size_t size, gfp_t gfp)
{
	/* kvmalloc is kmalloc here (see above), so krealloc applies.  */
	return krealloc(__UNCONST(ptr), size, gfp);
}

/*
 * Page <-> kernel address, through the direct map (RAM only; NULL where
 * there is none -- use kmap there).
 */
static inline void *
page_address(struct page *page)
{
#ifdef __HAVE_MM_MD_DIRECT_MAPPED_PHYS
	vaddr_t va;

	if (mm_md_direct_mapped_phys(VM_PAGE_TO_PHYS(&page->p_vmp), &va))
		return (void *)va;
#endif
	return NULL;
}

static inline struct page *
virt_to_page(const void *va)
{
	paddr_t pa;
	struct vm_page *pg;

	if (!pmap_extract(pmap_kernel(), (vaddr_t)va, &pa))
		return NULL;
	pg = PHYS_TO_VM_PAGE(trunc_page(pa));
	return pg == NULL ? NULL : container_of(pg, struct page, p_vmp);
}

/* The n-th page after page, in physical memory.  */
static inline struct page *
nth_page(struct page *page, unsigned long n)
{
	struct vm_page *pg;

	pg = PHYS_TO_VM_PAGE(VM_PAGE_TO_PHYS(&page->p_vmp) + ptoa(n));
	KASSERT(pg != NULL);
	return container_of(pg, struct page, p_vmp);
}

#endif  /* _LINUX_MM_H_ */
