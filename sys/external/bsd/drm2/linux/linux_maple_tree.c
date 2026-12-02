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
 * Linux's maple tree as a range map on a NetBSD red-black tree: see
 * <linux/maple_tree.h> for the interface and its semantics.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/kmem.h>
#include <sys/rbtree.h>

#include <linux/errno.h>
#include <linux/maple_tree.h>

struct mt_node {
	struct rb_node	mn_rb;
	unsigned long	mn_index;
	unsigned long	mn_last;
	void		*mn_entry;
};

static int
mt_compare_nodes(void *ctx, const void *va, const void *vb)
{
	const struct mt_node *a = va, *b = vb;

	if (a->mn_index < b->mn_index)
		return -1;
	if (a->mn_index > b->mn_index)
		return +1;
	return 0;
}

/* Key: an index.  Orders nodes by their start only.  */
static int
mt_compare_key(void *ctx, const void *vn, const void *vk)
{
	const struct mt_node *n = vn;
	const unsigned long k = *(const unsigned long *)vk;

	if (n->mn_index < k)
		return -1;
	if (n->mn_index > k)
		return +1;
	return 0;
}

static const rb_tree_ops_t mt_rb_ops = {
	.rbto_compare_nodes = mt_compare_nodes,
	.rbto_compare_key = mt_compare_key,
	.rbto_node_offset = offsetof(struct mt_node, mn_rb),
};

void
mt_init_flags(struct maple_tree *mt, unsigned int flags)
{

	spin_lock_init(&mt->ma_lock);
	mt->ma_flags = flags;
	mt->ma_external_lock = NULL;
	rb_tree_init(&mt->ma_tree, &mt_rb_ops);
	mt->ma_count = 0;
}

void
mt_init(struct maple_tree *mt)
{

	mt_init_flags(mt, 0);
}

/* Frees the nodes, not the entries (as Linux).  */
void
__mt_destroy(struct maple_tree *mt)
{
	struct mt_node *n;

	while ((n = RB_TREE_MIN(&mt->ma_tree)) != NULL) {
		rb_tree_remove_node(&mt->ma_tree, n);
		kmem_free(n, sizeof(*n));
	}
	mt->ma_count = 0;
}

bool
mtree_empty(const struct maple_tree *mt)
{

	return mt->ma_count == 0;
}

/* The node whose range holds index, or NULL.  */
static struct mt_node *
mt_lookup(struct maple_tree *mt, unsigned long index)
{
	struct mt_node *n;

	n = rb_tree_find_node_leq(&mt->ma_tree, &index);
	if (n == NULL || n->mn_last < index)
		return NULL;
	return n;
}

void *
mtree_load(struct maple_tree *mt, unsigned long index)
{
	struct mt_node *n = mt_lookup(mt, index);

	return n != NULL ? n->mn_entry : NULL;
}

void *
mas_walk(struct ma_state *mas)
{
	struct maple_tree *mt = mas->tree;
	struct mt_node *prev, *next;
	unsigned long index = mas->index;

	prev = rb_tree_find_node_leq(&mt->ma_tree, &index);
	if (prev != NULL && index <= prev->mn_last) {
		mas->index = prev->mn_index;
		mas->last = prev->mn_last;
		return prev->mn_entry;
	}
	/* The gap: after prev (or from 0), up to before the next node.  */
	next = prev != NULL ? RB_TREE_NEXT(&mt->ma_tree, prev) :
	    RB_TREE_MIN(&mt->ma_tree);
	mas->index = prev != NULL ? prev->mn_last + 1 : 0;
	mas->last = next != NULL ? next->mn_index - 1 : ULONG_MAX;
	return NULL;
}

/*
 * Map [mas->index, mas->last] to entry (NULL: unmap it), first trimming
 * or splitting what overlaps.  Needs at most two new nodes: allocate
 * them before changing anything.
 */
int
mas_store_gfp(struct ma_state *mas, void *entry, gfp_t gfp)
{
	struct maple_tree *mt = mas->tree;
	const unsigned long first = mas->index, last = mas->last;
	const km_flag_t kmf = (gfp & __GFP_WAIT) ? KM_SLEEP : KM_NOSLEEP;
	struct mt_node *n, *next, *new = NULL, *split = NULL;

	KASSERT(first <= last);
	if (entry != NULL && (new = kmem_alloc(sizeof(*new), kmf)) == NULL)
		return -ENOMEM;
	if ((split = kmem_alloc(sizeof(*split), kmf)) == NULL) {
		if (new != NULL)
			kmem_free(new, sizeof(*new));
		return -ENOMEM;
	}

	/* Start at the node holding first, if any, else the next one.  */
	n = rb_tree_find_node_leq(&mt->ma_tree, &first);
	if (n == NULL || n->mn_last < first)
		n = rb_tree_find_node_geq(&mt->ma_tree, &first);
	for (; n != NULL && n->mn_index <= last; n = next) {
		next = RB_TREE_NEXT(&mt->ma_tree, n);
		if (n->mn_index < first && n->mn_last > last) {
			/* Covers both ends: keep [index, first-1] and
			 * [last+1, end] as two nodes.  */
			split->mn_index = last + 1;
			split->mn_last = n->mn_last;
			split->mn_entry = n->mn_entry;
			n->mn_last = first - 1;
			rb_tree_insert_node(&mt->ma_tree, split);
			mt->ma_count++;
			split = NULL;
			break;
		} else if (n->mn_index < first) {
			n->mn_last = first - 1;		/* keep the front */
		} else if (n->mn_last > last) {
			/* Keep the back; its key changes: reinsert.  */
			rb_tree_remove_node(&mt->ma_tree, n);
			n->mn_index = last + 1;
			rb_tree_insert_node(&mt->ma_tree, n);
			break;
		} else {
			rb_tree_remove_node(&mt->ma_tree, n);
			kmem_free(n, sizeof(*n));
			mt->ma_count--;
		}
	}

	if (new != NULL) {
		new->mn_index = first;
		new->mn_last = last;
		new->mn_entry = entry;
		rb_tree_insert_node(&mt->ma_tree, new);
		mt->ma_count++;
	}
	if (split != NULL)
		kmem_free(split, sizeof(*split));
	return 0;
}

void *
mas_erase(struct ma_state *mas)
{
	struct maple_tree *mt = mas->tree;
	struct mt_node *n;
	void *entry;

	if ((n = mt_lookup(mt, mas->index)) == NULL)
		return NULL;
	mas->index = n->mn_index;
	mas->last = n->mn_last;
	entry = n->mn_entry;
	rb_tree_remove_node(&mt->ma_tree, n);
	kmem_free(n, sizeof(*n));
	mt->ma_count--;
	return entry;
}

void *
mas_find(struct ma_state *mas, unsigned long max)
{
	struct maple_tree *mt = mas->tree;
	struct mt_node *n;
	unsigned long from;

	if (mas->done)
		return NULL;
	if (!mas->started) {
		/* First call: an entry holding index counts too.  */
		from = mas->index;
		if ((n = mt_lookup(mt, from)) == NULL)
			n = rb_tree_find_node_geq(&mt->ma_tree, &from);
	} else {
		if (mas->last == ULONG_MAX) {
			mas->done = true;
			return NULL;
		}
		from = mas->last + 1;
		n = rb_tree_find_node_geq(&mt->ma_tree, &from);
	}
	mas->started = true;
	if (n == NULL || n->mn_index > max) {
		mas->done = true;
		return NULL;
	}
	mas->index = n->mn_index;
	mas->last = n->mn_last;
	return n->mn_entry;
}
