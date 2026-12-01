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

/*
 * Unwrapping fence containers (dma_fence_chain, dma_fence_array) into
 * the fences they stand for, and merging fences into one; see
 * <linux/dma-fence-unwrap.h>.  Written from Linux's documented
 * behaviour.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>

#include <linux/dma-fence.h>
#include <linux/dma-fence-array.h>
#include <linux/dma-fence-chain.h>
#include <linux/dma-fence-unwrap.h>
#include <linux/ktime.h>
#include <linux/slab.h>

/* The first fence of the current chain link: itself, or its array's.  */
static struct dma_fence *
unwrap_link(struct dma_fence_unwrap *cursor)
{

	cursor->array = dma_fence_chain_contained(cursor->chain);
	cursor->index = 0;
	return dma_fence_array_first(cursor->array);
}

struct dma_fence *
dma_fence_unwrap_first(struct dma_fence *head,
    struct dma_fence_unwrap *cursor)
{

	cursor->chain = dma_fence_get(head);
	return unwrap_link(cursor);
}

struct dma_fence *
dma_fence_unwrap_next(struct dma_fence_unwrap *cursor)
{
	struct dma_fence *f;

	f = dma_fence_array_next(cursor->array, ++cursor->index);
	if (f != NULL)
		return f;
	/* Next link; dma_fence_chain_walk drops this one's reference.  */
	cursor->chain = dma_fence_chain_walk(cursor->chain);
	return unwrap_link(cursor);
}

/*
 * Keep one fence per context -- the later one -- and drop the others'
 * references.  Returns the new count; the array is reordered.
 */
int
dma_fence_dedup_array(struct dma_fence **fences, int num)
{
	int i, j;

	if (num <= 1)
		return num;
	/* Insertion sort by context: the arrays are short.  */
	for (i = 1; i < num; i++) {
		struct dma_fence *f = fences[i];

		for (j = i; j > 0 && fences[j - 1]->context > f->context; j--)
			fences[j] = fences[j - 1];
		fences[j] = f;
	}
	for (i = 1, j = 0; i < num; i++) {
		if (fences[i]->context == fences[j]->context) {
			if (dma_fence_is_later(fences[i], fences[j])) {
				dma_fence_put(fences[j]);
				fences[j] = fences[i];
			} else
				dma_fence_put(fences[i]);
		} else
			fences[++j] = fences[i];
	}
	return j + 1;
}

/*
 * A fence that signals when all of fences[0..n) have, containers
 * flattened: NULL on allocation failure.  Fences already signalled are
 * left out; if none remain, a signalled stub carrying the latest
 * timestamp; if one remains, that fence.
 */
struct dma_fence *
__dma_fence_unwrap_merge(unsigned n, struct dma_fence **fences)
{
	struct dma_fence_unwrap cursor;
	struct dma_fence *f, **array, *result;
	struct dma_fence_array *fa;
	ktime_t timestamp = 0;
	unsigned i, count = 0, k = 0;

	for (i = 0; i < n; i++) {
		dma_fence_unwrap_for_each(f, &cursor, fences[i]) {
			if (!dma_fence_is_signaled(f)) {
				count++;
			} else {
				ktime_t t = dma_fence_timestamp(f);

				if (ktime_after(t, timestamp))
					timestamp = t;
			}
		}
	}
	if (count == 0)
		return dma_fence_allocate_private_stub(timestamp);

	array = kmalloc_array(count, sizeof(array[0]), GFP_KERNEL);
	if (array == NULL)
		return NULL;
	/* Fences only become signalled, so at most count remain.  */
	for (i = 0; i < n; i++) {
		dma_fence_unwrap_for_each(f, &cursor, fences[i]) {
			if (k < count && !dma_fence_is_signaled(f))
				array[k++] = dma_fence_get(f);
		}
	}
	if (k == 0) {
		kfree(array);
		return dma_fence_allocate_private_stub(ktime_get());
	}
	k = dma_fence_dedup_array(array, k);
	if (k == 1) {
		result = array[0];
		kfree(array);
		return result;
	}
	fa = dma_fence_array_create(k, array, dma_fence_context_alloc(1), 1);
	if (fa == NULL) {
		while (k-- > 0)
			dma_fence_put(array[k]);
		kfree(array);
		return NULL;
	}
	result = &fa->base;
	return result;		/* the array owns the fences now */
}
