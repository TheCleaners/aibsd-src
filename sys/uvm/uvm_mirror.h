/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _UVM_UVM_MIRROR_H_
#define	_UVM_UVM_MIRROR_H_

/*
 * Memory of a process that a device uses too, for as long as the process has
 * it: see uvm_mirror(9).
 */

#ifdef _KERNEL

#include <sys/atomic.h>

struct uvm_mirror;
struct uvm_mirror_space;
struct uvm_object;
struct vm_map;
struct vmspace;

/* Why a range is called back. */
enum uvm_mirror_why {
	UVM_MIRROR_UNMAP,	/* the mappings go */
	UVM_MIRROR_PROTECT,	/* they get another protection */
	UVM_MIRROR_CLEAR,	/* the pages go, the mappings stay */
	UVM_MIRROR_FORK,	/* the pages are going to be shared */
	UVM_MIRROR_EXIT,	/* the address space ends */
	UVM_MIRROR_RECLAIM,	/* memory is short */
};

struct uvm_mirror_ops {
	/*
	 * Stop the device using [start, end).  May sleep, and has to wait
	 * until the device has stopped.  The map may be locked.
	 */
	void	(*umo_invalidate)(void *arg, vaddr_t start, vaddr_t end,
		    enum uvm_mirror_why why, u_long seq);
};

int	uvm_mirror_create(struct vmspace *, vaddr_t, vsize_t,
	    const struct uvm_mirror_ops *, void *, struct uvm_mirror **,
	    u_long *);
void	uvm_mirror_remove(struct uvm_mirror *);
void	uvm_mirror_hold(struct uvm_mirror *);
void	uvm_mirror_rele(struct uvm_mirror *);
u_long	uvm_mirror_read_begin(struct uvm_mirror *);
int	uvm_mirror_getpages(struct uvm_mirror *, vaddr_t, u_long, int, u_long,
	    uintptr_t *);

/* What uvm_mirror_getpages() gives: a page, and whether to write to it. */
#define	UVM_MIRROR_WRITE	((uintptr_t)1)
#define	UVM_MIRROR_PAGE(s)						\
	((struct vm_page *)((uintptr_t)(s) & ~UVM_MIRROR_WRITE))

/*
 * For UVM.  A change of a map between begin and end, which nest, has no
 * device using the range.  Where nobody has subscribed this is one test.
 */
void	uvm_mirror_space_begin(struct uvm_mirror_space *, vaddr_t, vaddr_t,
	    enum uvm_mirror_why);
void	uvm_mirror_space_end(struct uvm_mirror_space *);
void	uvm_mirror_space_exit(struct uvm_mirror_space *);
void	uvm_mirror_space_free(struct uvm_mirror_space *);

#define	uvm_mirror_begin(map, start, end, why)				\
do {									\
	if (__predict_false((map)->mirrors != NULL))			\
		uvm_mirror_space_begin((map)->mirrors, start, end, why); \
} while (/*CONSTCOND*/0)

#define	uvm_mirror_end(map)						\
do {									\
	if (__predict_false((map)->mirrors != NULL))			\
		uvm_mirror_space_end((map)->mirrors);			\
} while (/*CONSTCOND*/0)

/*
 * The same for an object that gives up pages by itself.  uo_mirror counts
 * by UVM_MIRROR_CUT those who are at it; UVM_MIRROR_USED is set for good
 * once a mirror has had a page of the object.
 */
#define	UVM_MIRROR_USED		1u
#define	UVM_MIRROR_CUT		2u

void	uvm_mirror_object_begin(struct uvm_object *, voff_t, voff_t);
void	uvm_mirror_object_end(struct uvm_object *);
bool	uvm_mirror_object_use(struct uvm_object *);

void	uvm_mirror_kick(void);

/* Pages that mirrors have pinned. */
extern u_long uvm_mirrored;

/* Wired pages but for those, which can be had back: against wiredmax. */
#define	UVM_WIRED_FIRM()						\
	MAX(0, uvmexp.wired - (int)atomic_load_relaxed(&uvm_mirrored))

#endif /* _KERNEL */

#endif /* _UVM_UVM_MIRROR_H_ */
