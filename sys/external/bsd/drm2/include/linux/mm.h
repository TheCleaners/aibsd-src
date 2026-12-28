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

#include <linux/vmstat.h>
#include <linux/pfn.h>
#include <linux/shrinker.h>
#include <linux/slab.h>
#include <linux/sizes.h>
#include <linux/types.h>

struct file;
struct address_space;

/*
 * Remove user mappings of [holebegin, holebegin + holelen) (to the end
 * if holelen is 0) of a file's address space -- for DRM the device's
 * mmap offset space -- so that the next access faults again, e.g. when
 * TTM moves a buffer.  linux_mmap.c.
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
#define	PAGE_ALIGNED(x)		(((uintptr_t)(x) & (PAGE_SIZE-1)) == 0)
#define	offset_in_page(x)	((uintptr_t)(x) & (PAGE_SIZE-1))

#define	untagged_addr(x)	(x)

struct sysinfo {
	unsigned long totalram;
	unsigned long freeram;
	unsigned long totalhigh;	/* no high memory: 0 */
	unsigned long freehigh;
	uint32_t mem_unit;
};

static inline void
si_meminfo(struct sysinfo *si)
{

	si->totalram = uvmexp.npages;
	si->freeram = uvmexp.free;
	si->totalhigh = 0;
	si->freehigh = 0;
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

#define	kvmalloc	linux_kvmalloc
#define	kvfree		linux_kvfree
#define	kvrealloc	linux_kvrealloc

void *	kvmalloc(size_t, gfp_t);
void	kvfree(const void *);
void *	kvrealloc(const void *, size_t, gfp_t);

static inline void *
kvzalloc(size_t size, gfp_t gfp)
{

	return kvmalloc(size, gfp | __GFP_ZERO);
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
	return kvmalloc(nelem * elemsize, gfp);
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

/*
 * Folios and page references (linux_shmem.c).
 *
 * Only pages of shmem objects (UVM anonymous objects) are reference
 * counted: a reference is a wiring of the page in its object, so the
 * page daemon leaves it alone until the last folio_put, after which it
 * can be swapped out.  Pages from alloc_pages are owned by whoever
 * allocated them and are freed with __free_pages; put_page on one is a
 * bug, as on Linux for TTM's pages.
 */
#define	folio_get		linux_folio_get
#define	folio_put		linux_folio_put
#define	folio_lock		linux_folio_lock
#define	folio_trylock		linux_folio_trylock
#define	folio_unlock		linux_folio_unlock
#define	folio_mark_dirty	linux_folio_mark_dirty

void	folio_get(struct folio *);
void	folio_put(struct folio *);
void	folio_lock(struct folio *);
bool	folio_trylock(struct folio *);
void	folio_unlock(struct folio *);
bool	folio_mark_dirty(struct folio *);

static inline struct folio *
page_folio(struct page *page)
{
	return container_of(page, struct folio, page);
}

#define	folio_page(folio, n)	(&(folio)->page + (n))

static inline unsigned long
folio_nr_pages(const struct folio *folio __unused)
{
	return 1;
}

static inline unsigned int
folio_order(const struct folio *folio __unused)
{
	return 0;
}

static inline size_t
folio_size(const struct folio *folio __unused)
{
	return PAGE_SIZE;
}

static inline unsigned long
folio_pfn(const struct folio *folio)
{
	return atop(VM_PAGE_TO_PHYS(&folio->page.p_vmp));
}

/* Index in its shmem object, in pages.  */
static inline pgoff_t
folio_index(const struct folio *folio)
{
	return folio->page.p_vmp.offset >> PAGE_SHIFT;
}

static inline pgoff_t
folio_next_index(const struct folio *folio)
{
	return folio_index(folio) + folio_nr_pages(folio);
}

static inline struct page *
folio_file_page(struct folio *folio, pgoff_t index)
{
	KASSERT(index == folio_index(folio));
	return &folio->page;
}

static inline void *
folio_address(const struct folio *folio)
{
	return page_address(__UNCONST(&folio->page));
}

/*
 * Whether a process maps the folio: UVM keeps no count of a page's
 * mappings, and the callers ask only to choose pages to write out, which
 * the page daemon does here (writeback_iter): answered `no'.  Never
 * under writeback.
 */
#define	folio_mapped(folio)		((void)(folio), false)
#define	folio_test_writeback(folio)	((void)(folio), false)
#define	folio_test_pmd_mappable(folio)	((void)(folio), false)

/*
 * Writing a page out now is left to the page daemon: say the page was
 * not cleaned for I/O, so it stays dirty and the caller skips it.
 */
#define	folio_clear_dirty_for_io(folio)	((void)(folio), false)
#define	folio_set_reclaim(folio)	((void)(folio))
#define	folio_clear_reclaim(folio)	((void)(folio))

/* Page ageing is the page daemon's; references keep pages in memory.  */
#define	folio_mark_accessed(folio)	((void)(folio))
#define	mark_page_accessed(page)	((void)(page))

static inline void
get_page(struct page *page)
{
	folio_get(page_folio(page));
}

static inline void
put_page(struct page *page)
{
	folio_put(page_folio(page));
}

static inline bool
set_page_dirty(struct page *page)
{
	return folio_mark_dirty(page_folio(page));
}

#define	set_page_dirty_lock(page)	set_page_dirty(page)

#define	trylock_page(page)	folio_trylock(page_folio(page))
#define	unlock_page(page)	folio_unlock(page_folio(page))

/*
 * Mappings of Linux files into processes (linux_mmap.c).  See
 * <linux/mm_types.h> for vm_area_struct.
 */
#define	VM_NONE		0x00000000UL
#define	VM_READ		0x00000001UL
#define	VM_WRITE	0x00000002UL
#define	VM_EXEC		0x00000004UL
#define	VM_SHARED	0x00000008UL
#define	VM_MAYREAD	0x00000010UL
#define	VM_MAYWRITE	0x00000020UL
#define	VM_MAYEXEC	0x00000040UL
#define	VM_MAYSHARE	0x00000080UL
#define	VM_PFNMAP	0x00000400UL
#define	VM_LOCKED	0x00002000UL
#define	VM_IO		0x00004000UL
#define	VM_DONTCOPY	0x00020000UL
#define	VM_DONTEXPAND	0x00040000UL
#define	VM_NORESERVE	0x00200000UL
#define	VM_DONTDUMP	0x04000000UL
#define	VM_MIXEDMAP	0x10000000UL

#define	VM_FAULT_OOM		0x000001U
#define	VM_FAULT_SIGBUS		0x000002U
#define	VM_FAULT_MAJOR		0x000004U
#define	VM_FAULT_HWPOISON	0x000010U
#define	VM_FAULT_SIGSEGV	0x000040U
#define	VM_FAULT_NOPAGE		0x000100U
#define	VM_FAULT_LOCKED		0x000200U
#define	VM_FAULT_RETRY		0x000400U
#define	VM_FAULT_FALLBACK	0x000800U
#define	VM_FAULT_DONE_COW	0x001000U
#define	VM_FAULT_ERROR		(VM_FAULT_OOM | VM_FAULT_SIGBUS |	      \
				 VM_FAULT_SIGSEGV | VM_FAULT_HWPOISON |	      \
				 VM_FAULT_FALLBACK)

#define	FAULT_FLAG_WRITE		0x0001U
#define	FAULT_FLAG_MKWRITE		0x0002U
#define	FAULT_FLAG_ALLOW_RETRY		0x0004U
#define	FAULT_FLAG_RETRY_NOWAIT		0x0008U
#define	FAULT_FLAG_KILLABLE		0x0010U
#define	FAULT_FLAG_TRIED		0x0020U
#define	FAULT_FLAG_USER			0x0040U
#define	FAULT_FLAG_REMOTE		0x0080U
#define	FAULT_FLAG_INSTRUCTION		0x0100U
#define	FAULT_FLAG_INTERRUPTIBLE	0x0200U

static inline unsigned long
vma_pages(const struct vm_area_struct *vma)
{
	return (vma->vm_end - vma->vm_start) >> PAGE_SHIFT;
}

static inline unsigned long
vma_last_pgoff(const struct vm_area_struct *vma)
{
	return vma->vm_pgoff + vma_pages(vma) - 1;
}

static inline unsigned long
vma_end_pgoff(const struct vm_area_struct *vma)
{
	return vma->vm_pgoff + vma_pages(vma);
}

/*
 * A fault handler may drop the mmap lock and ask for a retry
 * (VM_FAULT_RETRY) once: when the fault allows retrying and is not
 * already the retry.
 */
static inline bool
fault_flag_allow_retry_first(unsigned int flags)
{
	return (flags & FAULT_FLAG_ALLOW_RETRY) != 0 &&
	    (flags & FAULT_FLAG_TRIED) == 0;
}

/* Private, writable: copy-on-write.  Refused by every DRM mmap.  */
static inline bool
vma_is_cow_mapping(const struct vm_area_struct *vma)
{
	return (vma->vm_flags & (VM_SHARED | VM_MAYWRITE)) == VM_MAYWRITE;
}

static inline bool
vma_is_anonymous(const struct vm_area_struct *vma)
{
	return vma->vm_ops == NULL;
}

static inline void
vm_flags_set(struct vm_area_struct *vma, vm_flags_t flags)
{
	vma->vm_flags |= flags;
}

static inline void
vm_flags_clear(struct vm_area_struct *vma, vm_flags_t flags)
{
	vma->vm_flags &= ~flags;
}

static inline void
vm_flags_mod(struct vm_area_struct *vma, vm_flags_t set, vm_flags_t clear)
{
	vma->vm_flags = (vma->vm_flags | set) & ~clear;
}

/* The protection a mapping with these flags gets: UVM's, write-back.  */
static inline pgprot_t
vm_get_page_prot(vm_flags_t flags)
{
	pgprot_t prot = 0;

	if (flags & VM_READ)
		prot |= VM_PROT_READ;
	if (flags & VM_WRITE)
		prot |= VM_PROT_WRITE;
	if (flags & VM_EXEC)
		prot |= VM_PROT_EXECUTE;
	return prot;
}

static inline pgprot_t
vma_get_page_prot(const struct vm_area_struct *vma)
{
	return vma->vm_page_prot;
}

#define	vma_set_file		linux_vma_set_file
#define	vmf_insert_pfn		linux_vmf_insert_pfn
#define	vmf_insert_pfn_prot	linux_vmf_insert_pfn_prot
#define	vmf_insert_page		linux_vmf_insert_page
#define	vmf_insert_mixed	vmf_insert_pfn	/* no page is counted */
#define	vm_insert_page		linux_vm_insert_page
#define	find_vma_intersection	linux_find_vma_intersection
#define	remap_pfn_range		linux_remap_pfn_range
#define	mmap_read_lock		linux_mmap_read_lock
#define	mmap_read_trylock	linux_mmap_read_trylock
#define	mmap_read_unlock	linux_mmap_read_unlock
#define	mmap_write_lock		linux_mmap_write_lock
#define	mmap_write_unlock	linux_mmap_write_unlock

void		vma_set_file(struct vm_area_struct *, struct file *);
vm_fault_t	vmf_insert_pfn(struct vm_area_struct *, unsigned long,
		    unsigned long);
vm_fault_t	vmf_insert_pfn_prot(struct vm_area_struct *, unsigned long,
		    unsigned long, pgprot_t);
vm_fault_t	vmf_insert_page(struct vm_area_struct *, unsigned long,
		    struct page *);
int		vm_insert_page(struct vm_area_struct *, unsigned long,
		    struct page *);
int		remap_pfn_range(struct vm_area_struct *, unsigned long,
		    unsigned long, unsigned long, pgprot_t);
void		mmap_read_lock(struct mm_struct *);
bool		mmap_read_trylock(struct mm_struct *);
void		mmap_read_unlock(struct mm_struct *);
void		mmap_write_lock(struct mm_struct *);
void		mmap_write_unlock(struct mm_struct *);

#define	io_remap_pfn_range(vma, addr, pfn, size, prot)			      \
	remap_pfn_range((vma), (addr), (pfn), (size), (prot))

/* Huge page mappings: none; the handler falls back to single pages.  */
static inline vm_fault_t
vmf_insert_pfn_pmd(struct vm_fault *vmf __unused, unsigned long pfn __unused,
    bool write __unused)
{
	return VM_FAULT_FALLBACK;
}

void	linux_mmap_init(void);
void	linux_mmap_fini(void);

/* For linux_kfile.c: fo_mmap of a Linux file.  */
#define	linux_file_mmap		linux_linux_file_mmap
int	linux_file_mmap(struct file *, off_t *, size_t, int, int *, int *,
	    struct uvm_object **, int *);

/* All pages are on node 0 (<linux/numa.h>).  */
static inline int
page_to_nid(const struct page *page)
{
	(void)page;
	return 0;
}

/*
 * split_page: make the pages of a 2^order run from alloc_pages freeable
 * one at a time.  Each page of a run is an ordinary vm_page, which
 * __free_pages(page, 0) can free alone, so there is nothing to do.
 */
static inline void
split_page(struct page *page, unsigned int order)
{
	(void)page;
	(void)order;
}

/*
 * Linux can zero pages when they are freed (init_on_free=1, off by
 * default), and code that clears pages itself skips that work if so.
 * UVM zeroes pages when they are allocated zeroed, not when freed.
 */
static inline bool
want_init_on_free(void)
{
	return false;
}

/* Zero one page through a kernel address.  */
static inline void
clear_page(void *addr)
{
	memset(addr, 0, PAGE_SIZE);
}

/* The kernel address of a page (direct map).  */
#define	page_to_virt(page)	page_address(page)

/* Whether frame pfn is RAM that UVM manages.  */
static inline bool
page_is_ram(unsigned long pfn)
{
	return PHYS_TO_VM_PAGE(ptoa((paddr_t)pfn)) != NULL;
}

static inline int
pfn_to_nid(unsigned long pfn)
{
	(void)pfn;
	return 0;
}

/* The mapping permission bits of vm_flags.  */
#define	VM_ACCESS_FLAGS		(VM_READ | VM_WRITE | VM_EXEC)

#include <linux/cleanup.h>
DEFINE_FREE(kvfree, void *, if (_T != NULL) kvfree(_T))

/*
 * Pages of the current process for a device (linux_gup.c).
 */
#define	FOLL_WRITE	0x01
#define	FOLL_LONGTERM	0x100

/*
 * The first VMA of mm that overlaps [start, end), or NULL: what is
 * mapped, by whomever.  mm must be locked.  The result is good until the
 * lock is dropped or this thread asks again.
 */
struct vm_area_struct *
	find_vma_intersection(struct mm_struct *, unsigned long,
	    unsigned long);

/* The one that addr is in, under the same rules.  */
#define	vma_lookup		linux_vma_lookup

struct vm_area_struct *
	vma_lookup(struct mm_struct *, unsigned long);

#define	get_user_pages		linux_get_user_pages
#define	get_user_pages_fast	linux_get_user_pages_fast
#define	pin_user_pages		linux_pin_user_pages
#define	pin_user_pages_fast	linux_pin_user_pages_fast
#define	unpin_user_page		linux_unpin_user_page
#define	unpin_user_pages	linux_unpin_user_pages
#define	unpin_user_pages_dirty_lock	linux_unpin_user_pages_dirty_lock

long	get_user_pages(unsigned long, unsigned long, unsigned int,
	    struct page **);
int	get_user_pages_fast(unsigned long, int, unsigned int, struct page **);
long	pin_user_pages(unsigned long, unsigned long, unsigned int,
	    struct page **);
int	pin_user_pages_fast(unsigned long, int, unsigned int, struct page **);
void	unpin_user_page(struct page *);
void	unpin_user_pages(struct page **, unsigned long);
void	unpin_user_pages_dirty_lock(struct page **, unsigned long, bool);

void	linux_gup_again(struct page *);
void	linux_gup_init(void);
void	linux_gup_fini(void);

/* The first VMA of mm that ends above addr, under the same rules.  */
static inline struct vm_area_struct *
find_vma(struct mm_struct *mm, unsigned long addr)
{

	return find_vma_intersection(mm, addr, ULONG_MAX);
}

/*
 * The VMAs of a process over a range, in order: the entries of its map,
 * of which there may be several for what is one VMA on Linux.  mm must be
 * locked for as long as they are looked at.
 */
struct vma_iterator {
	struct mm_struct	*vmi_mm;
	unsigned long		vmi_addr;
};
#define	VMA_ITERATOR(name, mm, addr)					      \
	struct vma_iterator name = { .vmi_mm = (mm), .vmi_addr = (addr) }

static inline struct vm_area_struct *
vma_find(struct vma_iterator *vmi, unsigned long max)
{
	struct vm_area_struct *vma;

	if (vmi->vmi_addr >= max)
		return NULL;
	vma = find_vma_intersection(vmi->vmi_mm, vmi->vmi_addr, max);
	vmi->vmi_addr = vma != NULL ? vma->vm_end : max;
	return vma;
}
#define	for_each_vma_range(vmi, vma, end)				      \
	while (((vma) = vma_find(&(vmi), (end))) != NULL)

static inline void
release_pages(struct page **pages, int nr)
{
	int i;

	for (i = 0; i < nr; i++)
		put_page(pages[i]);
}

/* A page frame number as a physical address, and back.  */
#define	PFN_PHYS(pfn)	((phys_addr_t)(pfn) << PAGE_SHIFT)
#define	PHYS_PFN(pa)	((unsigned long)((pa) >> PAGE_SHIFT))

/* No separate notion of fatal signals: taken without interruption.  */
#define	mmap_write_lock_killable(mm)	(mmap_write_lock(mm), 0)

#endif  /* _LINUX_MM_H_ */
