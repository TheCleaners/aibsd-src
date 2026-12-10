/*	$NetBSD: dma-resv.h,v 1.10 2021/12/19 12:21:30 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
 * Copyright (c) 2026 The aiBSD contributors.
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

#ifndef	_LINUX_DMA_RESV_H_
#define	_LINUX_DMA_RESV_H_

/*
 * Reservation objects: a ww_mutex plus a set of fences, each tagged
 * with how it uses the buffer.  See linux_dma_resv.c.
 */

#include <sys/types.h>
#include <sys/mutex.h>
#include <sys/select.h>

#include <linux/dma-fence.h>
#include <linux/rcupdate.h>
#include <linux/ww_mutex.h>

/*
 * Usage, from strongest to weakest.  A query for usage U covers every
 * fence whose usage is <= U, so e.g. DMA_RESV_USAGE_READ also waits
 * for KERNEL and WRITE fences.
 */
enum dma_resv_usage {
	DMA_RESV_USAGE_KERNEL,		/* memory management, e.g. moves */
	DMA_RESV_USAGE_WRITE,		/* implicit-sync writers */
	DMA_RESV_USAGE_READ,		/* implicit-sync readers */
	DMA_RESV_USAGE_BOOKKEEP,	/* tracked, never implicitly synced */
};

/*
 * Usage to wait for before accessing a buffer: a writer must wait for
 * all readers and writers (READ), a reader only for writers (WRITE).
 */
static inline enum dma_resv_usage
dma_resv_usage_rw(bool write)
{
	return write ? DMA_RESV_USAGE_READ : DMA_RESV_USAGE_WRITE;
}

/*
 * The fence list.  Each entry packs a fence pointer with its usage in
 * the low bits, so readers see a consistent pair.  Writers append by
 * filling table[num_fences] and then publishing num_fences+1; replace
 * entries in place; or publish a new list (old one freed after RCU).
 */
struct dma_resv_list {
	struct rcu_head		rol_rcu;
	uint32_t		num_fences;
	uint32_t		max_fences;
	uintptr_t		table[];
};

struct dma_resv {
	struct ww_mutex			lock;
	struct dma_resv_list __rcu	*fences;
	/*
	 * Counts the lists there have been: a lockless walk that comes
	 * back after a pause cannot tell a new list from the one it
	 * remembers by its address, which the allocator may hand out
	 * again.
	 */
	unsigned			gen;
};

/*
 * Iterator.  The unlocked variant holds a reference to the current
 * fence, skips signalled fences, and restarts from the beginning if
 * the list is replaced meanwhile (dma_resv_iter_is_restarted tells the
 * caller to discard what it gathered).  The locked variant requires
 * the lock, takes no references, and returns every matching fence.
 */
struct dma_resv_iter {
	struct dma_resv		*obj;
	enum dma_resv_usage	usage;
	struct dma_fence	*fence;
	enum dma_resv_usage	fence_usage;
	unsigned		index;
	struct dma_resv_list	*fences;
	unsigned		num_fences;
	unsigned		gen;		/* of fences; unlocked walk */
	bool			is_restarted;
};

/* NetBSD addition: state for poll(2) on dma-bufs.  */
struct dma_resv_poll {
	kmutex_t		rp_lock;
	struct selinfo		rp_selq;
	struct dma_fence_cb	rp_fcb;
	bool			rp_claimed;
};

#define	dma_resv_add_fence		linux_dma_resv_add_fence
#define	dma_resv_assert_held		linux_dma_resv_assert_held
#define	dma_resv_copy_fences		linux_dma_resv_copy_fences
#define	dma_resv_describe		linux_dma_resv_describe
#define	dma_resv_do_poll		linux_dma_resv_do_poll
#define	dma_resv_fini			linux_dma_resv_fini
#define	dma_resv_get_fences		linux_dma_resv_get_fences
#define	dma_resv_get_singleton		linux_dma_resv_get_singleton
#define	dma_resv_held			linux_dma_resv_held
#define	dma_resv_init			linux_dma_resv_init
#define	dma_resv_is_locked		linux_dma_resv_is_locked
#define	dma_resv_iter_first		linux_dma_resv_iter_first
#define	dma_resv_iter_first_unlocked	linux_dma_resv_iter_first_unlocked
#define	dma_resv_iter_next		linux_dma_resv_iter_next
#define	dma_resv_iter_next_unlocked	linux_dma_resv_iter_next_unlocked
#define	dma_resv_kqfilter		linux_dma_resv_kqfilter
#define	dma_resv_lock			linux_dma_resv_lock
#define	dma_resv_lock_interruptible	linux_dma_resv_lock_interruptible
#define	dma_resv_lock_slow		linux_dma_resv_lock_slow
#define	dma_resv_lock_slow_interruptible linux_dma_resv_lock_slow_interruptible
#define	dma_resv_locking_ctx		linux_dma_resv_locking_ctx
#define	dma_resv_poll_fini		linux_dma_resv_poll_fini
#define	dma_resv_poll_init		linux_dma_resv_poll_init
#define	dma_resv_replace_fences		linux_dma_resv_replace_fences
#define	dma_resv_reserve_fences		linux_dma_resv_reserve_fences
#define	dma_resv_test_signaled		linux_dma_resv_test_signaled
#define	dma_resv_trylock		linux_dma_resv_trylock
#define	dma_resv_unlock			linux_dma_resv_unlock
#define	dma_resv_wait_timeout		linux_dma_resv_wait_timeout
#define	reservation_ww_class		linux_reservation_ww_class

extern struct ww_class	reservation_ww_class;

struct seq_file;
struct knote;

void	dma_resv_init(struct dma_resv *);
void	dma_resv_fini(struct dma_resv *);

int	dma_resv_lock(struct dma_resv *, struct ww_acquire_ctx *);
void	dma_resv_lock_slow(struct dma_resv *, struct ww_acquire_ctx *);
int	dma_resv_lock_interruptible(struct dma_resv *,
	    struct ww_acquire_ctx *);
int	dma_resv_lock_slow_interruptible(struct dma_resv *,
	    struct ww_acquire_ctx *);
bool	dma_resv_trylock(struct dma_resv *) __must_check;
struct ww_acquire_ctx *
	dma_resv_locking_ctx(struct dma_resv *);
void	dma_resv_unlock(struct dma_resv *);
bool	dma_resv_is_locked(struct dma_resv *);
bool	dma_resv_held(struct dma_resv *);
void	dma_resv_assert_held(struct dma_resv *);

int	dma_resv_reserve_fences(struct dma_resv *, unsigned);
void	dma_resv_add_fence(struct dma_resv *, struct dma_fence *,
	    enum dma_resv_usage);
void	dma_resv_replace_fences(struct dma_resv *, uint64_t,
	    struct dma_fence *, enum dma_resv_usage);
int	dma_resv_copy_fences(struct dma_resv *, struct dma_resv *);

int	dma_resv_get_fences(struct dma_resv *, enum dma_resv_usage,
	    unsigned *, struct dma_fence ***);
int	dma_resv_get_singleton(struct dma_resv *, enum dma_resv_usage,
	    struct dma_fence **);
bool	dma_resv_test_signaled(struct dma_resv *, enum dma_resv_usage);
long	dma_resv_wait_timeout(struct dma_resv *, enum dma_resv_usage, bool,
	    unsigned long);
void	dma_resv_describe(struct dma_resv *, struct seq_file *);

struct dma_fence *
	dma_resv_iter_first(struct dma_resv_iter *);
struct dma_fence *
	dma_resv_iter_next(struct dma_resv_iter *);
struct dma_fence *
	dma_resv_iter_first_unlocked(struct dma_resv_iter *);
struct dma_fence *
	dma_resv_iter_next_unlocked(struct dma_resv_iter *);

static inline void
dma_resv_iter_begin(struct dma_resv_iter *cursor, struct dma_resv *obj,
    enum dma_resv_usage usage)
{
	cursor->obj = obj;
	cursor->usage = usage;
	cursor->fence = NULL;
	cursor->fence_usage = DMA_RESV_USAGE_KERNEL;
	cursor->index = 0;
	cursor->fences = NULL;
	cursor->num_fences = 0;
	cursor->gen = 0;
	cursor->is_restarted = false;
}

static inline void
dma_resv_iter_end(struct dma_resv_iter *cursor)
{
	dma_fence_put(cursor->fence);
	cursor->fence = NULL;
}

static inline enum dma_resv_usage
dma_resv_iter_usage(const struct dma_resv_iter *cursor)
{
	return cursor->fence_usage;
}

static inline bool
dma_resv_iter_is_restarted(const struct dma_resv_iter *cursor)
{
	return cursor->is_restarted;
}

#define	dma_resv_for_each_fence_unlocked(cursor, fence)			      \
	for ((fence) = dma_resv_iter_first_unlocked(cursor);		      \
	     (fence) != NULL;						      \
	     (fence) = dma_resv_iter_next_unlocked(cursor))

#define	dma_resv_for_each_fence(cursor, obj_, usage_, fence)		      \
	for (dma_resv_iter_begin((cursor), (obj_), (usage_)),		      \
		 (fence) = dma_resv_iter_first(cursor);			      \
	     (fence) != NULL;						      \
	     (fence) = dma_resv_iter_next(cursor))

/* Lock-order checking at boot; nothing to do here.  */
static inline void
dma_resv_lockdep(void)
{
}

/* NetBSD additions for dma-buf poll(2)/kqueue(2).  */
void	dma_resv_poll_init(struct dma_resv_poll *);
void	dma_resv_poll_fini(struct dma_resv_poll *);
int	dma_resv_do_poll(struct dma_resv *, int, struct dma_resv_poll *);
int	dma_resv_kqfilter(struct dma_resv *, struct knote *,
	    struct dma_resv_poll *);

#endif	/* _LINUX_DMA_RESV_H_ */
