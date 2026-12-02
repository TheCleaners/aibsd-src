/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef	_LINUX_DMA_FENCE_UNWRAP_H_
#define	_LINUX_DMA_FENCE_UNWRAP_H_

#include <linux/dma-fence.h>
#include <linux/dma-fence-array.h>	/* unwrapping walks arrays */

/*
 * Iterating over the fences a fence stands for: a dma_fence_chain is
 * walked link by link, a dma_fence_array element by element, and any
 * other fence is itself.  The iterator holds a reference to the chain
 * link it is in, dropped as it moves on; leaving the loop early leaves
 * that reference held (cursor.chain), as on Linux.
 */
struct dma_fence_unwrap {
	struct dma_fence	*chain;		/* current link, referenced */
	struct dma_fence	*array;		/* its fence, if an array */
	unsigned		index;		/* in the array */
};

#define	dma_fence_unwrap_first		linux_dma_fence_unwrap_first
#define	dma_fence_unwrap_next		linux_dma_fence_unwrap_next
#define	dma_fence_dedup_array		linux_dma_fence_dedup_array

struct dma_fence *
	dma_fence_unwrap_first(struct dma_fence *, struct dma_fence_unwrap *);
struct dma_fence *
	dma_fence_unwrap_next(struct dma_fence_unwrap *);
int	dma_fence_dedup_array(struct dma_fence **, int);

#define	dma_fence_unwrap_for_each(FENCE, CURSOR, HEAD)			      \
	for ((FENCE) = dma_fence_unwrap_first((HEAD), (CURSOR));	      \
	     (FENCE) != NULL;						      \
	     (FENCE) = dma_fence_unwrap_next(CURSOR))

/*
 * dma_fence_unwrap_merge(f1, f2, ...)
 *
 *	Return a fence that signals once all the given fences have
 *	signalled, flattening any fence arrays/chains among them.
 *	Returns NULL on allocation failure.
 */
#define	dma_fence_unwrap_merge(...)					      \
	__dma_fence_unwrap_merge(						      \
	    sizeof((struct dma_fence *[]){ __VA_ARGS__ }) /		      \
		sizeof(struct dma_fence *),				      \
	    (struct dma_fence *[]){ __VA_ARGS__ })

#define	__dma_fence_unwrap_merge	linux___dma_fence_unwrap_merge

struct dma_fence *
	__dma_fence_unwrap_merge(unsigned, struct dma_fence **);

#endif	/* _LINUX_DMA_FENCE_UNWRAP_H_ */
