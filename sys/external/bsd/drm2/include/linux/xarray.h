/*	$NetBSD: xarray.h,v 1.9 2021/12/19 12:05:25 riastradh Exp $	*/

/*-
 * Copyright (c) 2020 The NetBSD Foundation, Inc.
 * All rights reserved.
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

#ifndef	_LINUX_XARRAY_H_
#define	_LINUX_XARRAY_H_

#include <sys/rbtree.h>
#include <sys/lwp.h>
#include <sys/mutex.h>

#include <linux/slab.h>
#include <linux/static_init_netbsd.h>

struct xarray;
struct xa_limit;

struct xa_limit {
	uint32_t	max;
	uint32_t	min;
};

/*
 * xa_lock is the array's lock, which Linux callers may also take
 * themselves with xa_lock() to make several operations atomic -- e.g.
 * xa_load and taking a reference before anyone can xa_erase.  Every
 * operation takes it unless the current thread already holds it
 * (xa_owner), which also gives Linux's __xa_* variants (for callers
 * holding the lock) their meaning.  Under a held lock, allocations do
 * not sleep.
 */
struct xarray {
	kmutex_t		xa_lock;
	struct lwp		*xa_owner;
	struct rb_tree		xa_tree;
	gfp_t			xa_gfp;
};

static inline void
xa_lock(struct xarray *xa)
{
	mutex_spin_enter(&xa->xa_lock);
	xa->xa_owner = curlwp;
}

static inline void
xa_unlock(struct xarray *xa)
{
	KASSERT(xa->xa_owner == curlwp);
	xa->xa_owner = NULL;
	mutex_spin_exit(&xa->xa_lock);
}

#define	xa_lock_irq(xa)			xa_lock(xa)
#define	xa_unlock_irq(xa)		xa_unlock(xa)
#define	xa_lock_bh(xa)			xa_lock(xa)
#define	xa_unlock_bh(xa)		xa_unlock(xa)
#define	xa_lock_irqsave(xa, flags)	((flags) = 0, xa_lock(xa))
#define	xa_unlock_irqrestore(xa, flags)	((void)(flags), xa_unlock(xa))

#define	xa_for_each_start(XA, INDEX, ENTRY, START)			      \
	for ((INDEX) = (START),						      \
		 (ENTRY) = xa_find((XA), &(INDEX), ULONG_MAX, -1);	      \
	     (ENTRY) != NULL;						      \
	     (ENTRY) = xa_find_after((XA), &(INDEX), ULONG_MAX, -1))
#define	xa_for_each(XA, INDEX, ENTRY)					      \
	xa_for_each_start(XA, INDEX, ENTRY, 0)

#define	XA_ERROR(error)	((void *)(((uintptr_t)error << 2) | 2))

static inline int
xa_err(void *cookie)
{

	if (((uintptr_t)cookie & 3) != 2)
		return 0;

	return (uintptr_t)cookie >> 2;
}

/* True if entry is an error returned in place of an entry.  */
static inline bool
xa_is_err(const void *entry)
{
	return ((uintptr_t)entry & 3) == 2;
}

/*
 * Flags, kept with the gfp flags in xa_gfp.  An allocating array keeps
 * an index reserved when NULL is stored there (xa_alloc and xa_store of
 * NULL reserve; xa_erase frees); ALLOC1 never allocates index 0.
 */
#define	XA_FLAGS_ALLOC	((gfp_t)__BIT(28))
#define	XA_FLAGS_ZERO_BUSY	((gfp_t)__BIT(29))
#define	XA_FLAGS_ALLOC1	(XA_FLAGS_ALLOC | XA_FLAGS_ZERO_BUSY)
#define	XA_FLAGS_LOCK_IRQ 0	/* the lock is a spin lock anyway */
#define	XA_FLAGS_LOCK_BH 0

/*
 * Marks.  Only XA_PRESENT (any entry) is supported as a search filter,
 * and XA_FREE_MARK (no entry) for xas_find_marked; arrays carry no
 * other marks.
 */
typedef unsigned xa_mark_t;
#define	XA_PRESENT	((xa_mark_t)-1)
#define	XA_FREE_MARK	((xa_mark_t)0)
#define	XA_MARK_0	((xa_mark_t)0)
#define	XA_MARK_1	((xa_mark_t)1)
#define	XA_MARK_2	((xa_mark_t)2)

/* Range of ids for xa_alloc, inclusive.  */
#define	XA_LIMIT(lo, hi)	((struct xa_limit) { .min = (lo), .max = (hi) })

#define	xa_init(xa)		xa_init_flags((xa), 0)

#define	xa_alloc	linux_xa_alloc
#define	xa_empty	linux_xa_empty
#define	xa_fini_static	linux_xa_fini_static
#define	xa_init_static	linux_xa_init_static
#define	xa_destroy	linux_xa_destroy
#define	xa_erase	linux_xa_erase
#define	xa_find		linux_xa_find
#define	xa_find_after	linux_xa_find_after
#define	xa_init_flags	linux_xa_init_flags
#define	xa_limit_32b	linux_xa_limit_32b
#define	xa_load		linux_xa_load
#define	xa_store	linux_xa_store
#define	xa_alloc_cyclic	linux_xa_alloc_cyclic
#define	xa_cmpxchg	linux_xa_cmpxchg
#define	xa_insert	linux_xa_insert
#define	xa_extract	linux_xa_extract
#define	xas_find_marked	linux_xas_find_marked

void	xa_init_flags(struct xarray *, gfp_t);
void	xa_destroy(struct xarray *);

void *	xa_load(struct xarray *, unsigned long);
void *	xa_store(struct xarray *, unsigned long, void *, gfp_t);
void *	xa_erase(struct xarray *, unsigned long);

int	xa_alloc(struct xarray *, uint32_t *, void *, struct xa_limit, gfp_t);
void *	xa_find(struct xarray *, unsigned long *, unsigned long, unsigned);
void *	xa_find_after(struct xarray *, unsigned long *, unsigned long,
	    unsigned);


bool	xa_empty(struct xarray *);

/*
 * An id from limit for entry, searching from *next and wrapping around
 * to limit.min; *next becomes the id after.  0, 1 if it wrapped, or a
 * negative errno.
 */
int	xa_alloc_cyclic(struct xarray *, uint32_t *, void *, struct xa_limit,
	    uint32_t *, gfp_t);
/* Replace index's entry with entry if it is old; the entry it had.  */
void *	xa_cmpxchg(struct xarray *, unsigned long, void *, void *, gfp_t);
/* Store entry at index unless there is one already (-EBUSY).  */
int	xa_insert(struct xarray *, unsigned long, void *, gfp_t);
/* Copy up to n entries with indices in [start, max] to dst; how many.  */
unsigned	xa_extract(struct xarray *, void **, unsigned long,
	    unsigned long, unsigned, xa_mark_t);

#define	xa_alloc_cyclic_irq	xa_alloc_cyclic
#define	xa_erase_irq		xa_erase
#define	xa_insert_irq		xa_insert
#define	xa_store_irq		xa_store

/*
 * The cursor API, as far as callers use it: xas_find_marked with
 * XA_FREE_MARK finds the first index without an entry, from the
 * cursor's index (amdgpu uses it as the count of entries filled from
 * index 0).  Entries are never retried (no concurrent restructuring).
 */
struct xa_state {
	struct xarray	*xa;
	unsigned long	xa_index;
};

#define	XA_STATE(name, array, index)					      \
	struct xa_state name = { .xa = (array), .xa_index = (index) }

void *	xas_find_marked(struct xa_state *, unsigned long, xa_mark_t);

static inline bool
xas_retry(struct xa_state *xas, const void *entry)
{
	(void)xas; (void)entry;
	return false;
}

extern const struct xa_limit xa_limit_32b;

/* For callers holding xa_lock: the same functions work.  */
#define	__xa_store	xa_store
#define	__xa_erase	xa_erase
#define	__xa_alloc	xa_alloc

/* The node allocator, set up by the compat layer's module.  */
void	linux_xa_init(void);
void	linux_xa_fini(void);

/* Statically defined arrays; see <linux/static_init_netbsd.h>.  */
void	xa_init_static(struct xarray *);
void	xa_fini_static(struct xarray *);
#define	DEFINE_XARRAY_FLAGS(name, flags)				      \
	struct xarray name = { .xa_gfp = (flags) }			      \
	__LINUX_STATIC_INIT(name, xa_init_static, xa_fini_static)
#define	DEFINE_XARRAY(name)		DEFINE_XARRAY_FLAGS(name, 0)
#define	DEFINE_XARRAY_ALLOC(name)	DEFINE_XARRAY_FLAGS(name, XA_FLAGS_ALLOC)
#define	DEFINE_XARRAY_ALLOC1(name)	DEFINE_XARRAY_FLAGS(name, XA_FLAGS_ALLOC1)

/*
 * An integer stored in place of a pointer: the low bit marks it, which
 * no pointer to an object has.
 */
static inline void *
xa_mk_value(unsigned long v)
{
	return (void *)((v << 1) | 1);
}

static inline unsigned long
xa_to_value(const void *entry)
{
	return (unsigned long)entry >> 1;
}

static inline bool
xa_is_value(const void *entry)
{
	return ((unsigned long)entry & 1) != 0;
}

#endif	/* _LINUX_XARRAY_H_ */
