/*	$NetBSD: linux_dma_fence_array.c,v 1.4 2021/12/19 12:39:56 riastradh Exp $	*/

/*-
 * Copyright (c) 2021 The NetBSD Foundation, Inc.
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
__KERNEL_RCSID(0, "$NetBSD: linux_dma_fence_array.c,v 1.4 2021/12/19 12:39:56 riastradh Exp $");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/systm.h>

#include <linux/dma-fence-array.h>
#include <linux/slab.h>

/*
 * A fence array holds references to its member fences and one pending
 * count.  Signalling is enabled lazily: enable_signaling registers a
 * callback on each member, each holding a reference to the array.  A
 * member that signals decrements the count; whoever takes it to zero
 * signals the array -- from a softint (irq_work) when it is a member
 * callback, since that runs under the member's lock and signalling
 * takes the array's.  The count is atomic because member callbacks run
 * under their own fences' locks, not the array's.
 *
 * The first member error is kept and becomes the array's error.  It is
 * passed on under the array's lock by whichever path signals the array
 * first: the softint, enable_signaling, or the signaled callback (which
 * dma_fence_is_signaled may call before the softint has run).
 */

static const char *
dma_fence_array_driver_name(struct dma_fence *fence)
{

	return "dma_fence_array";
}

static const char *
dma_fence_array_timeline_name(struct dma_fence *fence)
{

	return "unbound";
}

static void
record_error(struct dma_fence_array *array, int error)
{

	if (error)
		(void)atomic_cas_uint((volatile unsigned *)&array->error, 0,
		    (unsigned)error);
}

/*
 * All members have signalled: give the array the first member error.
 * Caller holds the array's lock and it has not signalled yet.
 */
static void
pass_error_locked(struct dma_fence_array *array)
{
	int error;

	membar_acquire();	/* pairs with the release before the count */
	error = atomic_load_relaxed(&array->error);
	if (error != 0 && array->base.error == 0)
		dma_fence_set_error(&array->base, error);
}

/* Softint: the last member signalled; signal the array.  */
static void
dma_fence_array_work(struct irq_work *work)
{
	struct dma_fence_array *array = container_of(work,
	    struct dma_fence_array, work);
	spinlock_t *lock = dma_fence_spinlock(&array->base);

	spin_lock(lock);
	if (!dma_fence_test_signaled_flag(&array->base)) {
		pass_error_locked(array);
		dma_fence_signal_locked(&array->base);
	}
	spin_unlock(lock);
	dma_fence_put(&array->base);
}

/* A member signalled.  Runs under the member's lock.  */
static void
dma_fence_array_cb_func(struct dma_fence *fence, struct dma_fence_cb *cb)
{
	struct dma_fence_array_cb *acb = container_of(cb,
	    struct dma_fence_array_cb, cb);
	struct dma_fence_array *array = acb->array;

	record_error(array, fence->error);
	membar_release();
	if (atomic_dec_and_test(&array->num_pending)) {
		/* The work inherits this callback's reference.  */
		irq_work_queue(&array->work);
	} else {
		dma_fence_put(&array->base);
	}
}

/*
 * Called with the array's lock held.  Returns false if every member
 * has already signalled, in which case the caller signals the array.
 */
static bool
dma_fence_array_enable_signaling(struct dma_fence *fence)
{
	struct dma_fence_array *array = to_dma_fence_array(fence);
	unsigned i;

	for (i = 0; i < array->num_fences; i++) {
		struct dma_fence_array_cb *acb = &array->callbacks[i];

		acb->array = array;
		dma_fence_get(&array->base);
		if (dma_fence_add_callback(array->fences[i], &acb->cb,
			dma_fence_array_cb_func) == 0)
			continue;

		/* Already signalled: count it here.  */
		record_error(array, array->fences[i]->error);
		dma_fence_put(&array->base);
		membar_release();
		if (atomic_dec_and_test(&array->num_pending)) {
			pass_error_locked(array);
			return false;
		}
	}
	return true;
}

/*
 * Called with the array's lock held, before it has signalled.  Until
 * signalling is enabled there are no member callbacks counting down,
 * so ask the members themselves.
 */
static bool
dma_fence_array_signaled(struct dma_fence *fence)
{
	struct dma_fence_array *array = to_dma_fence_array(fence);
	unsigned i;

	if (atomic_read(&array->num_pending) > 0) {
		if (test_bit(DMA_FENCE_FLAG_ENABLE_SIGNAL_BIT, &fence->flags))
			return false;
		for (i = 0; i < array->num_fences; i++) {
			if (!dma_fence_is_signaled(array->fences[i]))
				return false;
		}
		for (i = 0; i < array->num_fences; i++)
			record_error(array, array->fences[i]->error);
	}
	pass_error_locked(array);
	return true;
}

static void
dma_fence_array_release(struct dma_fence *fence)
{
	struct dma_fence_array *array = to_dma_fence_array(fence);
	unsigned i;

	for (i = 0; i < array->num_fences; i++)
		dma_fence_put(array->fences[i]);
	kfree(array->fences);
	dma_fence_free(fence);
}

const struct dma_fence_ops dma_fence_array_ops = {
	.get_driver_name = dma_fence_array_driver_name,
	.get_timeline_name = dma_fence_array_timeline_name,
	.enable_signaling = dma_fence_array_enable_signaling,
	.signaled = dma_fence_array_signaled,
	.release = dma_fence_array_release,
};

/*
 * dma_fence_array_alloc(num_fences)
 *
 *	Allocate an array with room for num_fences members, to be set
 *	up with dma_fence_array_init.  Returns NULL if out of memory.
 */
struct dma_fence_array *
dma_fence_array_alloc(int num_fences)
{
	struct dma_fence_array *array;

	KASSERT(num_fences >= 0);
	return kzalloc(struct_size(array, callbacks, num_fences), GFP_KERNEL);
}

/*
 * dma_fence_array_init(array, num_fences, fences, context, seqno)
 *
 *	Set up an array allocated with dma_fence_array_alloc.  It takes
 *	over fences[] (kmalloc'd) and the references in it, and signals
 *	once all of them have.  Cannot fail, so usable where allocation
 *	is not allowed.
 */
void
dma_fence_array_init(struct dma_fence_array *array, int num_fences,
    struct dma_fence **fences, uint64_t context, unsigned seqno)
{

	KASSERT(num_fences >= 0);
	KASSERT(num_fences == 0 || fences != NULL);

	array->num_fences = num_fences;
	atomic_set(&array->num_pending, num_fences);
	array->fences = fences;
	array->error = 0;
	init_irq_work(&array->work, dma_fence_array_work);
	/* No external lock: the fence uses its own.  */
	dma_fence_init(&array->base, &dma_fence_array_ops, NULL, context,
	    seqno);
}

/*
 * dma_fence_array_create(num_fences, fences, context, seqno)
 *
 *	dma_fence_array_alloc and dma_fence_array_init in one.  Returns
 *	NULL if out of memory, in which case fences[] and its references
 *	still belong to the caller.
 */
struct dma_fence_array *
dma_fence_array_create(int num_fences, struct dma_fence **fences,
    uint64_t context, unsigned seqno)
{
	struct dma_fence_array *array;

	array = dma_fence_array_alloc(num_fences);
	if (array == NULL)
		return NULL;
	dma_fence_array_init(array, num_fences, fences, context, seqno);
	return array;
}

/*
 * dma_fence_match_context(fence, context)
 *
 *	True if fence, or every member if it is an array, belongs to
 *	context.
 */
bool
dma_fence_match_context(struct dma_fence *fence, uint64_t context)
{
	struct dma_fence_array *array = to_dma_fence_array(fence);
	unsigned i;

	if (array == NULL)
		return fence->context == context;
	for (i = 0; i < array->num_fences; i++) {
		if (array->fences[i]->context != context)
			return false;
	}
	return true;
}

/*
 * dma_fence_array_first(head), dma_fence_array_next(head, index)
 *
 *	Iteration for dma_fence_array_for_each: the members of head if
 *	it is an array, else head itself.  NULL at the end.
 */
struct dma_fence *
dma_fence_array_first(struct dma_fence *head)
{
	struct dma_fence_array *array;

	if (head == NULL)
		return NULL;
	array = to_dma_fence_array(head);
	if (array == NULL)
		return head;
	return array->num_fences ? array->fences[0] : NULL;
}

struct dma_fence *
dma_fence_array_next(struct dma_fence *head, unsigned index)
{
	struct dma_fence_array *array = to_dma_fence_array(head);

	if (array == NULL || index >= array->num_fences)
		return NULL;
	return array->fences[index];
}
