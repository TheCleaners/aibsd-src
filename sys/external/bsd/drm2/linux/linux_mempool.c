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
 * Memory pools: a reserve of preallocated elements for allocations that
 * must not fail.  See <linux/mempool.h>.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/mutex.h>

#include <linux/mempool.h>
#include <linux/slab.h>

struct linux_mempool {
	kmutex_t	mp_lock;
	size_t		mp_size;	/* element size */
	int		mp_min;		/* reserve size */
	int		mp_cur;		/* elements in the reserve */
	void		**mp_elements;
};

/* A pool of kmalloc'ed elements of size bytes, min_nr in reserve.  */
mempool_t *
mempool_create_kmalloc_pool(int min_nr, size_t size)
{
	mempool_t *pool;

	pool = kzalloc(sizeof(*pool), GFP_KERNEL);
	if (pool == NULL)
		return NULL;
	pool->mp_elements = kcalloc(MAX(min_nr, 1), sizeof(void *),
	    GFP_KERNEL);
	if (pool->mp_elements == NULL)
		goto fail;
	mutex_init(&pool->mp_lock, MUTEX_DEFAULT, IPL_VM);
	pool->mp_size = size;
	pool->mp_min = min_nr;
	while (pool->mp_cur < min_nr) {
		void *e = kmalloc(size, GFP_KERNEL);

		if (e == NULL) {
			mempool_destroy(pool);
			return NULL;
		}
		pool->mp_elements[pool->mp_cur++] = e;
	}
	return pool;

fail:	kfree(pool);
	return NULL;
}

void
mempool_destroy(mempool_t *pool)
{

	if (pool == NULL)
		return;
	while (pool->mp_cur > 0)
		kfree(pool->mp_elements[--pool->mp_cur]);
	mutex_destroy(&pool->mp_lock);
	kfree(pool->mp_elements);
	kfree(pool);
}

/* An element from the reserve, or NULL if it is empty.  */
void *
mempool_alloc_preallocated(mempool_t *pool)
{
	void *e = NULL;

	mutex_enter(&pool->mp_lock);
	if (pool->mp_cur > 0)
		e = pool->mp_elements[--pool->mp_cur];
	mutex_exit(&pool->mp_lock);
	return e;
}

/*
 * An element: from the allocator if it can give one without waiting
 * long, else from the reserve.  Unlike Linux, does not wait for an
 * element to be freed when both fail: returns NULL.
 */
void *
mempool_alloc(mempool_t *pool, gfp_t gfp)
{
	void *e;

	e = kmalloc(pool->mp_size, gfp | __GFP_NORETRY | __GFP_NOWARN);
	if (e != NULL)
		return e;
	return mempool_alloc_preallocated(pool);
}

/* Refill the reserve with e if it is short, else free e.  */
void
mempool_free(void *e, mempool_t *pool)
{

	if (e == NULL)
		return;
	mutex_enter(&pool->mp_lock);
	if (pool->mp_cur < pool->mp_min) {
		pool->mp_elements[pool->mp_cur++] = e;
		e = NULL;
	}
	mutex_exit(&pool->mp_lock);
	kfree(e);
}
