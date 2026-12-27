/*	$NetBSD: linux_xa.c,v 1.4 2024/05/22 15:59:25 riastradh Exp $	*/

/*-
 * Copyright (c) 2021 The NetBSD Foundation, Inc.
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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_xa.c,v 1.4 2024/05/22 15:59:25 riastradh Exp $");

/*
 * This is a lame-o implementation of the Linux xarray data type, which
 * implements a map from 64-bit integers to pointers.  The operations
 * it supports are designed to be implemented by a radix tree, but
 * NetBSD's radixtree(9) doesn't quite support them all, and it's a bit
 * of work to implement them, so this just uses a red/black tree
 * instead at the cost of some performance in certain types of lookups
 * (and negative-lookups -- finding a free key).
 */

#include <sys/param.h>
#include <sys/types.h>

#include <sys/cpu.h>
#include <sys/pool.h>
#include <sys/rbtree.h>

#include <linux/xarray.h>

struct node {
	struct rb_node	n_rb;
	uint64_t	n_key;
	void		*n_datum;
};

static int
compare_nodes(void *cookie, const void *va, const void *vb)
{
	const struct node *a = va, *b = vb;

	if (a->n_key < b->n_key)
		return -1;
	if (a->n_key > b->n_key)
		return +1;
	return 0;
}

static int
compare_node_key(void *cookie, const void *vn, const void *vk)
{
	const struct node *n = vn;
	const uint64_t *k = vk;

	if (n->n_key < *k)
		return -1;
	if (n->n_key > *k)
		return +1;
	return 0;
}

static const rb_tree_ops_t xa_rb_ops = {
	.rbto_compare_nodes = compare_nodes,
	.rbto_compare_key = compare_node_key,
	.rbto_node_offset = offsetof(struct node, n_rb),
};

const struct xa_limit xa_limit_32b = { .min = 0, .max = UINT32_MAX };

/*
 * Take xa_lock unless the current thread holds it already (see
 * <linux/xarray.h>).  Returns whether we took it, for xa_exit.
 */
static bool
xa_enter(struct xarray *xa)
{

	if (xa->xa_owner == curlwp)
		return false;
	xa_lock(xa);
	return true;
}

static void
xa_exit(struct xarray *xa, bool took)
{

	if (took)
		xa_unlock(xa);
}

/*
 * Nodes come from a pool cache at IPL_VM: Linux lets an array made with
 * XA_FLAGS_LOCK_IRQ change in interrupt context (amdgpu frees a PASID
 * from a fence callback in its interrupt handler), where kmem(9) may
 * not be used.
 */
static pool_cache_t	xa_node_cache;

void
linux_xa_init(void)
{

	xa_node_cache = pool_cache_init(sizeof(struct node), 0, 0, 0,
	    "linuxxa", NULL, IPL_VM, NULL, NULL, NULL);
}

void
linux_xa_fini(void)
{

	pool_cache_destroy(xa_node_cache);
	xa_node_cache = NULL;
}

/*
 * May we sleep to allocate?  Never while the caller holds xa_lock, nor
 * in interrupt context.  (PR_ZERO would not clear an object from the
 * per-CPU cache, hence the memset.)
 */
static struct node *
xa_node_alloc(struct xarray *xa, gfp_t gfp)
{
	struct node *n;
	int flags;

	if (xa->xa_owner == curlwp || cpu_intr_p() || cpu_softintr_p() ||
	    !(gfp & __GFP_WAIT))
		flags = PR_NOWAIT;
	else
		flags = PR_WAITOK;
	n = pool_cache_get(xa_node_cache, flags);
	if (n != NULL)
		memset(n, 0, sizeof(*n));
	return n;
}

static void
xa_node_free(struct node *n)
{

	pool_cache_put(xa_node_cache, n);
}

void
xa_init_flags(struct xarray *xa, gfp_t gfp)
{

	/*
	 * Nobody destroys the lock: Linux has no call for the end of an
	 * array's life (see xa_destroy), so LOCKDEBUG must not know it.
	 */
	mutex_init(&xa->xa_lock, MUTEX_NODEBUG, IPL_VM);
	xa->xa_owner = NULL;
	rb_tree_init(&xa->xa_tree, &xa_rb_ops);
	xa->xa_gfp = gfp;
}

void
xa_init_static(struct xarray *xa)
{

	/* DEFINE_XARRAY_FLAGS put the flags there.  */
	xa_init_flags(xa, xa->xa_gfp);
}

void
xa_fini_static(struct xarray *xa)
{

	xa_destroy(xa);
}

bool
xa_empty(struct xarray *xa)
{
	bool took, empty;

	took = xa_enter(xa);
	empty = RB_TREE_MIN(&xa->xa_tree) == NULL;
	xa_exit(xa, took);

	return empty;
}

/*
 * Drop every entry.  As on Linux the array is empty afterwards, not
 * gone: callers go on using it (i915 empties its table of contexts so
 * whenever it starts the GuC).
 */
void
xa_destroy(struct xarray *xa)
{
	struct node *n;
	bool took;

	took = xa_enter(xa);
	while ((n = RB_TREE_MIN(&xa->xa_tree)) != NULL) {
		rb_tree_remove_node(&xa->xa_tree, n);
		xa_node_free(n);
	}
	xa_exit(xa, took);
}

void *
xa_load(struct xarray *xa, unsigned long key)
{
	const uint64_t key64 = key;
	struct node *n;

	bool took;

	took = xa_enter(xa);
	n = rb_tree_find_node(&xa->xa_tree, &key64);
	xa_exit(xa, took);

	return n ? n->n_datum : NULL;
}

/*
 * Store datum at key, NULL reserving the index; the previous entry, or
 * NULL if there was none.
 */
static void *
xa_store_node(struct xarray *xa, unsigned long key, void *datum, gfp_t gfp)
{
	struct node *n, *collision, *recollision;
	bool took;

	KASSERT(((uintptr_t)datum & 0x3) == 0);

	n = xa_node_alloc(xa, gfp);
	if (n == NULL)
		return XA_ERROR(-ENOMEM);
	n->n_key = key;
	n->n_datum = datum;

	took = xa_enter(xa);
	collision = rb_tree_insert_node(&xa->xa_tree, n);
	if (collision != n) {
		/* Key taken: replace the existing node with ours.  */
		rb_tree_remove_node(&xa->xa_tree, collision);
		recollision = rb_tree_insert_node(&xa->xa_tree, n);
		KASSERT(recollision == n);
	}
	xa_exit(xa, took);

	if (collision != n) {
		datum = collision->n_datum;
		xa_node_free(collision);
		return datum;
	}
	return NULL;
}

/*
 * Linux: storing NULL erases the entry, except in an allocating array,
 * where the index stays reserved.
 */
void *
xa_store(struct xarray *xa, unsigned long key, void *datum, gfp_t gfp)
{

	if (datum == NULL && !(xa->xa_gfp & XA_FLAGS_ALLOC))
		return xa_erase(xa, key);
	return xa_store_node(xa, key, datum, gfp);
}

int
xa_alloc(struct xarray *xa, uint32_t *idp, void *datum, struct xa_limit limit,
    gfp_t gfp)
{
	uint64_t key64 = limit.min;
	struct node *n, *n1, *collision __diagused;
	bool took;
	int error;

	if ((xa->xa_gfp & XA_FLAGS_ALLOC1) == XA_FLAGS_ALLOC1 &&
	    limit.min == 0)
		key64 = limit.min = 1;
	KASSERTMSG(limit.min <= limit.max, "min=%"PRIu32" max=%"PRIu32,
	    limit.min, limit.max);

	n = xa_node_alloc(xa, gfp);
	if (n == NULL)
		return -ENOMEM;
	n->n_datum = datum;

	took = xa_enter(xa);
	while ((n1 = rb_tree_find_node_geq(&xa->xa_tree, &key64)) != NULL &&
	    n1->n_key == key64) {
		if (key64 == limit.max) {
			error = -EBUSY;
			goto out;
		}
		KASSERT(key64 < UINT32_MAX);
		key64++;
	}
	/* Found a hole -- insert in it.  */
	KASSERT(n1 == NULL || n1->n_key > key64);
	n->n_key = key64;
	collision = rb_tree_insert_node(&xa->xa_tree, n);
	KASSERT(collision == n);
	error = 0;
out:	xa_exit(xa, took);

	if (error) {
		xa_node_free(n);
		return error;
	}
	*idp = key64;
	return 0;
}

void *
xa_find(struct xarray *xa, unsigned long *startp, unsigned long max,
    unsigned tagmask)
{
	uint64_t key64 = *startp;
	struct node *n = NULL;
	bool took;

	KASSERT(tagmask == -1);	/* not yet supported */

	/* The first entry at or after *startp; reserved indices are skipped.  */
	took = xa_enter(xa);
	n = rb_tree_find_node_geq(&xa->xa_tree, &key64);
	while (n != NULL && n->n_datum == NULL && n->n_key <= max)
		n = rb_tree_iterate(&xa->xa_tree, n, RB_DIR_RIGHT);
	xa_exit(xa, took);

	if (n == NULL || n->n_key > max)
		return NULL;

	*startp = n->n_key;
	return n->n_datum;
}

void *
xa_find_after(struct xarray *xa, unsigned long *startp, unsigned long max,
    unsigned tagmask)
{
	unsigned long start;
	void *found;

	/* max is inclusive; and never wrap around past ULONG_MAX.  */
	if (*startp >= max)
		return NULL;
	start = *startp + 1;
	found = xa_find(xa, &start, max, tagmask);
	if (found)
		*startp = start;
	return found;
}

void *
xa_erase(struct xarray *xa, unsigned long key)
{
	uint64_t key64 = key;
	struct node *n;
	void *datum = NULL;
	bool took;

	took = xa_enter(xa);
	n = rb_tree_find_node(&xa->xa_tree, &key64);
	if (n)
		rb_tree_remove_node(&xa->xa_tree, n);
	xa_exit(xa, took);

	if (n) {
		datum = n->n_datum;
		xa_node_free(n);
	}
	return datum;
}

int
xa_alloc_cyclic(struct xarray *xa, uint32_t *idp, void *datum,
    struct xa_limit limit, uint32_t *nextp, gfp_t gfp)
{
	struct xa_limit upper = limit;
	int error;

	if (*nextp > limit.min && *nextp <= limit.max) {
		upper.min = *nextp;
		error = xa_alloc(xa, idp, datum, upper, gfp);
		if (error != -EBUSY)
			goto out;
	}
	error = xa_alloc(xa, idp, datum, limit, gfp);
	if (error == 0 && *nextp > limit.min)
		error = 1;		/* wrapped */
out:	if (error >= 0)
		*nextp = *idp == limit.max ? limit.min : *idp + 1;
	return error;
}

void *
xa_cmpxchg(struct xarray *xa, unsigned long key, void *old, void *datum,
    gfp_t gfp)
{
	void *cur, *ret;
	bool took;

	took = xa_enter(xa);
	cur = xa_load(xa, key);
	ret = cur;
	if (cur == old) {
		if (datum == NULL)
			(void)xa_erase(xa, key);
		else {
			ret = xa_store(xa, key, datum, gfp);
			if (!xa_is_err(ret))
				ret = cur;
		}
	}
	xa_exit(xa, took);
	return ret;
}

int
xa_insert(struct xarray *xa, unsigned long key, void *datum, gfp_t gfp)
{
	uint64_t key64 = key;
	void *ret;
	bool took;
	int error = 0;

	/* Linux: a reserved index is busy too; inserting NULL reserves.  */
	took = xa_enter(xa);
	if (rb_tree_find_node(&xa->xa_tree, &key64) != NULL) {
		error = -EBUSY;
	} else {
		ret = xa_store_node(xa, key, datum, gfp);
		if (xa_is_err(ret))
			error = xa_err(ret);
	}
	xa_exit(xa, took);
	return error;
}

unsigned
xa_extract(struct xarray *xa, void **dst, unsigned long start,
    unsigned long max, unsigned n, xa_mark_t filter)
{
	unsigned long index = start;
	unsigned i = 0;
	void *datum;
	bool took;

	KASSERT(filter == XA_PRESENT);
	took = xa_enter(xa);
	for (datum = xa_find(xa, &index, max, filter);
	     datum != NULL && i < n;
	     datum = xa_find_after(xa, &index, max, filter))
		dst[i++] = datum;
	xa_exit(xa, took);
	return i;
}

/* Only XA_FREE_MARK: the first index without an entry.  */
void *
xas_find_marked(struct xa_state *xas, unsigned long max, xa_mark_t mark)
{
	struct xarray *xa = xas->xa;
	unsigned long index = xas->xa_index;
	bool took;

	KASSERT(mark == XA_FREE_MARK);
	took = xa_enter(xa);
	while (index <= max && xa_load(xa, index) != NULL)
		index++;
	xa_exit(xa, took);
	xas->xa_index = index;
	return NULL;
}
