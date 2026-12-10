/*	$NetBSD: linux_dma_resv.c,v 1.22 2022/02/15 22:51:03 riastradh Exp $	*/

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
__KERNEL_RCSID(0, "$NetBSD: linux_dma_resv.c,v 1.22 2022/02/15 22:51:03 riastradh Exp $");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/poll.h>
#include <sys/select.h>

#include <linux/dma-fence.h>
#include <linux/dma-fence-array.h>
#include <linux/dma-resv.h>
#include <linux/slab.h>
#include <linux/ww_mutex.h>

/*
 * Reservation objects hold a ww_mutex and a list of fences, each tagged
 * with an enum dma_resv_usage.  See <linux/dma-resv.h> for the data
 * layout and the reader/writer protocol:
 *
 * - Writers hold the lock.  They append (fill the slot, then publish
 *   the count with a release store), replace entries in place (one
 *   atomic store of the packed fence/usage word), or install a new
 *   list (release store of obj->fences; the old list's memory is freed
 *   after an RCU grace period).
 *
 * - Lockless readers load obj->fences and entries under RCU and take a
 *   fence reference with dma_fence_get_rcu, which fails if the fence is
 *   on its way out; fence memory itself is freed after RCU, so the
 *   attempt is safe.  If the list is replaced, they restart.
 */

DEFINE_WW_CLASS(reservation_ww_class __cacheline_aligned);

#define	USAGE_MASK	((uintptr_t)3)
CTASSERT(DMA_RESV_USAGE_BOOKKEEP <= USAGE_MASK);

static inline uintptr_t
entry_pack(struct dma_fence *fence, enum dma_resv_usage usage)
{

	KASSERT(((uintptr_t)fence & USAGE_MASK) == 0);
	return (uintptr_t)fence | (uintptr_t)usage;
}

static inline struct dma_fence *
entry_fence(uintptr_t e)
{

	return (struct dma_fence *)(e & ~USAGE_MASK);
}

static inline enum dma_resv_usage
entry_usage(uintptr_t e)
{

	return (enum dma_resv_usage)(e & USAGE_MASK);
}

static struct dma_resv_list *
list_alloc(uint32_t max)
{
	struct dma_resv_list *list;

	list = kmalloc(offsetof(struct dma_resv_list, table[max]), GFP_KERNEL);
	if (list == NULL)
		return NULL;
	list->num_fences = 0;
	list->max_fences = max;
	return list;
}

/*
 * Make list obj's list, for lockless readers too.  The list first,
 * then the count: a reader that has seen the new count sees the new
 * list or a later one.  Caller holds obj's lock.
 */
static void
list_publish(struct dma_resv *obj, struct dma_resv_list *list)
{

	atomic_store_release(&obj->fences, list);
	atomic_store_release(&obj->gen, obj->gen + 1);
}

static void
list_free_cb(struct rcu_head *rcu)
{
	struct dma_resv_list *list = container_of(rcu, struct dma_resv_list,
	    rol_rcu);

	kfree(list);
}

/* Free a list's memory once lockless readers are done with it.  */
static void
list_defer_free(struct dma_resv_list *list)
{

	call_rcu(&list->rol_rcu, &list_free_cb);
}

/* Drop the references a list holds.  Caller has exclusive access.  */
static void
list_put_fences(struct dma_resv_list *list)
{
	uint32_t i;

	for (i = 0; i < list->num_fences; i++)
		dma_fence_put(entry_fence(list->table[i]));
}

static inline struct dma_resv_list *
dma_resv_list_locked(struct dma_resv *obj)
{

	return obj->fences;
}

static inline bool
fence_is_later_or_same(struct dma_fence *f1, struct dma_fence *f2)
{

	return f1 == f2 || dma_fence_is_later(f1, f2);
}

/*
 * dma_resv_init(obj)
 *
 *	Initialize a reservation object.  Destroy with dma_resv_fini.
 */
void
dma_resv_init(struct dma_resv *obj)
{

	ww_mutex_init(&obj->lock, &reservation_ww_class);
	obj->fences = NULL;
	obj->gen = 0;
}

/*
 * dma_resv_fini(obj)
 *
 *	Destroy a reservation object, dropping its fences.  Caller must
 *	have exclusive access.
 */
void
dma_resv_fini(struct dma_resv *obj)
{
	struct dma_resv_list *list = obj->fences;

	if (list != NULL) {
		list_put_fences(list);
		/* Exclusive access: nobody can be reading it.  */
		kfree(list);
		obj->fences = NULL;
	}
	ww_mutex_destroy(&obj->lock);
}

/*
 * dma_resv_lock(robj, ctx)
 *
 *	Acquire a reservation object's lock.  Return 0 on success,
 *	-EALREADY if caller already holds it, -EDEADLK if a
 *	higher-priority owner holds it and the caller must back out and
 *	retry.
 */
int
dma_resv_lock(struct dma_resv *robj,
    struct ww_acquire_ctx *ctx)
{

	return ww_mutex_lock(&robj->lock, ctx);
}

/*
 * dma_resv_lock_slow(robj, ctx)
 *
 *	Acquire a reservation object's lock.  Caller must not hold
 *	this lock or any others -- this is to be used in slow paths
 *	after dma_resv_lock or dma_resv_lock_interruptible has failed
 *	and the caller has backed out all other locks.
 */
void
dma_resv_lock_slow(struct dma_resv *robj,
    struct ww_acquire_ctx *ctx)
{

	ww_mutex_lock_slow(&robj->lock, ctx);
}

/*
 * dma_resv_lock_interruptible(robj, ctx)
 *
 *	Acquire a reservation object's lock.  Return 0 on success,
 *	-EALREADY if caller already holds it, -EDEADLK if a
 *	higher-priority owner holds it and the caller must back out and
 *	retry, -EINTR if interrupted.
 */
int
dma_resv_lock_interruptible(struct dma_resv *robj,
    struct ww_acquire_ctx *ctx)
{

	return ww_mutex_lock_interruptible(&robj->lock, ctx);
}

/*
 * dma_resv_lock_slow_interruptible(robj, ctx)
 *
 *	Acquire a reservation object's lock.  Caller must not hold
 *	this lock or any others -- this is to be used in slow paths
 *	after dma_resv_lock or dma_resv_lock_interruptible has failed
 *	and the caller has backed out all other locks.  Return 0 on
 *	success, -EINTR if interrupted.
 */
int
dma_resv_lock_slow_interruptible(struct dma_resv *robj,
    struct ww_acquire_ctx *ctx)
{

	return ww_mutex_lock_slow_interruptible(&robj->lock, ctx);
}

/*
 * dma_resv_trylock(robj)
 *
 *	Try to acquire a reservation object's lock without blocking.
 *	Return true on success, false on failure.
 */
bool
dma_resv_trylock(struct dma_resv *robj)
{

	return ww_mutex_trylock(&robj->lock, NULL);
}

/*
 * dma_resv_locking_ctx(robj)
 *
 *	Return a pointer to the ww_acquire_ctx used by the owner of
 *	the reservation object's lock, or NULL if it is either not
 *	owned or if it is locked without context.
 */
struct ww_acquire_ctx *
dma_resv_locking_ctx(struct dma_resv *robj)
{

	return ww_mutex_locking_ctx(&robj->lock);
}

/*
 * dma_resv_unlock(robj)
 *
 *	Release a reservation object's lock.
 */
void
dma_resv_unlock(struct dma_resv *robj)
{

	return ww_mutex_unlock(&robj->lock);
}

/*
 * dma_resv_is_locked(robj)
 *
 *	True if robj is locked.
 */
bool
dma_resv_is_locked(struct dma_resv *robj)
{

	return ww_mutex_is_locked(&robj->lock);
}

/*
 * dma_resv_held(robj)
 *
 *	True if robj is locked.
 */
bool
dma_resv_held(struct dma_resv *robj)
{

	return ww_mutex_is_locked(&robj->lock);
}

/*
 * dma_resv_assert_held(robj)
 *
 *	Panic if robj is not held, in DIAGNOSTIC builds.
 */
void
dma_resv_assert_held(struct dma_resv *robj)
{

	KASSERT(dma_resv_held(robj));
}

/*
 * dma_resv_reserve_fences(obj, num)
 *
 *	Make room for num more dma_resv_add_fence calls, so they cannot
 *	fail.  Caller must hold the lock.  Returns 0 or -ENOMEM.
 *
 *	When it must grow the list, signalled fences are left behind in
 *	the old one, so lists do not fill up with finished work.
 */
int
dma_resv_reserve_fences(struct dma_resv *obj, unsigned num)
{
	struct dma_resv_list *old, *new;
	uint32_t i, j, max;

	dma_resv_assert_held(obj);

	old = dma_resv_list_locked(obj);
	if (old != NULL && old->max_fences - old->num_fences >= num)
		return 0;

	max = (old ? old->num_fences : 0) + num;
	if (old != NULL && max < 2*old->max_fences)
		max = 2*old->max_fences;
	if (max < 4)
		max = 4;
	if (max < num)		/* overflow */
		return -ENOMEM;

	new = list_alloc(max);
	if (new == NULL)
		return -ENOMEM;

	/*
	 * Carry over the unsignalled fences.  The signalled ones are
	 * dropped only after the new list is published, so lockless
	 * readers do not keep finding dying fences in the current list
	 * (they would restart until it is replaced).
	 */
	for (i = j = 0; old != NULL && i < old->num_fences; i++) {
		if (!dma_fence_is_signaled(entry_fence(old->table[i])))
			new->table[j++] = old->table[i];
	}
	new->num_fences = j;

	list_publish(obj, new);
	if (old != NULL) {
		/* The old list holds every reference not moved over.  */
		for (i = j = 0; i < old->num_fences; i++) {
			if (j < new->num_fences &&
			    old->table[i] == new->table[j])
				j++;
			else
				dma_fence_put(entry_fence(old->table[i]));
		}
		list_defer_free(old);
	}
	return 0;
}

/*
 * dma_resv_add_fence(obj, fence, usage)
 *
 *	Add fence to obj with the given usage, taking a reference.  Caller
 *	must hold the lock and have reserved a slot.
 *
 *	An existing entry is replaced instead if its fence has signalled,
 *	or if it comes from the same context as the new fence, is no
 *	later than it, and has a usage at least as weak -- so that every
 *	query that saw the old fence sees the new one, which signals no
 *	earlier.
 */
void
dma_resv_add_fence(struct dma_resv *obj, struct dma_fence *fence,
    enum dma_resv_usage usage)
{
	struct dma_resv_list *list;
	uint32_t i, n;

	dma_resv_assert_held(obj);
	KASSERT(usage <= DMA_RESV_USAGE_BOOKKEEP);

	dma_fence_get(fence);

	list = dma_resv_list_locked(obj);
	KASSERTMSG(list != NULL && list->num_fences < list->max_fences,
	    "dma_resv_add_fence without dma_resv_reserve_fences");

	n = list->num_fences;
	for (i = 0; i < n; i++) {
		uintptr_t e = list->table[i];
		struct dma_fence *old = entry_fence(e);

		if ((old->context == fence->context &&
			entry_usage(e) >= usage &&
			fence_is_later_or_same(fence, old)) ||
		    dma_fence_is_signaled(old)) {
			atomic_store_release(&list->table[i],
			    entry_pack(fence, usage));
			dma_fence_put(old);
			return;
		}
	}

	list->table[n] = entry_pack(fence, usage);
	atomic_store_release(&list->num_fences, n + 1);
}

/*
 * dma_resv_replace_fences(obj, context, replacement, usage)
 *
 *	Replace every fence from the given context with replacement, at
 *	the given usage.  Caller must hold the lock.
 */
void
dma_resv_replace_fences(struct dma_resv *obj, uint64_t context,
    struct dma_fence *replacement, enum dma_resv_usage usage)
{
	struct dma_resv_list *list;
	uint32_t i;

	dma_resv_assert_held(obj);

	list = dma_resv_list_locked(obj);
	for (i = 0; list != NULL && i < list->num_fences; i++) {
		struct dma_fence *old = entry_fence(list->table[i]);

		if (old->context != context)
			continue;
		atomic_store_release(&list->table[i],
		    entry_pack(dma_fence_get(replacement), usage));
		dma_fence_put(old);
	}
}

/*
 * Lockless iteration.
 */

static void
iter_restart_unlocked(struct dma_resv_iter *cursor)
{

	cursor->index = 0;
	cursor->is_restarted = true;
	/* The count first: the list is then at least as new as it.  */
	cursor->gen = atomic_load_acquire(&cursor->obj->gen);
	cursor->fences = atomic_load_consume(&cursor->obj->fences);
	cursor->num_fences = cursor->fences == NULL ? 0 :
	    atomic_load_acquire(&cursor->fences->num_fences);
}

/*
 * Find the next unsignalled fence with matching usage, starting at
 * cursor->index, and take a reference to it.  Caller holds
 * rcu_read_lock.  Restarts if the list was replaced or a fence was
 * already on its way out.
 */
static struct dma_fence *
iter_walk_unlocked(struct dma_resv_iter *cursor)
{

	for (;;) {
		/*
		 * Another list, or -- after a pause, during which the
		 * one remembered may have been freed -- another list
		 * at the same address?
		 */
		if (cursor->gen != atomic_load_acquire(&cursor->obj->gen) ||
		    cursor->fences != atomic_load_consume(&cursor->obj->fences)) {
			iter_restart_unlocked(cursor);
			continue;
		}
		while (cursor->index < cursor->num_fences) {
			uintptr_t e = atomic_load_consume(
			    &cursor->fences->table[cursor->index++]);
			struct dma_fence *fence;

			if (entry_usage(e) > cursor->usage)
				continue;
			fence = dma_fence_get_rcu(entry_fence(e));
			if (fence == NULL)
				goto restart;
			if (dma_fence_is_signaled(fence)) {
				dma_fence_put(fence);
				continue;
			}
			cursor->fence = fence;
			cursor->fence_usage = entry_usage(e);
			return fence;
		}
		return NULL;
restart:	iter_restart_unlocked(cursor);
	}
}

struct dma_fence *
dma_resv_iter_first_unlocked(struct dma_resv_iter *cursor)
{
	struct dma_fence *fence;

	dma_fence_put(cursor->fence);
	cursor->fence = NULL;

	rcu_read_lock();
	iter_restart_unlocked(cursor);
	fence = iter_walk_unlocked(cursor);
	rcu_read_unlock();

	return fence;
}

struct dma_fence *
dma_resv_iter_next_unlocked(struct dma_resv_iter *cursor)
{
	struct dma_fence *fence;

	dma_fence_put(cursor->fence);
	cursor->fence = NULL;

	rcu_read_lock();
	cursor->is_restarted = false;
	fence = iter_walk_unlocked(cursor);
	rcu_read_unlock();

	return fence;
}

/*
 * Locked iteration: every matching fence, signalled or not, without
 * taking references.
 */

static struct dma_fence *
iter_walk_locked(struct dma_resv_iter *cursor)
{

	while (cursor->index < cursor->num_fences) {
		uintptr_t e = cursor->fences->table[cursor->index++];

		if (entry_usage(e) > cursor->usage)
			continue;
		cursor->fence_usage = entry_usage(e);
		return entry_fence(e);
	}
	return NULL;
}

struct dma_fence *
dma_resv_iter_first(struct dma_resv_iter *cursor)
{

	dma_resv_assert_held(cursor->obj);

	cursor->index = 0;
	cursor->is_restarted = true;
	cursor->fences = dma_resv_list_locked(cursor->obj);
	cursor->num_fences = cursor->fences ? cursor->fences->num_fences : 0;

	return iter_walk_locked(cursor);
}

struct dma_fence *
dma_resv_iter_next(struct dma_resv_iter *cursor)
{

	dma_resv_assert_held(cursor->obj);
	cursor->is_restarted = false;

	return iter_walk_locked(cursor);
}

/*
 * snapshot(obj, usage, &n, &fences, &usages)
 *
 *	Collect references to the unsignalled fences of obj with usage
 *	at most `usage', without the lock.  usages may be NULL.  Returns
 *	0 or -ENOMEM; on success caller owns the arrays and references.
 */
static int
snapshot(struct dma_resv *obj, enum dma_resv_usage usage, unsigned *np,
    struct dma_fence ***fencesp, enum dma_resv_usage **usagesp)
{
	struct dma_resv_iter cursor;
	struct dma_fence *fence;
	struct dma_fence **fences = NULL;
	enum dma_resv_usage *usages = NULL;
	unsigned n = 0, max = 0;

	dma_resv_iter_begin(&cursor, obj, usage);
	dma_resv_for_each_fence_unlocked(&cursor, fence) {
		if (dma_resv_iter_is_restarted(&cursor)) {
			while (n)
				dma_fence_put(fences[--n]);
		}
		if (n == max) {
			unsigned newmax = max ? 2*max : 4;
			struct dma_fence **nf;
			enum dma_resv_usage *nu = NULL;

			nf = krealloc(fences, newmax*sizeof(*nf), GFP_KERNEL);
			if (nf != NULL)
				fences = nf;
			if (nf != NULL && usagesp != NULL) {
				nu = krealloc(usages, newmax*sizeof(*nu),
				    GFP_KERNEL);
				if (nu != NULL)
					usages = nu;
			}
			if (nf == NULL || (usagesp != NULL && nu == NULL)) {
				dma_resv_iter_end(&cursor);
				while (n)
					dma_fence_put(fences[--n]);
				kfree(fences);
				kfree(usages);
				return -ENOMEM;
			}
			max = newmax;
		}
		if (usages != NULL)
			usages[n] = dma_resv_iter_usage(&cursor);
		fences[n++] = dma_fence_get(fence);
	}
	dma_resv_iter_end(&cursor);

	*np = n;
	*fencesp = fences;
	if (usagesp != NULL)
		*usagesp = usages;
	return 0;
}

/*
 * dma_resv_get_fences(obj, usage, &num, &fences)
 *
 *	Return a kmalloc'd array of references to obj's unsignalled
 *	fences with usage at most `usage'.  Caller must dma_fence_put
 *	each and kfree the array.  *fences is NULL when *num is 0.
 */
int
dma_resv_get_fences(struct dma_resv *obj, enum dma_resv_usage usage,
    unsigned *nump, struct dma_fence ***fencesp)
{
	unsigned n;
	struct dma_fence **fences;
	int ret;

	ret = snapshot(obj, usage, &n, &fences, NULL);
	if (ret)
		return ret;
	if (n == 0) {
		kfree(fences);
		fences = NULL;
	}
	*nump = n;
	*fencesp = fences;
	return 0;
}

/*
 * dma_resv_get_singleton(obj, usage, &fence)
 *
 *	Return in *fence one fence that signals when all of obj's fences
 *	with usage at most `usage' have: NULL if there are none, the
 *	fence itself if there is one, else a new fence array.  Caller
 *	must dma_fence_put the result.  Returns 0 or -ENOMEM.
 */
int
dma_resv_get_singleton(struct dma_resv *obj, enum dma_resv_usage usage,
    struct dma_fence **fencep)
{
	struct dma_fence_array *array;
	struct dma_fence **fences;
	unsigned n, i;
	int ret;

	ret = dma_resv_get_fences(obj, usage, &n, &fences);
	if (ret)
		return ret;

	if (n == 0) {
		*fencep = NULL;
		return 0;
	}
	if (n == 1) {
		*fencep = fences[0];
		kfree(fences);
		return 0;
	}

	/* The array takes over fences[] and the references in it.  */
	array = dma_fence_array_create(n, fences, dma_fence_context_alloc(1),
	    1);
	if (array == NULL) {
		for (i = 0; i < n; i++)
			dma_fence_put(fences[i]);
		kfree(fences);
		return -ENOMEM;
	}
	*fencep = &array->base;
	return 0;
}

/*
 * dma_resv_copy_fences(dst, src)
 *
 *	Make dst's fences a copy of src's unsignalled ones (all usages),
 *	dropping dst's old fences.  Caller must hold dst's lock; src is
 *	read without its lock.  Returns 0 or -ENOMEM.
 */
int
dma_resv_copy_fences(struct dma_resv *dst, struct dma_resv *src)
{
	struct dma_resv_list *new = NULL, *old;
	struct dma_fence **fences;
	enum dma_resv_usage *usages;
	unsigned n, i;
	int ret;

	dma_resv_assert_held(dst);

	ret = snapshot(src, DMA_RESV_USAGE_BOOKKEEP, &n, &fences, &usages);
	if (ret)
		return ret;

	if (n != 0) {
		new = list_alloc(n);
		if (new == NULL) {
			for (i = 0; i < n; i++)
				dma_fence_put(fences[i]);
			ret = -ENOMEM;
			goto out;
		}
		for (i = 0; i < n; i++)
			new->table[i] = entry_pack(fences[i], usages[i]);
		new->num_fences = n;
	}

	old = dma_resv_list_locked(dst);
	list_publish(dst, new);
	if (old != NULL) {
		list_put_fences(old);
		list_defer_free(old);
	}

out:	kfree(fences);
	kfree(usages);
	return ret;
}

/*
 * dma_resv_test_signaled(obj, usage)
 *
 *	True if every fence of obj with usage at most `usage' has
 *	signalled.  Needs no lock.
 */
bool
dma_resv_test_signaled(struct dma_resv *obj, enum dma_resv_usage usage)
{
	struct dma_resv_iter cursor;
	struct dma_fence *fence;
	bool signaled = true;

	dma_resv_iter_begin(&cursor, obj, usage);
	dma_resv_for_each_fence_unlocked(&cursor, fence) {
		/* The iterator only yields unsignalled fences.  */
		signaled = false;
		break;
	}
	dma_resv_iter_end(&cursor);

	return signaled;
}

/*
 * dma_resv_wait_timeout(obj, usage, intr, timeout)
 *
 *	Wait for every fence of obj with usage at most `usage', for up to
 *	timeout ticks in total.  Needs no lock.  Returns the time left
 *	(> 0) on success -- 1 if timeout was 0 and all were signalled --,
 *	0 on timeout, or -ERESTARTSYS if intr and interrupted.
 */
long
dma_resv_wait_timeout(struct dma_resv *obj, enum dma_resv_usage usage,
    bool intr, unsigned long timeout)
{
	struct dma_resv_iter cursor;
	struct dma_fence *fence;
	long ret = timeout ? (long)MIN(timeout, (unsigned long)LONG_MAX) : 1;

	dma_resv_iter_begin(&cursor, obj, usage);
	dma_resv_for_each_fence_unlocked(&cursor, fence) {
		ret = dma_fence_wait_timeout(fence, intr, ret);
		if (ret <= 0)
			break;
	}
	dma_resv_iter_end(&cursor);

	return ret;
}

/*
 * dma_resv_describe(obj, seq)
 *
 *	Describe obj's fences for debugfs.  NetBSD has no debugfs, so
 *	there is nothing to write to.
 */
void
dma_resv_describe(struct dma_resv *obj, struct seq_file *seq)
{

	(void)obj;
	(void)seq;
}

/*
 * dma_resv_poll_init(rpoll)
 *
 *	Initialize reservation poll state.
 */
void
dma_resv_poll_init(struct dma_resv_poll *rpoll)
{

	mutex_init(&rpoll->rp_lock, MUTEX_DEFAULT, IPL_VM);
	selinit(&rpoll->rp_selq);
	rpoll->rp_claimed = 0;
}

/*
 * dma_resv_poll_fini(rpoll)
 *
 *	Release any resource associated with reservation poll state.
 */
void
dma_resv_poll_fini(struct dma_resv_poll *rpoll)
{

	KASSERT(rpoll->rp_claimed == 0);
	seldestroy(&rpoll->rp_selq);
	mutex_destroy(&rpoll->rp_lock);
}

/*
 * dma_resv_poll_cb(fence, fcb)
 *
 *	Callback to notify a reservation poll that a fence has
 *	completed.  Notify any waiters and allow the next poller to
 *	claim the callback.  Waiters for other events may be woken
 *	spuriously; they will poll again.
 */
static void
dma_resv_poll_cb(struct dma_fence *fence, struct dma_fence_cb *fcb)
{
	struct dma_resv_poll *rpoll = container_of(fcb,
	    struct dma_resv_poll, rp_fcb);

	mutex_enter(&rpoll->rp_lock);
	selnotify(&rpoll->rp_selq, 0, NOTE_SUBMIT);
	rpoll->rp_claimed = 0;
	mutex_exit(&rpoll->rp_lock);
}

/*
 * First unsignalled fence of obj with usage at most `usage', with a
 * reference, or NULL if there is none.
 */
static struct dma_fence *
first_unsignaled(struct dma_resv *obj, enum dma_resv_usage usage)
{
	struct dma_resv_iter cursor;
	struct dma_fence *fence;

	dma_resv_iter_begin(&cursor, obj, usage);
	fence = dma_resv_iter_first_unlocked(&cursor);
	cursor.fence = NULL;	/* keep the reference for the caller */
	dma_resv_iter_end(&cursor);

	return fence;
}

/*
 * dma_resv_do_poll(obj, events, rpoll)
 *
 *	Poll for reservation object events using the reservation poll
 *	state in rpoll:
 *
 *	- POLLIN	ready to read: writers' fences (WRITE) are done
 *	- POLLOUT	ready to write: all readers' and writers' fences
 *			(READ) are done
 *
 *	Return the subset of events in events that are ready.  If none
 *	is ready, arrange to be notified with selnotify when one might
 *	be: a single fence callback per rpoll is shared by all pollers;
 *	whoever claims it installs it on an unsignalled fence.
 */
int
dma_resv_do_poll(struct dma_resv *obj, int events,
    struct dma_resv_poll *rpoll)
{
	struct dma_fence *fence = NULL;
	int revents;
	bool recorded = false;	/* curlwp is on the selq */
	bool claimed = false;	/* we claimed the callback */
	bool callback = false;	/* we requested a callback */

	events &= POLLIN|POLLOUT;
	if (events == 0)
		return 0;

top:	KASSERT(fence == NULL);
	revents = 0;
	if (events & POLLIN) {
		fence = first_unsignaled(obj, DMA_RESV_USAGE_WRITE);
		if (fence == NULL)
			revents |= POLLIN;
	}
	if (events & POLLOUT) {
		struct dma_fence *f = first_unsignaled(obj,
		    DMA_RESV_USAGE_READ);

		if (f == NULL)
			revents |= POLLOUT;
		else if (fence == NULL)
			fence = f;
		else
			dma_fence_put(f);
	}

	if (revents != 0 || fence == NULL) {
		/* Something is ready; no need to wait.  */
		dma_fence_put(fence);
		fence = NULL;
		goto out;
	}

	/* Nothing ready.  Put ourselves on the selq, then look again.  */
	if (!recorded) {
		dma_fence_put(fence);
		fence = NULL;
		mutex_enter(&rpoll->rp_lock);
		selrecord(curlwp, &rpoll->rp_selq);
		if (!rpoll->rp_claimed)
			claimed = rpoll->rp_claimed = true;
		mutex_exit(&rpoll->rp_lock);
		recorded = true;
		goto top;
	}

	/*
	 * If someone else holds the callback, they will notify us.
	 * Otherwise request it on this fence; if the fence signalled
	 * meanwhile, look again.
	 */
	if (claimed && !callback) {
		if (dma_fence_add_callback(fence, &rpoll->rp_fcb,
			dma_resv_poll_cb) == 0) {
			callback = true;
		} else {
			dma_fence_put(fence);
			fence = NULL;
			goto top;
		}
	}
	dma_fence_put(fence);
	fence = NULL;

out:	if (claimed && !callback) {
		/*
		 * We claimed the callback but did not install it, because
		 * something became ready.  Release it, waking other
		 * pollers so one of them can claim it.
		 */
		dma_resv_poll_cb(NULL, &rpoll->rp_fcb);
	}
	return revents;
}

/*
 * dma_resv_kqfilter(obj, kn, rpoll)
 *
 *	Kqueue filter for reservation objects.  Currently not
 *	implemented because the logic to implement it is nontrivial,
 *	and userland will presumably never use it, so it would be
 *	dangerous to add never-tested complex code paths to the kernel.
 */
int
dma_resv_kqfilter(struct dma_resv *obj, struct knote *kn,
    struct dma_resv_poll *rpoll)
{

	return EINVAL;
}
