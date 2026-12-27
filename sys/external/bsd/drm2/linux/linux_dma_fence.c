/*	$NetBSD: linux_dma_fence.c,v 1.43 2026/12/05 05:28:32 riastradh Exp $	*/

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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_dma_fence.c,v 1.43 2026/12/05 05:28:32 riastradh Exp $");

#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/lock.h>
#include <sys/sdt.h>

#include <linux/atomic.h>
#include <linux/dma-fence.h>
#include <linux/errno.h>
#include <linux/kref.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/spinlock.h>

#define	FENCE_MAGIC_GOOD	0x607ba424048c37e5ULL
#define	FENCE_MAGIC_BAD		0x7641ca721344505fULL

#define	FENCE_LOCK(f)		dma_fence_spinlock(f)
#define	FENCE_SIGNALED(f)						      \
	((atomic_load_relaxed(&(f)->flags) &				      \
	    (1ul << DMA_FENCE_FLAG_SIGNALED_BIT)) != 0)

/* The fence's ops, or NULL once it has detached after signalling.  */
static inline const struct dma_fence_ops *
fence_ops(struct dma_fence *fence)
{

	return atomic_load_consume(&fence->ops);
}

static bool	dma_fence_signal_ts_locked(struct dma_fence *, ktime_t);

SDT_PROBE_DEFINE1(sdt, drm, fence, init,
    "struct dma_fence *"/*fence*/);
SDT_PROBE_DEFINE1(sdt, drm, fence, reset,
    "struct dma_fence *"/*fence*/);
SDT_PROBE_DEFINE1(sdt, drm, fence, release,
    "struct dma_fence *"/*fence*/);
SDT_PROBE_DEFINE1(sdt, drm, fence, free,
    "struct dma_fence *"/*fence*/);
SDT_PROBE_DEFINE1(sdt, drm, fence, destroy,
    "struct dma_fence *"/*fence*/);

SDT_PROBE_DEFINE1(sdt, drm, fence, enable_signaling,
    "struct dma_fence *"/*fence*/);
SDT_PROBE_DEFINE2(sdt, drm, fence, add_callback,
    "struct dma_fence *"/*fence*/,
    "struct dma_fence_callback *"/*callback*/);
SDT_PROBE_DEFINE2(sdt, drm, fence, remove_callback,
    "struct dma_fence *"/*fence*/,
    "struct dma_fence_callback *"/*callback*/);
SDT_PROBE_DEFINE2(sdt, drm, fence, callback,
    "struct dma_fence *"/*fence*/,
    "struct dma_fence_callback *"/*callback*/);
SDT_PROBE_DEFINE1(sdt, drm, fence, test,
    "struct dma_fence *"/*fence*/);
SDT_PROBE_DEFINE2(sdt, drm, fence, set_error,
    "struct dma_fence *"/*fence*/,
    "int"/*error*/);
SDT_PROBE_DEFINE1(sdt, drm, fence, signal,
    "struct dma_fence *"/*fence*/);

SDT_PROBE_DEFINE3(sdt, drm, fence, wait_start,
    "struct dma_fence *"/*fence*/,
    "bool"/*intr*/,
    "long"/*timeout*/);
SDT_PROBE_DEFINE2(sdt, drm, fence, wait_done,
    "struct dma_fence *"/*fence*/,
    "long"/*ret*/);

/*
 * linux_dma_fence_trace
 *
 *	True if we print DMA_FENCE_TRACE messages, false if not.  These
 *	are extremely noisy, too much even for AB_VERBOSE and AB_DEBUG
 *	in boothowto.
 */
int	linux_dma_fence_trace = 0;

static struct {
	spinlock_t		lock;
	struct dma_fence	fence;
} dma_fence_stub __cacheline_aligned;

static const char *dma_fence_stub_name(struct dma_fence *f)
{

	KASSERT(f == &dma_fence_stub.fence);
	return "stub";
}

static const char *
dma_fence_stub_name_any(struct dma_fence *f)
{

	return "stub";
}

static void
dma_fence_stub_release(struct dma_fence *f)
{

	KASSERT(f == &dma_fence_stub.fence);
	dma_fence_destroy(f);
}

static const struct dma_fence_ops dma_fence_stub_ops = {
	.get_driver_name = dma_fence_stub_name,
	.get_timeline_name = dma_fence_stub_name,
	.release = dma_fence_stub_release,
};

/*
 * linux_dma_fences_init(), linux_dma_fences_fini()
 *
 *	Set up and tear down module state.
 */
void
linux_dma_fences_init(void)
{

	spin_lock_init(&dma_fence_stub.lock);
	dma_fence_init(&dma_fence_stub.fence, &dma_fence_stub_ops,
	    &dma_fence_stub.lock, /*context*/0, /*seqno*/0);
	dma_fence_signal(&dma_fence_stub.fence);
}

void
linux_dma_fences_fini(void)
{

	dma_fence_put(&dma_fence_stub.fence);
	spin_lock_destroy(&dma_fence_stub.lock);
}

/*
 * dma_fence_referenced_p(fence)
 *
 *	True if fence has a positive reference count.  True after
 *	dma_fence_init; after the last dma_fence_put, this becomes
 *	false.  The fence must have been initialized and must not have
 *	been destroyed.
 */
static inline bool __diagused
dma_fence_referenced_p(struct dma_fence *fence)
{

	KASSERTMSG(fence->f_magic != FENCE_MAGIC_BAD, "fence %p", fence);
	KASSERTMSG(fence->f_magic == FENCE_MAGIC_GOOD, "fence %p", fence);

	return kref_referenced_p(&fence->refcount);
}

/*
 * dma_fence_init_common(fence, ops, lock, context, seqno, flags)
 *
 *	Initialize fence.  If lock is NULL, the fence uses its own lock.
 *	The resources are released when the last reference goes away
 *	(dma_fence_release), before the driver's release callback.
 */
static void
dma_fence_init_common(struct dma_fence *fence,
    const struct dma_fence_ops *ops, spinlock_t *lock, uint64_t context,
    uint64_t seqno, unsigned long flags)
{

	KASSERT(ops != NULL);
	KASSERT(ops->get_driver_name != NULL);
	KASSERT(ops->get_timeline_name != NULL);

	kref_init(&fence->refcount);
	flags |= 1ul << DMA_FENCE_FLAG_INITIALIZED_BIT;
	if (lock == NULL) {
		spin_lock_init(&fence->inline_lock);
		flags |= 1ul << DMA_FENCE_FLAG_INLINE_LOCK_BIT;
	} else {
		fence->extern_lock = lock;
	}
	fence->flags = flags;
	fence->context = context;
	fence->seqno = seqno;
	fence->ops = ops;
	fence->error = 0;
	INIT_LIST_HEAD(&fence->cb_list);
	cv_init(&fence->f_cv, "dmafence");

#ifdef DIAGNOSTIC
	fence->f_magic = FENCE_MAGIC_GOOD;
#endif

	SDT_PROBE1(sdt, drm, fence, init,  fence);
}

/*
 * dma_fence_init(fence, ops, lock, context, seqno)
 *
 *	Initialize fence with a 32-bit sequence number, which wraps
 *	around (see dma_fence_is_later).
 */
void
dma_fence_init(struct dma_fence *fence, const struct dma_fence_ops *ops,
    spinlock_t *lock, uint64_t context, uint64_t seqno)
{

	dma_fence_init_common(fence, ops, lock, context, seqno, 0);
}

/*
 * dma_fence_init64(fence, ops, lock, context, seqno)
 *
 *	Initialize fence with a 64-bit sequence number, which does not
 *	wrap around.
 */
void
dma_fence_init64(struct dma_fence *fence, const struct dma_fence_ops *ops,
    spinlock_t *lock, uint64_t context, uint64_t seqno)
{

	dma_fence_init_common(fence, ops, lock, context, seqno,
	    1ul << DMA_FENCE_FLAG_SEQNO64_BIT);
}

/*
 * dma_fence_reset(fence)
 *
 *	Ensure fence is in a quiescent state.  Allowed either for newly
 *	initialized or freed fences, but not fences with more than one
 *	reference.
 *
 *	XXX extension to Linux API
 */
void
dma_fence_reset(struct dma_fence *fence, const struct dma_fence_ops *ops,
    spinlock_t *lock, uint64_t context, uint64_t seqno)
{

	KASSERTMSG(fence->f_magic != FENCE_MAGIC_BAD, "fence %p", fence);
	KASSERTMSG(fence->f_magic == FENCE_MAGIC_GOOD, "fence %p", fence);
	KASSERT(kref_read(&fence->refcount) == 0 ||
	    kref_read(&fence->refcount) == 1);
	KASSERT(test_bit(DMA_FENCE_FLAG_SIGNALED_BIT, &fence->flags) ||
	    list_empty(&fence->cb_list));
	KASSERT(lock == NULL ||
	    (!test_bit(DMA_FENCE_FLAG_INLINE_LOCK_BIT, &fence->flags) &&
		fence->extern_lock == lock));

	if (kref_read(&fence->refcount) == 0) {
		/* Released: resources are gone; start over.  */
		dma_fence_init_common(fence, ops, lock, context, seqno,
		    fence->flags & (1ul << DMA_FENCE_FLAG_SEQNO64_BIT));
		return;
	}

	kref_init(&fence->refcount);
	fence->flags &= (1ul << DMA_FENCE_FLAG_INITIALIZED_BIT) |
	    (1ul << DMA_FENCE_FLAG_INLINE_LOCK_BIT) |
	    (1ul << DMA_FENCE_FLAG_SEQNO64_BIT);
	fence->ops = ops;
	fence->context = context;
	fence->seqno = seqno;
	fence->error = 0;

	SDT_PROBE1(sdt, drm, fence, reset,  fence);
}

/*
 * dma_fence_destroy(fence)
 *
 *	Mark a released fence's memory as dead, to catch use after
 *	free in DIAGNOSTIC kernels.  Optional: dma_fence_release already
 *	released the fence's resources.  Only call it when no RCU reader
 *	can still look at the fence (dma_fence_free does, after a grace
 *	period).
 *
 *	XXX extension to Linux API
 */
void
dma_fence_destroy(struct dma_fence *fence)
{

	KASSERT(!dma_fence_referenced_p(fence));

	SDT_PROBE1(sdt, drm, fence, destroy,  fence);

#ifdef DIAGNOSTIC
	fence->f_magic = FENCE_MAGIC_BAD;
#endif
}

static void
dma_fence_free_cb(struct rcu_head *rcu)
{
	struct dma_fence *fence = container_of(rcu, struct dma_fence, rcu);

	KASSERT(!dma_fence_referenced_p(fence));

	dma_fence_destroy(fence);
	kfree(fence);
}

/*
 * dma_fence_free(fence)
 *
 *	Schedule fence to be destroyed and then freed with kfree after
 *	any pending RCU read sections on all CPUs have completed.
 *	Caller must guarantee all references have been released.  This
 *	is meant to be used after a fence release callback.
 *
 *	NOTE: Callers assume kfree will be used.  We don't even use
 *	kmalloc to allocate these -- caller is expected to allocate
 *	memory with kmalloc to be initialized with dma_fence_init.
 */
void
dma_fence_free(struct dma_fence *fence)
{

	KASSERT(!dma_fence_referenced_p(fence));

	SDT_PROBE1(sdt, drm, fence, free,  fence);

	call_rcu(&fence->rcu, &dma_fence_free_cb);
}

/*
 * dma_fence_context_alloc(n)
 *
 *	Return the first of a contiguous sequence of unique
 *	identifiers, at least until the system wraps around.
 */
uint64_t
dma_fence_context_alloc(unsigned n)
{
	static struct {
		volatile unsigned lock;
		uint64_t context;
	} S;
	uint64_t c;

	while (__predict_false(atomic_swap_uint(&S.lock, 1)))
		SPINLOCK_BACKOFF_HOOK;
	membar_acquire();
	c = S.context;
	S.context += n;
	atomic_store_release(&S.lock, 0);

	return c;
}

/*
 * __dma_fence_is_later(fence, a, b)
 *
 *	True if sequence number a is later than sequence number b in
 *	fence's timeline.
 *
 *	- With 64-bit sequence numbers (dma_fence_init64), this is
 *	  simply a > b as unsigned 64-bit integers.
 *
 *	- With 32-bit sequence numbers, this means the 32-bit unsigned
 *	  difference a - b is nonzero and less than INT_MAX.
 */
bool
__dma_fence_is_later(struct dma_fence *fence, uint64_t a, uint64_t b)
{

	if (test_bit(DMA_FENCE_FLAG_SEQNO64_BIT, &fence->flags))
		return a > b;
	else
		return (unsigned)a - (unsigned)b - 1 < INT_MAX;
}

/*
 * dma_fence_is_later(a, b)
 *
 *	True if the sequence number of fence a is later than the
 *	sequence number of fence b.  Since sequence numbers wrap
 *	around, we define this to mean that the sequence number of
 *	fence a is no more than INT_MAX past the sequence number of
 *	fence b.
 *
 *	The two fences must have the context.  Whether sequence numbers
 *	are 32-bit is determined by a.
 */
bool
dma_fence_is_later(struct dma_fence *a, struct dma_fence *b)
{

	KASSERTMSG(a->f_magic != FENCE_MAGIC_BAD, "fence %p", a);
	KASSERTMSG(a->f_magic == FENCE_MAGIC_GOOD, "fence %p", a);
	KASSERTMSG(b->f_magic != FENCE_MAGIC_BAD, "fence %p", b);
	KASSERTMSG(b->f_magic == FENCE_MAGIC_GOOD, "fence %p", b);
	KASSERTMSG(a->context == b->context, "incommensurate fences"
	    ": %llu @ %p =/= %llu @ %p",
	    (unsigned long long)a->context, a,
	    (unsigned long long)b->context, b);

	return __dma_fence_is_later(a, a->seqno, b->seqno);
}

/*
 * dma_fence_get_stub()
 *
 *	Return a dma fence that is always already signalled.
 */
struct dma_fence *
dma_fence_get_stub(void)
{

	return dma_fence_get(&dma_fence_stub.fence);
}

static void
dma_fence_private_stub_release(struct dma_fence *fence)
{

	dma_fence_free(fence);
}

static const struct dma_fence_ops dma_fence_private_stub_ops = {
	.get_driver_name = dma_fence_stub_name_any,
	.get_timeline_name = dma_fence_stub_name_any,
	.release = dma_fence_private_stub_release,
};

/*
 * dma_fence_allocate_private_stub(timestamp)
 *
 *	Return a new fence of its own, already signalled at timestamp,
 *	or NULL if out of memory.
 */
struct dma_fence *
dma_fence_allocate_private_stub(ktime_t timestamp)
{
	struct dma_fence *fence;

	fence = kzalloc(sizeof(*fence), GFP_KERNEL);
	if (fence == NULL)
		return NULL;
	dma_fence_init(fence, &dma_fence_private_stub_ops, NULL,
	    dma_fence_context_alloc(1), 0);
	set_bit(DMA_FENCE_FLAG_ENABLE_SIGNAL_BIT, &fence->flags);
	dma_fence_signal_timestamp(fence, timestamp);

	return fence;
}

/*
 * dma_fence_get(fence)
 *
 *	Acquire a reference to fence and return it, or return NULL if
 *	fence is NULL.  The fence, if nonnull, must not be being
 *	destroyed.
 */
struct dma_fence *
dma_fence_get(struct dma_fence *fence)
{

	if (fence == NULL)
		return NULL;

	KASSERTMSG(fence->f_magic != FENCE_MAGIC_BAD, "fence %p", fence);
	KASSERTMSG(fence->f_magic == FENCE_MAGIC_GOOD, "fence %p", fence);

	kref_get(&fence->refcount);
	return fence;
}

/*
 * dma_fence_get_rcu(fence)
 *
 *	Attempt to acquire a reference to a fence that may be about to
 *	be destroyed, during a read section.  Return the fence on
 *	success, or NULL on failure.  The fence must be nonnull.
 */
struct dma_fence *
dma_fence_get_rcu(struct dma_fence *fence)
{

	__insn_barrier();
	KASSERTMSG(fence->f_magic != FENCE_MAGIC_BAD, "fence %p", fence);
	KASSERTMSG(fence->f_magic == FENCE_MAGIC_GOOD, "fence %p", fence);
	if (!kref_get_unless_zero(&fence->refcount))
		return NULL;
	return fence;
}

/*
 * dma_fence_get_rcu_safe(fencep)
 *
 *	Attempt to acquire a reference to the fence *fencep, which may
 *	be about to be destroyed, during a read section.  If the value
 *	of *fencep changes after we read *fencep but before we
 *	increment its reference count, retry.  Return *fencep on
 *	success, or NULL on failure.
 */
struct dma_fence *
dma_fence_get_rcu_safe(struct dma_fence *volatile const *fencep)
{
	struct dma_fence *fence;

retry:
	/*
	 * Load the fence, ensuring we observe the fully initialized
	 * content.
	 */
	if ((fence = atomic_load_consume(fencep)) == NULL)
		return NULL;

	/* Try to acquire a reference.  If we can't, try again.  */
	if (!dma_fence_get_rcu(fence))
		goto retry;

	/*
	 * Confirm that it's still the same fence.  If not, release it
	 * and retry.
	 */
	if (fence != atomic_load_relaxed(fencep)) {
		dma_fence_put(fence);
		goto retry;
	}

	/* Success!  */
	KASSERT(dma_fence_referenced_p(fence));
	return fence;
}

/*
 * dma_fence_release(refcount)
 *
 *	Called when the last reference goes away.  Release the
 *	resources NetBSD needs (condvar, inline lock) -- Linux has no
 *	destroy step, and drivers free fences themselves -- then call
 *	the driver's release callback, or free the fence after an RCU
 *	grace period.
 */
void
dma_fence_release(struct kref *refcount)
{
	struct dma_fence *fence = container_of(refcount, struct dma_fence,
	    refcount);
	const struct dma_fence_ops *ops = fence_ops(fence);

	/*
	 * Once it is signalled the list has no meaning: on Linux the
	 * timestamp takes its place, and drivers that signal by hand
	 * (i915) take the callbacks away and leave the head as it was.
	 */
	KASSERTMSG(test_bit(DMA_FENCE_FLAG_SIGNALED_BIT, &fence->flags) ||
	    list_empty(&fence->cb_list),
	    "fence %p has pending callbacks", fence);
	KASSERT(!dma_fence_referenced_p(fence));

	SDT_PROBE1(sdt, drm, fence, release,  fence);

	cv_destroy(&fence->f_cv);
	if (test_bit(DMA_FENCE_FLAG_INLINE_LOCK_BIT, &fence->flags))
		spin_lock_destroy(&fence->inline_lock);

	if (ops != NULL && ops->release)
		(*ops->release)(fence);
	else
		dma_fence_free(fence);
}

/*
 * dma_fence_put(fence)
 *
 *	Release a reference to fence.  If this was the last one, call
 *	the fence's release callback.
 */
void
dma_fence_put(struct dma_fence *fence)
{

	if (fence == NULL)
		return;
	KASSERT(dma_fence_referenced_p(fence));
	kref_put(&fence->refcount, &dma_fence_release);
}

/*
 * dma_fence_ensure_signal_enabled(fence)
 *
 *	Internal subroutine.  If the fence was already signalled,
 *	return -ENOENT.  Otherwise, if the enable signalling callback
 *	has not been called yet, call it.  If fails, signal the fence
 *	and return -ENOENT.  If it succeeds, or if it had already been
 *	called, return zero to indicate success.
 *
 *	Caller must hold the fence's lock.
 */
static int
dma_fence_ensure_signal_enabled(struct dma_fence *fence)
{
	bool already_enabled;

	KASSERT(dma_fence_referenced_p(fence));
	KASSERT(spin_is_locked(FENCE_LOCK(fence)));

	/* Determine whether signalling was enabled, and enable it.  */
	already_enabled = test_and_set_bit(DMA_FENCE_FLAG_ENABLE_SIGNAL_BIT,
	    &fence->flags);

	/* If the fence was already signalled, fail with -ENOENT.  */
	if (fence->flags & (1u << DMA_FENCE_FLAG_SIGNALED_BIT))
		return -ENOENT;

	/*
	 * Otherwise, if it wasn't enabled yet, try to enable
	 * signalling.
	 */
	if (!already_enabled && fence->ops->enable_signaling) {
		SDT_PROBE1(sdt, drm, fence, enable_signaling,  fence);
		if (!(*fence->ops->enable_signaling)(fence)) {
			/* If it failed, signal and return -ENOENT.  */
			dma_fence_signal_locked(fence);
			return -ENOENT;
		}
	}

	/* Success!  */
	return 0;
}

/*
 * dma_fence_add_callback(fence, fcb, fn)
 *
 *	If fence has been signalled, return -ENOENT.  If the enable
 *	signalling callback hasn't been called yet, call it; if it
 *	fails, return -ENOENT.  Otherwise, arrange to call fn(fence,
 *	fcb) when it is signalled, and return 0.
 *
 *	The fence uses memory allocated by the caller in fcb from the
 *	time of dma_fence_add_callback either to the time of
 *	dma_fence_remove_callback, or just before calling fn.
 */
int
dma_fence_add_callback(struct dma_fence *fence, struct dma_fence_cb *fcb,
    dma_fence_func_t fn)
{
	int ret;

	KASSERT(dma_fence_referenced_p(fence));

	/* Optimistically try to skip the lock if it's already signalled.  */
	if (atomic_load_relaxed(&fence->flags) &
	    (1u << DMA_FENCE_FLAG_SIGNALED_BIT)) {
		ret = -ENOENT;
		goto out0;
	}

	/* Acquire the lock.  */
	spin_lock(FENCE_LOCK(fence));

	/* Ensure signalling is enabled, or fail if we can't.  */
	ret = dma_fence_ensure_signal_enabled(fence);
	if (ret)
		goto out1;

	/* Insert the callback.  */
	SDT_PROBE2(sdt, drm, fence, add_callback,  fence, fcb);
	fcb->func = fn;
	list_add_tail(&fcb->node, &fence->cb_list);
	ret = 0;

	/* Release the lock and we're done.  */
out1:	spin_unlock(FENCE_LOCK(fence));
out0:	if (ret) {
		/* As on Linux: not queued, so removal reports false.  */
		INIT_LIST_HEAD(&fcb->node);
		fcb->func = NULL;
	}
	return ret;
}

/*
 * dma_fence_remove_callback(fence, fcb)
 *
 *	Remove the callback fcb from fence.  Return true if it was
 *	removed from the list, or false if it had already run and so
 *	was no longer queued anyway.  Caller must have already called
 *	dma_fence_add_callback(fence, fcb).
 */
bool
dma_fence_remove_callback(struct dma_fence *fence, struct dma_fence_cb *fcb)
{
	bool onqueue;

	KASSERT(dma_fence_referenced_p(fence));

	spin_lock(FENCE_LOCK(fence));
	onqueue = !list_empty(&fcb->node);
	if (onqueue) {
		SDT_PROBE2(sdt, drm, fence, remove_callback,  fence, fcb);
		list_del_init(&fcb->node);
	}
	spin_unlock(FENCE_LOCK(fence));

	return onqueue;
}

/*
 * dma_fence_enable_signaling(fence)
 *
 *	If it hasn't been called yet and the fence hasn't been
 *	signalled yet, call the fence's enable_sw_signaling callback.
 *	If when that happens, the callback indicates failure by
 *	returning false, signal the fence.
 */
void
dma_fence_enable_signaling(struct dma_fence *fence)
{

	KASSERT(dma_fence_referenced_p(fence));

	spin_lock(FENCE_LOCK(fence));
	if ((fence->flags & (1u << DMA_FENCE_FLAG_SIGNALED_BIT)) == 0)
		(void)dma_fence_ensure_signal_enabled(fence);
	spin_unlock(FENCE_LOCK(fence));
}

/*
 * dma_fence_is_signaled(fence)
 *
 *	Test whether the fence has been signalled.  If it has been
 *	signalled by dma_fence_signal(_locked), return true.  If the
 *	signalled callback returns true indicating that some implicit
 *	external condition has changed, call the callbacks as if with
 *	dma_fence_signal.
 */
bool
dma_fence_is_signaled(struct dma_fence *fence)
{
	bool signaled;

	KASSERT(dma_fence_referenced_p(fence));

	spin_lock(FENCE_LOCK(fence));
	signaled = dma_fence_is_signaled_locked(fence);
	spin_unlock(FENCE_LOCK(fence));

	return signaled;
}

/*
 * dma_fence_is_signaled_locked(fence)
 *
 *	Test whether the fence has been signalled.  Like
 *	dma_fence_is_signaleed, but caller already holds the fence's lock.
 */
bool
dma_fence_is_signaled_locked(struct dma_fence *fence)
{

	KASSERT(dma_fence_referenced_p(fence));
	KASSERT(spin_is_locked(FENCE_LOCK(fence)));

	/* Check whether we already set the signalled bit.  */
	if (fence->flags & (1u << DMA_FENCE_FLAG_SIGNALED_BIT))
		return true;

	/* If there's a signalled callback, test it.  */
	if (fence->ops->signaled) {
		SDT_PROBE1(sdt, drm, fence, test,  fence);
		if ((*fence->ops->signaled)(fence)) {
			/*
			 * It's been signalled implicitly by some
			 * external phenomonen.  Act as though someone
			 * has called dma_fence_signal.
			 */
			dma_fence_signal_locked(fence);
			return true;
		}
	}

	return false;
}

/*
 * dma_fence_set_error(fence, error)
 *
 *	Set an error code prior to dma_fence_signal for use by a
 *	waiter to learn about success or failure of the fence.
 */
void
dma_fence_set_error(struct dma_fence *fence, int error)
{

	KASSERTMSG(fence->f_magic != FENCE_MAGIC_BAD, "fence %p", fence);
	KASSERTMSG(fence->f_magic == FENCE_MAGIC_GOOD, "fence %p", fence);
	KASSERT((atomic_load_relaxed(&fence->flags) &
		(1u << DMA_FENCE_FLAG_SIGNALED_BIT)) == 0);
	KASSERTMSG(error >= -ELAST, "%d", error);
	KASSERTMSG(error < 0, "%d", error);

	SDT_PROBE2(sdt, drm, fence, set_error,  fence, error);
	fence->error = error;
}

/*
 * dma_fence_get_status(fence)
 *
 *	Return 0 if fence has yet to be signalled, 1 if it has been
 *	signalled without error, or negative error code if
 *	dma_fence_set_error was used.
 */
int
dma_fence_get_status(struct dma_fence *fence)
{
	int ret;

	KASSERTMSG(fence->f_magic != FENCE_MAGIC_BAD, "fence %p", fence);
	KASSERTMSG(fence->f_magic == FENCE_MAGIC_GOOD, "fence %p", fence);

	spin_lock(FENCE_LOCK(fence));
	ret = dma_fence_get_status_locked(fence);
	spin_unlock(FENCE_LOCK(fence));

	return ret;
}

/*
 * dma_fence_get_status_locked(fence)
 *
 *	Like dma_fence_get_status, with the fence's lock held.
 */
int
dma_fence_get_status_locked(struct dma_fence *fence)
{

	KASSERT(spin_is_locked(FENCE_LOCK(fence)));

	if (!dma_fence_is_signaled_locked(fence))
		return 0;
	if (fence->error) {
		KASSERTMSG(fence->error < 0, "%d", fence->error);
		return fence->error;
	}
	return 1;
}

/*
 * dma_fence_run_callbacks(fence)
 *
 *	Wake waiters, then dequeue each callback and call it, with the
 *	fence's lock held.  Then, if the driver's ops have neither wait
 *	nor release, detach from them so that the module providing them
 *	may go away (see <linux/dma-fence.h>).
 */
static void
dma_fence_run_callbacks(struct dma_fence *fence)
{
	struct dma_fence_cb *fcb, *next;
	const struct dma_fence_ops *ops;

	KASSERT(spin_is_locked(FENCE_LOCK(fence)));

	cv_broadcast(&fence->f_cv);

	list_for_each_entry_safe(fcb, next, &fence->cb_list, node) {
		SDT_PROBE2(sdt, drm, fence, callback,  fence, fcb);
		list_del_init(&fcb->node);
		(*fcb->func)(fence, fcb);
	}

	ops = fence_ops(fence);
	if (ops != NULL && ops->wait == NULL && ops->release == NULL)
		atomic_store_release(&fence->ops, NULL);
}

/*
 * dma_fence_signal_ts_locked(fence, timestamp)
 *
 *	Signal the fence at the given time, with its lock held.  Return
 *	true if it had already been signalled (then nothing changes).
 */
static bool
dma_fence_signal_ts_locked(struct dma_fence *fence, ktime_t timestamp)
{

	KASSERT(dma_fence_referenced_p(fence));
	KASSERT(spin_is_locked(FENCE_LOCK(fence)));

	if (test_and_set_bit(DMA_FENCE_FLAG_SIGNALED_BIT, &fence->flags))
		return true;

	SDT_PROBE1(sdt, drm, fence, signal,  fence);

	fence->timestamp = timestamp;
	set_bit(DMA_FENCE_FLAG_TIMESTAMP_BIT, &fence->flags);

	dma_fence_run_callbacks(fence);
	return false;
}

/*
 * dma_fence_signal(fence), dma_fence_signal_locked(fence)
 *
 *	Signal the fence now: wake waiters and run the callbacks.  Only
 *	the first signal has any effect.  The _locked variant requires
 *	the fence's lock to be held.
 */
void
dma_fence_signal(struct dma_fence *fence)
{

	(void)dma_fence_check_and_signal(fence);
}

void
dma_fence_signal_locked(struct dma_fence *fence)
{

	(void)dma_fence_signal_ts_locked(fence, ktime_get());
}

/*
 * dma_fence_signal_timestamp(fence, ts), dma_fence_signal_timestamp_locked
 *
 *	Signal the fence, recording ts (CLOCK_MONOTONIC) as the time it
 *	completed.
 */
void
dma_fence_signal_timestamp(struct dma_fence *fence, ktime_t timestamp)
{

	spin_lock(FENCE_LOCK(fence));
	(void)dma_fence_signal_ts_locked(fence, timestamp);
	spin_unlock(FENCE_LOCK(fence));
}

void
dma_fence_signal_timestamp_locked(struct dma_fence *fence, ktime_t timestamp)
{

	(void)dma_fence_signal_ts_locked(fence, timestamp);
}

/*
 * dma_fence_check_and_signal(fence), dma_fence_check_and_signal_locked
 *
 *	Signal the fence unless already signalled.  Return true if it
 *	had already been signalled, false if this call signalled it.
 */
bool
dma_fence_check_and_signal(struct dma_fence *fence)
{
	bool already;

	spin_lock(FENCE_LOCK(fence));
	already = dma_fence_signal_ts_locked(fence, ktime_get());
	spin_unlock(FENCE_LOCK(fence));

	return already;
}

bool
dma_fence_check_and_signal_locked(struct dma_fence *fence)
{

	return dma_fence_signal_ts_locked(fence, ktime_get());
}

/*
 * dma_fence_set_deadline(fence, deadline)
 *
 *	Tell the signaller we would like the fence signalled by
 *	deadline, if it cares.  Called without the fence's lock.
 */
void
dma_fence_set_deadline(struct dma_fence *fence, ktime_t deadline)
{
	const struct dma_fence_ops *ops;

	rcu_read_lock();
	ops = fence_ops(fence);
	if (ops != NULL && ops->set_deadline != NULL &&
	    !dma_fence_test_signaled_flag(fence))
		(*ops->set_deadline)(fence, deadline);
	rcu_read_unlock();
}

/*
 * dma_fence_driver_name(fence), dma_fence_timeline_name(fence)
 *
 *	The names the driver gives the fence, or placeholders once it
 *	has detached.  Caller must be in an RCU read section and use
 *	the string only within it.
 */
const char *
dma_fence_driver_name(struct dma_fence *fence)
{
	const struct dma_fence_ops *ops = fence_ops(fence);

	return ops != NULL ? (*ops->get_driver_name)(fence) :
	    "detached-driver";
}

const char *
dma_fence_timeline_name(struct dma_fence *fence)
{
	const struct dma_fence_ops *ops = fence_ops(fence);

	return ops != NULL ? (*ops->get_timeline_name)(fence) :
	    "signaled-timeline";
}

/*
 * dma_fence_describe(fence, seq)
 *
 *	Describe fence for debugfs; NetBSD has none.
 */
void
dma_fence_describe(struct dma_fence *fence, struct seq_file *seq)
{

	(void)fence;
	(void)seq;
}

struct wait_any {
	struct dma_fence_cb	fcb;
	struct wait_any1 {
		kmutex_t	lock;
		kcondvar_t	cv;
		struct wait_any	*cb;
		bool		done;
	}		*common;
};

static void
wait_any_cb(struct dma_fence *fence, struct dma_fence_cb *fcb)
{
	struct wait_any *cb = container_of(fcb, struct wait_any, fcb);

	KASSERT(dma_fence_referenced_p(fence));

	mutex_enter(&cb->common->lock);
	cb->common->done = true;
	cv_broadcast(&cb->common->cv);
	mutex_exit(&cb->common->lock);
}

/*
 * dma_fence_wait_any_timeout(fence, nfences, intr, timeout, ip)
 *
 *	Wait for any of fences[0], fences[1], fences[2], ...,
 *	fences[nfences-1] to be signalled.  If ip is nonnull, set *ip
 *	to the index of the first one.
 *
 *	Return -ERESTARTSYS if interrupted, 0 on timeout, or time
 *	remaining (at least 1) on success.
 */
long
dma_fence_wait_any_timeout(struct dma_fence **fences, uint32_t nfences,
    bool intr, long timeout, uint32_t *ip)
{
	struct wait_any1 common;
	struct wait_any *cb;
	uint32_t i, j;
	int start, end;
	long ret = 0;

	KASSERTMSG(timeout >= 0, "timeout %ld", timeout);
	KASSERTMSG(timeout <= MAX_SCHEDULE_TIMEOUT, "timeout %ld", timeout);

	/* Optimistically check whether any are signalled.  */
	for (i = 0; i < nfences; i++) {
		KASSERT(dma_fence_referenced_p(fences[i]));
		if (dma_fence_is_signaled(fences[i])) {
			if (ip)
				*ip = i;
			return MAX(1, timeout);
		}
	}

	/*
	 * If timeout is zero, we're just polling, so stop here as if
	 * we timed out instantly.
	 */
	if (timeout == 0)
		return 0;

	/* Allocate an array of callback records.  */
	cb = kcalloc(nfences, sizeof(cb[0]), GFP_KERNEL);
	if (cb == NULL)
		return -ENOMEM;

	/* Initialize a mutex and condvar for the common wait.  */
	mutex_init(&common.lock, MUTEX_DEFAULT, IPL_VM);
	cv_init(&common.cv, "fence");
	common.cb = cb;
	common.done = false;

	/*
	 * Add a callback to each of the fences, or stop if already
	 * signalled.
	 */
	for (i = 0; i < nfences; i++) {
		cb[i].common = &common;
		KASSERT(dma_fence_referenced_p(fences[i]));
		ret = dma_fence_add_callback(fences[i], &cb[i].fcb,
		    &wait_any_cb);
		if (ret) {
			KASSERT(ret == -ENOENT);
			if (ip)
				*ip = i;
			ret = MAX(1, timeout);
			goto out;
		}
	}

	/*
	 * None of them was ready immediately.  Wait for one of the
	 * callbacks to notify us when it is done.
	 */
	mutex_enter(&common.lock);
	while (!common.done) {
		/* Wait for the time remaining.  */
		start = getticks();
		if (intr) {
			if (timeout != MAX_SCHEDULE_TIMEOUT) {
				ret = -cv_timedwait_sig(&common.cv,
				    &common.lock, MIN(timeout, /* paranoia */
					MAX_SCHEDULE_TIMEOUT));
			} else {
				ret = -cv_wait_sig(&common.cv, &common.lock);
			}
		} else {
			if (timeout != MAX_SCHEDULE_TIMEOUT) {
				ret = -cv_timedwait(&common.cv,
				    &common.lock, MIN(timeout, /* paranoia */
					MAX_SCHEDULE_TIMEOUT));
			} else {
				cv_wait(&common.cv, &common.lock);
				ret = 0;
			}
		}
		end = getticks();

		/* Deduct from time remaining.  If none left, time out.  */
		if (timeout != MAX_SCHEDULE_TIMEOUT) {
			timeout -= MIN(timeout,
			    (unsigned)end - (unsigned)start);
			if (timeout == 0)
				ret = -EWOULDBLOCK;
		}

		/* If the wait failed, give up.  */
		if (ret)
			break;
	}
	mutex_exit(&common.lock);

	/*
	 * Massage the return code if nonzero:
	 * - if we were interrupted, return -ERESTARTSYS;
	 * - if we timed out, return 0.
	 * No other failure is possible.  On success, ret=0 but we
	 * check again below to verify anyway.
	 */
	if (ret) {
		KASSERTMSG((ret == -EINTR || ret == -ERESTART ||
			ret == -EWOULDBLOCK), "ret=%ld", ret);
		if (ret == -EINTR || ret == -ERESTART) {
			ret = -ERESTARTSYS;
		} else if (ret == -EWOULDBLOCK) {
			KASSERT(timeout != MAX_SCHEDULE_TIMEOUT);
			ret = 0;	/* timed out */
		}
	}

	KASSERT(ret != -ERESTART); /* would be confused with time left */

	/*
	 * Test whether any of the fences has been signalled.  If they
	 * have, return success.
	 */
	for (j = 0; j < nfences; j++) {
		if (dma_fence_is_signaled(fences[j])) {
			if (ip)
				*ip = j;
			ret = MAX(1, timeout);
			goto out;
		}
	}

	/*
	 * If user passed MAX_SCHEDULE_TIMEOUT, we can't return 0
	 * meaning timed out because we're supposed to wait forever.
	 */
	KASSERT(timeout == MAX_SCHEDULE_TIMEOUT ? ret != 0 : 1);

out:	while (i --> 0)
		(void)dma_fence_remove_callback(fences[i], &cb[i].fcb);
	cv_destroy(&common.cv);
	mutex_destroy(&common.lock);
	kfree(cb);
	return ret;
}

/*
 * dma_fence_wait_timeout(fence, intr, timeout)
 *
 *	Wait until fence is signalled; or until interrupt, if intr is
 *	true; or until timeout, if positive.  Return -ERESTARTSYS if
 *	interrupted, negative error code on any other error, zero on
 *	timeout, or positive number of ticks remaining if the fence is
 *	signalled before the timeout.  Works by calling the fence wait
 *	callback.
 *
 *	The timeout must be nonnegative and at most
 *	MAX_SCHEDULE_TIMEOUT, which means wait indefinitely.
 */
long
dma_fence_wait_timeout(struct dma_fence *fence, bool intr, long timeout)
{
	const struct dma_fence_ops *ops;
	long ret;

	KASSERT(dma_fence_referenced_p(fence));
	KASSERTMSG(timeout >= 0, "timeout %ld", timeout);
	KASSERTMSG(timeout <= MAX_SCHEDULE_TIMEOUT, "timeout %ld", timeout);

	SDT_PROBE3(sdt, drm, fence, wait_start,  fence, intr, timeout);
	ops = fence_ops(fence);
	if (ops != NULL && ops->wait != NULL)
		ret = (*ops->wait)(fence, intr, timeout);
	else
		ret = dma_fence_default_wait(fence, intr, timeout);
	SDT_PROBE2(sdt, drm, fence, wait_done,  fence, ret);

	return ret;
}

/*
 * dma_fence_wait(fence, intr)
 *
 *	Wait until fence is signalled; or until interrupt, if intr is
 *	true.  Return -ERESTARTSYS if interrupted, negative error code
 *	on any other error, zero on sucess.  Works by calling the fence
 *	wait callback with MAX_SCHEDULE_TIMEOUT.
 */
long
dma_fence_wait(struct dma_fence *fence, bool intr)
{
	long ret;

	KASSERT(dma_fence_referenced_p(fence));

	ret = dma_fence_wait_timeout(fence, intr, MAX_SCHEDULE_TIMEOUT);
	KASSERT(ret != 0);
	KASSERTMSG(ret == -ERESTARTSYS || ret == MAX_SCHEDULE_TIMEOUT,
	    "ret=%ld", ret);

	return (ret < 0 ? ret : 0);
}

/*
 * dma_fence_default_wait(fence, intr, timeout)
 *
 *	Default implementation of fence wait callback using a condition
 *	variable.  If the fence is already signalled, return timeout,
 *	or 1 if timeout is zero meaning poll.  If the enable signalling
 *	callback hasn't been called, call it, and if it fails, act as
 *	if the fence had been signalled.  Otherwise, wait on the
 *	internal condvar.  If timeout is MAX_SCHEDULE_TIMEOUT, wait
 *	indefinitely.
 */
/*
 * A driver may signal its fences by hand, as Linux lets it (i915 does
 * for its requests): it sets the signalled bit and calls the callbacks
 * itself, under the fence's lock, without dma_fence_signal.  The
 * waiter is therefore also woken through a callback of its own.
 */
static void
dma_fence_default_wait_cb(struct dma_fence *fence, struct dma_fence_cb *fcb)
{

	cv_broadcast(&fence->f_cv);
}

long
dma_fence_default_wait(struct dma_fence *fence, bool intr, long timeout)
{
	struct dma_fence_cb waitcb;
	int starttime = 0, now = 0, deadline = 0; /* XXXGCC */
	kmutex_t *lock = &FENCE_LOCK(fence)->sl_lock;
	long ret = 0;

	KASSERT(dma_fence_referenced_p(fence));
	KASSERTMSG(timeout >= 0, "timeout %ld", timeout);
	KASSERTMSG(timeout <= MAX_SCHEDULE_TIMEOUT, "timeout %ld", timeout);

	/* Optimistically try to skip the lock if it's already signalled.  */
	if (atomic_load_relaxed(&fence->flags) &
	    (1u << DMA_FENCE_FLAG_SIGNALED_BIT))
		return MAX(1, timeout);

	/* Acquire the lock.  */
	spin_lock(FENCE_LOCK(fence));

	/* Ensure signalling is enabled, or stop if already completed.  */
	if (dma_fence_ensure_signal_enabled(fence) != 0) {
		ret = MAX(1, timeout);
		goto out;
	}

	/* If merely polling, stop here.  */
	if (timeout == 0) {
		ret = 0;
		goto out;
	}

	/* Find out what our deadline is so we can handle spurious wakeup.  */
	if (timeout < MAX_SCHEDULE_TIMEOUT) {
		now = getticks();
		starttime = now;
		deadline = starttime + timeout;
	}

	waitcb.func = dma_fence_default_wait_cb;
	list_add(&waitcb.node, &fence->cb_list);

	/* Wait until the signalled bit is set.  */
	while (!(fence->flags & (1u << DMA_FENCE_FLAG_SIGNALED_BIT))) {
		/*
		 * If there's a timeout and we've passed the deadline,
		 * give up.
		 */
		if (timeout < MAX_SCHEDULE_TIMEOUT) {
			now = getticks();
			if (deadline <= now) {
				ret = -EWOULDBLOCK;
				break;
			}
		}

		/* Wait for the time remaining.  */
		if (intr) {
			if (timeout < MAX_SCHEDULE_TIMEOUT) {
				ret = -cv_timedwait_sig(&fence->f_cv, lock,
				    deadline - now);
			} else {
				ret = -cv_wait_sig(&fence->f_cv, lock);
			}
		} else {
			if (timeout < MAX_SCHEDULE_TIMEOUT) {
				ret = -cv_timedwait(&fence->f_cv, lock,
				    deadline - now);
			} else {
				cv_wait(&fence->f_cv, lock);
				ret = 0;
			}
		}

		/* If the wait failed, give up.  */
		if (ret)
			break;
	}

	/* Still queued unless signalling took it off the list.  */
	if (!list_empty(&waitcb.node))
		list_del(&waitcb.node);

	/*
	 * Massage the return code if nonzero:
	 * - if we were interrupted, return -ERESTARTSYS;
	 * - if we timed out, return 0.
	 * No other failure is possible.  On success, ret=0 but we
	 * check again below to verify anyway.
	 */
	if (ret) {
		KASSERTMSG((ret == -EINTR || ret == -ERESTART ||
			ret == -EWOULDBLOCK), "ret=%ld", ret);
		if (ret == -EINTR || ret == -ERESTART) {
			ret = -ERESTARTSYS;
		} else if (ret == -EWOULDBLOCK) {
			KASSERT(timeout < MAX_SCHEDULE_TIMEOUT);
			ret = 0;	/* timed out */
		}
	}

	KASSERT(ret != -ERESTART); /* would be confused with time left */

	/* Check again in case it was signalled after a wait.  */
	if (fence->flags & (1u << DMA_FENCE_FLAG_SIGNALED_BIT)) {
		if (timeout < MAX_SCHEDULE_TIMEOUT)
			ret = MAX(1, deadline - now);
		else
			ret = MAX_SCHEDULE_TIMEOUT;
	}

out:	/* All done.  Release the lock.  */
	spin_unlock(FENCE_LOCK(fence));
	return ret;
}

/*
 * linux_dma_fence_signal_begin(fence)
 *
 *	Set fence's signalled bit, without waking waiters yet.  Return
 *	true if it was newly set, false if it was already set.
 */
bool
linux_dma_fence_signal_begin(struct dma_fence *fence)
{

	KASSERTMSG(fence->f_magic != FENCE_MAGIC_BAD, "fence %p", fence);
	KASSERTMSG(fence->f_magic == FENCE_MAGIC_GOOD, "fence %p", fence);

	if (test_and_set_bit(DMA_FENCE_FLAG_SIGNALED_BIT, &fence->flags))
		return false;

	return true;
}

/*
 * linux_dma_fence_signal_wake(fence)
 *
 *	Set fence's timestamp and wake fence's waiters.  Caller must
 *	have previously called linux_dma_fence_signal_begin and it must have
 *	previously returned true.
 */
void
linux_dma_fence_signal_wake(struct dma_fence *fence, ktime_t timestamp)
{

	KASSERTMSG(fence->f_magic != FENCE_MAGIC_BAD, "fence %p", fence);
	KASSERTMSG(fence->f_magic == FENCE_MAGIC_GOOD, "fence %p", fence);

	spin_lock(FENCE_LOCK(fence));

	KASSERT(dma_fence_test_signaled_flag(fence));

	SDT_PROBE1(sdt, drm, fence, signal,  fence);

	fence->timestamp = timestamp;
	set_bit(DMA_FENCE_FLAG_TIMESTAMP_BIT, &fence->flags);

	dma_fence_run_callbacks(fence);

	spin_unlock(FENCE_LOCK(fence));
}
