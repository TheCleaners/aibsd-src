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

#ifndef	_LINUX_RBTREE_H_
#define	_LINUX_RBTREE_H_

/*
 * Linux's red-black tree API: intrusive nodes, caller-driven descent
 * (find the link, rb_link_node, then rb_insert_color), optional cached
 * leftmost node, and augmented trees (see <linux/rbtree_augmented.h>).
 * Implemented in linux_rbtree.c from the standard algorithm (CLRS);
 * no Linux code is used.
 *
 * Nodes are NetBSD's struct rb_node from <sys/rbtree.h>, which has the
 * same shape: rb_nodes[2] (rb_left/rb_right, which that header already
 * defines as macros) and a word for parent pointer and colour.  Here
 * that word holds the parent pointer with bit 0 set for black.  Linux
 * nodes are never handed to rb_tree(3) and vice versa.
 */

#include <sys/types.h>
#include <sys/null.h>
#include <sys/rbtree.h>
#include <sys/tree.h>		/* first, so its RB_ROOT() is replaced for good */
#include <sys/stdbool.h>

#include <linux/container_of.h>

struct rb_root {
	struct rb_node	*rb_node;
};

struct rb_root_cached {
	struct rb_root	rb_root;
	struct rb_node	*rb_leftmost;
};

#ifdef	RB_ROOT			/* <sys/tree.h> has an unrelated RB_ROOT(head) */
#undef	RB_ROOT
#endif
#define	RB_ROOT			((struct rb_root) { NULL })
#define	RB_ROOT_CACHED		((struct rb_root_cached) { { NULL }, NULL })

#define	rb_entry(ptr, type, member)	container_of(ptr, type, member)
#define	rb_entry_safe(ptr, type, member)				      \
	({								      \
		__typeof__(ptr) __rbe_ptr = (ptr);			      \
		__rbe_ptr ? rb_entry(__rbe_ptr, type, member) : NULL;	      \
	})

#define	__LINUX_RB_BLACK	((uintptr_t)1)
#define	__LINUX_RB_MASK		((uintptr_t)3)

static inline struct rb_node *
rb_parent(const struct rb_node *node)
{
	return (struct rb_node *)(node->rb_info & ~__LINUX_RB_MASK);
}

#define	RB_EMPTY_ROOT(root)	((root)->rb_node == NULL)
/* A node not in any tree points to itself (see RB_CLEAR_NODE).  */
#define	RB_EMPTY_NODE(node)	((node)->rb_info == (uintptr_t)(node))
#define	RB_CLEAR_NODE(node)	((node)->rb_info = (uintptr_t)(node))

/*
 * rb_link_node(node, parent, link)
 *
 *	Put node, as a red leaf under parent, into *link, which is
 *	parent's rb_left or rb_right (or the root pointer if parent is
 *	NULL).  Follow with rb_insert_color to rebalance.
 */
static inline void
rb_link_node(struct rb_node *node, struct rb_node *parent,
    struct rb_node **link)
{
	node->rb_info = (uintptr_t)parent;	/* red */
	node->rb_left = node->rb_right = NULL;
	*link = node;
}

#define	rb_insert_color		linux_rb_insert_color
#define	rb_erase		linux_rb_erase
#define	rb_first		linux_rb_first
#define	rb_last			linux_rb_last
#define	rb_next			linux_rb_next
#define	rb_prev			linux_rb_prev
#define	rb_replace_node		linux_rb_replace_node
#define	rb_first_postorder	linux_rb_first_postorder
#define	rb_next_postorder	linux_rb_next_postorder

void	rb_insert_color(struct rb_node *, struct rb_root *);
void	rb_erase(struct rb_node *, struct rb_root *);
struct rb_node *rb_first(const struct rb_root *);
struct rb_node *rb_last(const struct rb_root *);
struct rb_node *rb_next(const struct rb_node *);
struct rb_node *rb_prev(const struct rb_node *);
void	rb_replace_node(struct rb_node *, struct rb_node *, struct rb_root *);
struct rb_node *rb_first_postorder(const struct rb_root *);
struct rb_node *rb_next_postorder(const struct rb_node *);

/*
 * Iterate in post-order (children before parents), so each entry may
 * be freed in the body without rebalancing.
 */
#define	rbtree_postorder_for_each_entry_safe(pos, n, root, field)	      \
	for ((pos) = rb_entry_safe(rb_first_postorder(root),		      \
		__typeof__(*(pos)), field);				      \
	     (pos) != NULL &&						      \
		((n) = rb_entry_safe(rb_next_postorder(&(pos)->field),	      \
		    __typeof__(*(pos)), field), 1);			      \
	     (pos) = (n))

/* Cached-leftmost variants.  */

static inline struct rb_node *
rb_first_cached(const struct rb_root_cached *root)
{
	return root->rb_leftmost;
}

static inline void
rb_insert_color_cached(struct rb_node *node, struct rb_root_cached *root,
    bool leftmost)
{
	if (leftmost)
		root->rb_leftmost = node;
	rb_insert_color(node, &root->rb_root);
}

static inline void
rb_erase_cached(struct rb_node *node, struct rb_root_cached *root)
{
	if (root->rb_leftmost == node)
		root->rb_leftmost = rb_next(node);
	rb_erase(node, &root->rb_root);
}

static inline void
rb_replace_node_cached(struct rb_node *victim, struct rb_node *new,
    struct rb_root_cached *root)
{
	if (root->rb_leftmost == victim)
		root->rb_leftmost = new;
	rb_replace_node(victim, new, &root->rb_root);
}

/*
 * Ordered insertion and lookup with a caller-supplied ordering.
 * less(a, b): a sorts before b.  cmp(key, node): <0, 0, >0.
 */

static inline void
rb_add(struct rb_node *node, struct rb_root *tree,
    bool (*less)(struct rb_node *, const struct rb_node *))
{
	struct rb_node **link = &tree->rb_node, *parent = NULL;

	while (*link != NULL) {
		parent = *link;
		link = less(node, parent) ? &parent->rb_left :
		    &parent->rb_right;
	}
	rb_link_node(node, parent, link);
	rb_insert_color(node, tree);
}

/* Returns node if it became the leftmost, else NULL.  */
static inline struct rb_node *
rb_add_cached(struct rb_node *node, struct rb_root_cached *tree,
    bool (*less)(struct rb_node *, const struct rb_node *))
{
	struct rb_node **link = &tree->rb_root.rb_node, *parent = NULL;
	bool leftmost = true;

	while (*link != NULL) {
		parent = *link;
		if (less(node, parent)) {
			link = &parent->rb_left;
		} else {
			link = &parent->rb_right;
			leftmost = false;
		}
	}
	rb_link_node(node, parent, link);
	rb_insert_color_cached(node, tree, leftmost);
	return leftmost ? node : NULL;
}

static inline struct rb_node *
rb_find(const void *key, const struct rb_root *tree,
    int (*cmp)(const void *, const struct rb_node *))
{
	struct rb_node *node = tree->rb_node;

	while (node != NULL) {
		int c = cmp(key, node);

		if (c < 0)
			node = node->rb_left;
		else if (c > 0)
			node = node->rb_right;
		else
			return node;
	}
	return NULL;
}

/* Leftmost node equal to key, or NULL.  */
static inline struct rb_node *
rb_find_first(const void *key, const struct rb_root *tree,
    int (*cmp)(const void *, const struct rb_node *))
{
	struct rb_node *node = tree->rb_node, *match = NULL;

	while (node != NULL) {
		int c = cmp(key, node);

		if (c <= 0) {
			if (c == 0)
				match = node;
			node = node->rb_left;
		} else {
			node = node->rb_right;
		}
	}
	return match;
}

/* Insert node unless an equal one exists; return that one, or NULL.  */
static inline struct rb_node *
rb_find_add(struct rb_node *node, struct rb_root *tree,
    int (*cmp)(struct rb_node *, const struct rb_node *))
{
	struct rb_node **link = &tree->rb_node, *parent = NULL;

	while (*link != NULL) {
		int c;

		parent = *link;
		c = cmp(node, parent);
		if (c < 0)
			link = &parent->rb_left;
		else if (c > 0)
			link = &parent->rb_right;
		else
			return parent;
	}
	rb_link_node(node, parent, link);
	rb_insert_color(node, tree);
	return NULL;
}

#endif	/* _LINUX_RBTREE_H_ */
