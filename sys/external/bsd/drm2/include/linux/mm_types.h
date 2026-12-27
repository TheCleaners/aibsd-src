/*	$NetBSD: mm_types.h,v 1.8 2021/12/19 11:32:25 riastradh Exp $	*/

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

#ifndef _LINUX_MM_TYPES_H_
#define _LINUX_MM_TYPES_H_

#include <linux/file_netbsd.h>	/* struct file is Linux's */

#include <sys/types.h>		/* for uvm_page.h */

#include <uvm/uvm_page.h>	/* XXX don't expose this */

#include <linux/completion.h>
#include <linux/maple_tree.h>	/* as Linux: the mm's VMA tree */
#include <linux/gfp.h>
#include <linux/types.h>
#include <linux/rwsem.h>

struct address_space;

/* A UVM protection ored with a pmap cache mode; see <asm/pgtable.h>.  */
typedef unsigned pgprot_t;

/*
 * struct page is a struct vm_page: pages[i] and &vm_pages[i] are the
 * same memory, so container_of works both ways and arrays of pages
 * index as arrays of vm_pages.
 *
 * Linux code also uses a few struct page fields of its own while a
 * driver owns the page (a page from alloc_pages: no object, no anon).
 * They overlay vm_page fields that UVM does not read for such a page:
 *
 *	lru	 pageq -- used by the free lists and by uvm_pglistalloc's
 *		 result list, neither of which holds an allocated page.
 *	mapping	 loan_count, and wire_count where pointers have 64 bits
 *		 -- read only for pages of objects and anons, and by
 *		 uvm_pagefree.  A non-zero value makes the page look
 *		 loaned or wired, harmlessly: UVM has no reason to look.
 *	private	 offset -- meaningful only with an object.
 *
 * Not pdqueue: a page freed from a paging queue is unlinked later, when
 * its CPU's batch of page-daemon intents is processed, so it can still
 * be on a queue when it is allocated again.  The page daemon owns
 * pdqueue (and pqflags) for every page, always.
 *
 * __free_pages clears the overlaid fields before UVM gets the page
 * back.  vm_page does not grow.
 */
struct page {
	union {
		struct vm_page	p_vmp;
		struct {
			struct list_head lru;
			char	__p_pad0[offsetof(struct vm_page, loan_count) -
				    sizeof(struct list_head)];
			struct address_space *mapping;
			char	__p_pad1[offsetof(struct vm_page, offset) -
				    offsetof(struct vm_page, loan_count) -
				    sizeof(struct address_space *)];
			unsigned long private;
		};
	};
};

__CTASSERT(sizeof(struct page) == sizeof(struct vm_page));
__CTASSERT(offsetof(struct page, lru) == offsetof(struct vm_page, pageq));
__CTASSERT(sizeof(struct list_head) <=
    sizeof(((struct vm_page *)0)->pageq));
__CTASSERT(offsetof(struct page, mapping) ==
    offsetof(struct vm_page, loan_count));
__CTASSERT(offsetof(struct vm_page, wire_count) ==
    offsetof(struct vm_page, loan_count) + sizeof(uint32_t));
__CTASSERT(offsetof(struct page, mapping) + sizeof(void *) <=
    offsetof(struct vm_page, wire_count) + sizeof(uint32_t));
__CTASSERT(offsetof(struct page, private) ==
    offsetof(struct vm_page, offset));
__CTASSERT(sizeof(unsigned long) <= sizeof(voff_t));

/*
 * A folio is a group of pages handled as one.  Here every folio is a
 * single page (shmem objects are made of single pages, and TTM does not
 * make compound pages), so a folio is its page.
 */
struct folio {
	struct page	page;
};

/*
 * Address spaces and mappings (linux_mmap.c).
 *
 * A Linux mm is a NetBSD vmspace.  A vm_area_struct describes one mmap
 * of a Linux file and is shared by every UVM map entry that maps it (an
 * entry split by munmap/mprotect, a copy made by fork): its addresses
 * are relative to the mapping -- vm_start is 0, vm_end its size -- so
 * they stay valid however UVM moves or splits the entries.  (Only for
 * files whose offsets are addresses, FMODE_NB_VADDR, they are real ones.)
 */
#define	mm_struct	vmspace

struct file;
struct linux_vma;

typedef unsigned long vm_flags_t;
typedef unsigned int vm_fault_t;

struct vm_area_struct;
struct vm_fault;

struct vm_operations_struct {
	void		(*open)(struct vm_area_struct *);
	void		(*close)(struct vm_area_struct *);
	int		(*may_split)(struct vm_area_struct *, unsigned long);
	int		(*mremap)(struct vm_area_struct *);
	vm_fault_t	(*fault)(struct vm_fault *);
	vm_fault_t	(*huge_fault)(struct vm_fault *, unsigned int);
	vm_fault_t	(*page_mkwrite)(struct vm_fault *);
	vm_fault_t	(*pfn_mkwrite)(struct vm_fault *);
	int		(*access)(struct vm_area_struct *, unsigned long, void *,
			    int, int);
	const char	*(*name)(struct vm_area_struct *);
};

struct vm_area_struct {
	unsigned long			vm_start;	/* 0, or an address */
	unsigned long			vm_end;		/* the size */
	struct mm_struct		*vm_mm;
	pgprot_t			vm_page_prot;
	vm_flags_t			vm_flags;
	unsigned long			vm_pgoff;	/* in the file */
	struct file			*vm_file;
	void				*vm_private_data;
	const struct vm_operations_struct *vm_ops;

	struct linux_vma		*vm_nb;		/* NetBSD */
};

struct vm_fault {
	struct vm_area_struct	*vma;
	gfp_t			gfp_mask;
	pgoff_t			pgoff;		/* in the file */
	unsigned long		address;	/* vm_start-relative */
	unsigned int		flags;		/* FAULT_FLAG_* */
	struct page		*page;		/* returned by ->fault */
};

/* VMA flags as a value (7.x).  */
typedef struct {
	unsigned long	__vma_flags;
} vma_flags_t;

#define	VMA_NORESERVE_BIT	21
#define	mk_vma_flags(bit)	((vma_flags_t){ .__vma_flags = 1UL << (bit) })
#define	EMPTY_VMA_FLAGS		((vma_flags_t){ .__vma_flags = 0 })

#define	page_private(p)		((p)->private)
#define	set_page_private(p, v)	((void)((p)->private = (v)))


static inline unsigned
pgprot_val(pgprot_t pgprot)
{
	return pgprot;
}

#endif  /* _LINUX_MM_TYPES_H_ */
