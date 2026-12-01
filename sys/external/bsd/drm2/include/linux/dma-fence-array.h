/*	$NetBSD: dma-fence-array.h,v 1.6 2021/12/19 12:23:50 riastradh Exp $	*/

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

#ifndef	_LINUX_DMA_FENCE_ARRAY_H_
#define	_LINUX_DMA_FENCE_ARRAY_H_

/*
 * Fence arrays: one fence that signals once all of a set of fences
 * have, with the first error among them.  See linux_dma_fence_array.c.
 */

#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/stdbool.h>

#include <linux/atomic.h>
#include <linux/dma-fence.h>
#include <linux/irq_work.h>

#define	dma_fence_array_alloc		linux_dma_fence_array_alloc
#define	dma_fence_array_create		linux_dma_fence_array_create
#define	dma_fence_array_first		linux_dma_fence_array_first
#define	dma_fence_array_init		linux_dma_fence_array_init
#define	dma_fence_array_next		linux_dma_fence_array_next
#define	dma_fence_array_ops		linux_dma_fence_array_ops
#define	dma_fence_match_context		linux_dma_fence_match_context

struct dma_fence_array;

/* One per member fence: the callback registered on it.  */
struct dma_fence_array_cb {
	struct dma_fence_cb	cb;
	struct dma_fence_array	*array;
};

struct dma_fence_array {
	struct dma_fence		base;
	unsigned			num_fences;
	atomic_t			num_pending;
	struct dma_fence		**fences;
	struct irq_work			work;

	/* NetBSD: first error of a member, set once.  */
	int				error;

	struct dma_fence_array_cb	callbacks[];
};

extern const struct dma_fence_ops	dma_fence_array_ops;

struct dma_fence_array *
	dma_fence_array_alloc(int);
void	dma_fence_array_init(struct dma_fence_array *, int,
	    struct dma_fence **, uint64_t, unsigned);
struct dma_fence_array *
	dma_fence_array_create(int, struct dma_fence **, uint64_t, unsigned);
bool	dma_fence_match_context(struct dma_fence *, uint64_t);
struct dma_fence *
	dma_fence_array_first(struct dma_fence *);
struct dma_fence *
	dma_fence_array_next(struct dma_fence *, unsigned);

static inline bool
dma_fence_is_array(struct dma_fence *fence)
{

	return atomic_load_relaxed(&fence->ops) == &dma_fence_array_ops;
}

/* The array fence is part of, or NULL if it is not an array.  */
static inline struct dma_fence_array *
to_dma_fence_array(struct dma_fence *fence)
{

	if (fence == NULL || !dma_fence_is_array(fence))
		return NULL;
	return container_of(fence, struct dma_fence_array, base);
}

/*
 * Iterate over the member fences of head if it is an array, else over
 * head alone.  index counts the fences visited.
 */
#define	dma_fence_array_for_each(fence, index, head)			      \
	for ((index) = 0, (fence) = dma_fence_array_first(head);	      \
	     (fence) != NULL;						      \
	     ++(index), (fence) = dma_fence_array_next((head), (index)))

#endif	/* _LINUX_DMA_FENCE_ARRAY_H_ */
