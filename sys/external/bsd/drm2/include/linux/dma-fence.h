/*	$NetBSD: dma-fence.h,v 1.17 2022/09/01 01:54:38 riastradh Exp $	*/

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

#ifndef	_LINUX_DMA_FENCE_H_
#define	_LINUX_DMA_FENCE_H_

#include <sys/types.h>
#include <sys/condvar.h>
#include <sys/kernel.h>

#include <linux/wait.h>
#include <linux/bitops.h>
#include <linux/err.h>
#include <linux/kref.h>
#include <linux/ktime.h>
#include <linux/list.h>
#include <linux/lockdep.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/spinlock.h>

/*
 * Linux dma fences (Linux 7.x API).
 *
 * Field names and types match Linux, because drivers use flags, seqno,
 * context, error, ops, refcount, rcu, cb_list and timestamp directly.
 * Unlike Linux, cb_list, timestamp and rcu are separate fields rather
 * than a union (Linux code only uses one at a time anyway), and there
 * are NetBSD-only fields at the end.
 *
 * Lock order: the fence lock (dma_fence_spinlock) is taken before any
 * lock a callback takes, since callbacks run with it held.
 *
 * After signalling, a fence whose ops have neither wait nor release
 * detaches from them (ops becomes NULL), so the module providing them
 * may go away; only RCU-protected access is allowed to the driver's
 * data after signalling (see dma_fence_driver_name).
 */

struct dma_fence;
struct dma_fence_cb;
struct seq_file;

struct dma_fence {
	union {
		spinlock_t		*extern_lock;
		spinlock_t		inline_lock;
	};
	const struct dma_fence_ops __rcu *ops;
	struct list_head		cb_list;	/* until signalled */
	ktime_t				timestamp;	/* from signalling */
	struct rcu_head			rcu;		/* from release */
	uint64_t			context;
	uint64_t			seqno;
	unsigned long			flags;
	struct kref			refcount;
	int				error;

	/* NetBSD-only */
	kcondvar_t			f_cv;		/* waiters, under the lock */
	uint64_t			f_magic;	/* DIAGNOSTIC */
};

enum dma_fence_flag_bits {
	DMA_FENCE_FLAG_INITIALIZED_BIT,
	DMA_FENCE_FLAG_INLINE_LOCK_BIT,
	DMA_FENCE_FLAG_SEQNO64_BIT,
	DMA_FENCE_FLAG_SIGNALED_BIT,
	DMA_FENCE_FLAG_TIMESTAMP_BIT,
	DMA_FENCE_FLAG_ENABLE_SIGNAL_BIT,
	DMA_FENCE_FLAG_USER_BITS,	/* first bit free for drivers */
};

typedef void (*dma_fence_func_t)(struct dma_fence *, struct dma_fence_cb *);

struct dma_fence_cb {
	struct list_head		node;	/* empty when not queued */
	dma_fence_func_t		func;
};

struct dma_fence_ops {
	const char	*(*get_driver_name)(struct dma_fence *);
	const char	*(*get_timeline_name)(struct dma_fence *);
	bool		(*enable_signaling)(struct dma_fence *);
	bool		(*signaled)(struct dma_fence *);
	signed long	(*wait)(struct dma_fence *, bool, signed long);
	void		(*release)(struct dma_fence *);
	void		(*set_deadline)(struct dma_fence *, ktime_t);
};

#define	__dma_fence_is_later		linux___dma_fence_is_later
#define	__dma_fence_signal		linux___dma_fence_signal
#define	__dma_fence_signal_wake		linux___dma_fence_signal_wake
#define	dma_fence_add_callback		linux_dma_fence_add_callback
#define	dma_fence_allocate_private_stub	linux_dma_fence_allocate_private_stub
#define	dma_fence_check_and_signal	linux_dma_fence_check_and_signal
#define	dma_fence_check_and_signal_locked linux_dma_fence_check_and_signal_locked
#define	dma_fence_context_alloc		linux_dma_fence_context_alloc
#define	dma_fence_default_wait		linux_dma_fence_default_wait
#define	dma_fence_describe		linux_dma_fence_describe
#define	dma_fence_destroy		linux_dma_fence_destroy
#define	dma_fence_driver_name		linux_dma_fence_driver_name
#define	dma_fence_enable_signaling	linux_dma_fence_enable_signaling
#define	dma_fence_free			linux_dma_fence_free
#define	dma_fence_get			linux_dma_fence_get
#define	dma_fence_get_rcu		linux_dma_fence_get_rcu
#define	dma_fence_get_rcu_safe		linux_dma_fence_get_rcu_safe
#define	dma_fence_get_status		linux_dma_fence_get_status
#define	dma_fence_get_status_locked	linux_dma_fence_get_status_locked
#define	dma_fence_get_stub		linux_dma_fence_get_stub
#define	dma_fence_init			linux_dma_fence_init
#define	dma_fence_init64		linux_dma_fence_init64
#define	dma_fence_is_later		linux_dma_fence_is_later
#define	dma_fence_is_signaled		linux_dma_fence_is_signaled
#define	dma_fence_is_signaled_locked	linux_dma_fence_is_signaled_locked
#define	dma_fence_put			linux_dma_fence_put
#define	dma_fence_release		linux_dma_fence_release
#define	dma_fence_remove_callback	linux_dma_fence_remove_callback
#define	dma_fence_reset			linux_dma_fence_reset
#define	dma_fence_set_deadline		linux_dma_fence_set_deadline
#define	dma_fence_set_error		linux_dma_fence_set_error
#define	dma_fence_signal		linux_dma_fence_signal
#define	dma_fence_signal_locked		linux_dma_fence_signal_locked
#define	dma_fence_signal_timestamp	linux_dma_fence_signal_timestamp
#define	dma_fence_signal_timestamp_locked linux_dma_fence_signal_timestamp_locked
#define	dma_fence_timeline_name		linux_dma_fence_timeline_name
#define	dma_fence_wait			linux_dma_fence_wait
#define	dma_fence_wait_any_timeout	linux_dma_fence_wait_any_timeout
#define	dma_fence_wait_timeout		linux_dma_fence_wait_timeout

extern int	linux_dma_fence_trace;

void	linux_dma_fences_init(void);
void	linux_dma_fences_fini(void);

/* lock may be NULL: the fence then uses its own (inline) lock.  */
void	dma_fence_init(struct dma_fence *, const struct dma_fence_ops *,
	    spinlock_t *, uint64_t, uint64_t);
void	dma_fence_init64(struct dma_fence *, const struct dma_fence_ops *,
	    spinlock_t *, uint64_t, uint64_t);
void	dma_fence_reset(struct dma_fence *, const struct dma_fence_ops *,
	    spinlock_t *, uint64_t, uint64_t); /* NetBSD extension */
void	dma_fence_destroy(struct dma_fence *); /* NetBSD extension */
void	dma_fence_release(struct kref *);
void	dma_fence_free(struct dma_fence *);
void	dma_fence_describe(struct dma_fence *, struct seq_file *);
uint64_t
	dma_fence_context_alloc(unsigned);

struct dma_fence *
	dma_fence_get(struct dma_fence *);
struct dma_fence *
	dma_fence_get_rcu(struct dma_fence *);
struct dma_fence *
	dma_fence_get_rcu_safe(struct dma_fence *volatile const *);
void	dma_fence_put(struct dma_fence *);

struct dma_fence *
	dma_fence_get_stub(void);
struct dma_fence *
	dma_fence_allocate_private_stub(ktime_t);

void	dma_fence_signal(struct dma_fence *);
void	dma_fence_signal_locked(struct dma_fence *);
void	dma_fence_signal_timestamp(struct dma_fence *, ktime_t);
void	dma_fence_signal_timestamp_locked(struct dma_fence *, ktime_t);
bool	dma_fence_check_and_signal(struct dma_fence *);
bool	dma_fence_check_and_signal_locked(struct dma_fence *);

int	dma_fence_add_callback(struct dma_fence *, struct dma_fence_cb *,
	    dma_fence_func_t);
bool	dma_fence_remove_callback(struct dma_fence *, struct dma_fence_cb *);
void	dma_fence_enable_signaling(struct dma_fence *);
#define	dma_fence_enable_sw_signaling	dma_fence_enable_signaling

bool	dma_fence_is_signaled(struct dma_fence *);
bool	dma_fence_is_signaled_locked(struct dma_fence *);
void	dma_fence_set_error(struct dma_fence *, int);
int	dma_fence_get_status(struct dma_fence *);
int	dma_fence_get_status_locked(struct dma_fence *);
void	dma_fence_set_deadline(struct dma_fence *, ktime_t);

const char *dma_fence_driver_name(struct dma_fence *);
const char *dma_fence_timeline_name(struct dma_fence *);

bool	__dma_fence_is_later(struct dma_fence *, uint64_t, uint64_t);
bool	dma_fence_is_later(struct dma_fence *, struct dma_fence *);

signed long dma_fence_default_wait(struct dma_fence *, bool, signed long);
signed long dma_fence_wait(struct dma_fence *, bool);
signed long dma_fence_wait_timeout(struct dma_fence *, bool, signed long);
signed long dma_fence_wait_any_timeout(struct dma_fence **, uint32_t, bool,
	    signed long, uint32_t *);

/* i915 hacks */
bool	__dma_fence_signal(struct dma_fence *);
void	__dma_fence_signal_wake(struct dma_fence *, ktime_t);

static inline bool
dma_fence_was_initialized(struct dma_fence *fence)
{
	return fence != NULL &&
	    test_bit(DMA_FENCE_FLAG_INITIALIZED_BIT, &fence->flags);
}

/* The lock protecting the fence: its own or the external one.  */
static inline spinlock_t *
dma_fence_spinlock(struct dma_fence *fence)
{
	return test_bit(DMA_FENCE_FLAG_INLINE_LOCK_BIT, &fence->flags) ?
	    &fence->inline_lock : fence->extern_lock;
}

#define	dma_fence_lock_irqsave(fence, flags)				      \
	spin_lock_irqsave(dma_fence_spinlock(fence), flags)
#define	dma_fence_unlock_irqrestore(fence, flags)			      \
	spin_unlock_irqrestore(dma_fence_spinlock(fence), flags)
#define	dma_fence_assert_held(fence)					      \
	assert_spin_locked(dma_fence_spinlock(fence))

/* Signalling-path annotations, only for Linux's lockdep.  */
static inline bool
dma_fence_begin_signalling(void)
{
	return true;
}
static inline void
dma_fence_end_signalling(bool cookie)
{
	(void)cookie;
}
static inline void
__dma_fence_might_wait(void)
{
}

/* Signalled bit only, without asking the driver.  */
static inline bool
dma_fence_test_signaled_flag(struct dma_fence *fence)
{
	return test_bit(DMA_FENCE_FLAG_SIGNALED_BIT, &fence->flags);
}

static inline bool
dma_fence_is_later_or_same(struct dma_fence *f1, struct dma_fence *f2)
{
	return f1 == f2 || dma_fence_is_later(f1, f2);
}

/* The later of two fences of the same context.  */
static inline struct dma_fence *
dma_fence_later(struct dma_fence *f1, struct dma_fence *f2)
{
	return dma_fence_is_later(f1, f2) ? f1 : f2;
}

/*
 * Signal time; valid once signalled.  If the timestamp has not been
 * stored yet (a signaller between setting the bit and the time),
 * fall back to now, as Linux does.
 */
static inline ktime_t
dma_fence_timestamp(struct dma_fence *fence)
{
	if (!test_bit(DMA_FENCE_FLAG_TIMESTAMP_BIT, &fence->flags))
		return ktime_get();
	return fence->timestamp;
}

static inline void __printflike(2, 3)
DMA_FENCE_TRACE(struct dma_fence *f, const char *fmt, ...)
{
	va_list va;

	if (__predict_false(linux_dma_fence_trace)) {
		va_start(va, fmt);
		printf("fence %llu@%llu: ", (unsigned long long)f->context,
		    (unsigned long long)f->seqno);
		vprintf(fmt, va);
		va_end(va);
	}
}

#endif	/* _LINUX_DMA_FENCE_H_ */
