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
 * Red-black trees with Linux's API; see <linux/rbtree.h> and
 * <linux/rbtree_augmented.h>.
 *
 * The algorithms are the textbook ones (Cormen, Leiserson, Rivest,
 * Stein, "Introduction to Algorithms", ch. 13), adapted to NULL leaves
 * by tracking the parent of the possibly-NULL node being fixed up.
 *
 * Invariants: the root and NULL leaves are black; a red node has no
 * red child; every root-to-leaf path has the same number of black
 * nodes.  So when a black node is deleted with a NULL replacement x,
 * x's sibling cannot be NULL, which lets the fixup tell which side x
 * is on even though x itself is NULL.
 *
 * Augmented trees: every structural change keeps the augmented values
 * right through the callbacks -- rotate on each rotation, copy and
 * propagate when erase moves or removes nodes -- before rebalancing,
 * since rotations rely on correct child values.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/interval_tree.h>
#include <linux/interval_tree_generic.h>
#include <linux/rbtree.h>
#include <linux/rbtree_augmented.h>

static inline bool
is_black(const struct rb_node *n)
{

	return n == NULL || (n->rb_info & __LINUX_RB_BLACK) != 0;
}

static inline bool
is_red(const struct rb_node *n)
{

	return !is_black(n);
}

static inline void
set_black(struct rb_node *n)
{

	n->rb_info |= __LINUX_RB_BLACK;
}

static inline void
set_red(struct rb_node *n)
{

	n->rb_info &= ~__LINUX_RB_BLACK;
}

static inline void
set_parent(struct rb_node *n, struct rb_node *p)
{

	n->rb_info = (uintptr_t)p | (n->rb_info & __LINUX_RB_MASK);
}

static inline void
set_parent_color(struct rb_node *n, struct rb_node *p, bool black)
{

	n->rb_info = (uintptr_t)p | (black ? __LINUX_RB_BLACK : 0);
}

/* Make parent (or the root, if parent is NULL) point to new not old.  */
static inline void
change_child(struct rb_node *old, struct rb_node *new, struct rb_node *parent,
    struct rb_root *root)
{

	if (parent == NULL)
		root->rb_node = new;
	else if (parent->rb_left == old)
		parent->rb_left = new;
	else
		parent->rb_right = new;
}

static void
dummy_propagate(struct rb_node *node, struct rb_node *stop)
{
}

static void
dummy_copy(struct rb_node *old, struct rb_node *new)
{
}

static void
dummy_rotate(struct rb_node *old, struct rb_node *new)
{
}

static const struct rb_augment_callbacks dummy_callbacks = {
	.propagate = dummy_propagate,
	.copy = dummy_copy,
	.rotate = dummy_rotate,
};

/*
 * Rotate x down to the left: its right child y takes its place, and x
 * becomes y's left child.  Colours are the caller's business.
 */
static void
rotate_left(struct rb_root *root, struct rb_node *x,
    const struct rb_augment_callbacks *aug)
{
	struct rb_node *y = x->rb_right, *p = rb_parent(x);

	x->rb_right = y->rb_left;
	if (y->rb_left != NULL)
		set_parent(y->rb_left, x);
	set_parent(y, p);
	change_child(x, y, p, root);
	y->rb_left = x;
	set_parent(x, y);
	aug->rotate(x, y);
}

/* Mirror image of rotate_left.  */
static void
rotate_right(struct rb_root *root, struct rb_node *x,
    const struct rb_augment_callbacks *aug)
{
	struct rb_node *y = x->rb_left, *p = rb_parent(x);

	x->rb_left = y->rb_right;
	if (y->rb_right != NULL)
		set_parent(y->rb_right, x);
	set_parent(y, p);
	change_child(x, y, p, root);
	y->rb_right = x;
	set_parent(x, y);
	aug->rotate(x, y);
}

/* Restore the invariants after linking the red leaf z.  */
static void
insert_fixup(struct rb_node *z, struct rb_root *root,
    const struct rb_augment_callbacks *aug)
{
	struct rb_node *p, *g, *u;

	while ((p = rb_parent(z)) != NULL && is_red(p)) {
		g = rb_parent(p);	/* p is red, so not the root */
		if (p == g->rb_left) {
			u = g->rb_right;
			if (is_red(u)) {
				set_black(p);
				set_black(u);
				set_red(g);
				z = g;
				continue;
			}
			if (z == p->rb_right) {
				z = p;
				rotate_left(root, z, aug);
				p = rb_parent(z);
			}
			set_black(p);
			set_red(g);
			rotate_right(root, g, aug);
		} else {
			u = g->rb_left;
			if (is_red(u)) {
				set_black(p);
				set_black(u);
				set_red(g);
				z = g;
				continue;
			}
			if (z == p->rb_left) {
				z = p;
				rotate_right(root, z, aug);
				p = rb_parent(z);
			}
			set_black(p);
			set_red(g);
			rotate_left(root, g, aug);
		}
	}
	set_black(root->rb_node);
}

/*
 * Restore the invariants after removing a black node whose place was
 * taken by x (possibly NULL), whose parent is xp: x carries an extra
 * black to push up or resolve.
 */
static void
erase_fixup(struct rb_node *x, struct rb_node *xp, struct rb_root *root,
    const struct rb_augment_callbacks *aug)
{
	struct rb_node *w;

	while (x != root->rb_node && is_black(x)) {
		KASSERT(xp != NULL);
		if (x == xp->rb_left) {
			w = xp->rb_right;	/* non-NULL; see top */
			if (is_red(w)) {
				set_black(w);
				set_red(xp);
				rotate_left(root, xp, aug);
				w = xp->rb_right;
			}
			if (is_black(w->rb_left) && is_black(w->rb_right)) {
				set_red(w);
				x = xp;
				xp = rb_parent(x);
				continue;
			}
			if (is_black(w->rb_right)) {
				set_black(w->rb_left);
				set_red(w);
				rotate_right(root, w, aug);
				w = xp->rb_right;
			}
			if (is_black(xp))
				set_black(w);
			else
				set_red(w);
			set_black(xp);
			set_black(w->rb_right);
			rotate_left(root, xp, aug);
		} else {
			w = xp->rb_left;
			if (is_red(w)) {
				set_black(w);
				set_red(xp);
				rotate_right(root, xp, aug);
				w = xp->rb_left;
			}
			if (is_black(w->rb_left) && is_black(w->rb_right)) {
				set_red(w);
				x = xp;
				xp = rb_parent(x);
				continue;
			}
			if (is_black(w->rb_left)) {
				set_black(w->rb_right);
				set_red(w);
				rotate_left(root, w, aug);
				w = xp->rb_left;
			}
			if (is_black(xp))
				set_black(w);
			else
				set_red(w);
			set_black(xp);
			set_black(w->rb_left);
			rotate_right(root, xp, aug);
		}
		x = root->rb_node;
		break;
	}
	if (x != NULL)
		set_black(x);
}

static void
erase(struct rb_node *z, struct rb_root *root,
    const struct rb_augment_callbacks *aug)
{
	struct rb_node *x, *xp, *y, *zp;
	bool removed_black;

	if (z->rb_left == NULL || z->rb_right == NULL) {
		/* At most one child: splice z out.  */
		x = z->rb_left != NULL ? z->rb_left : z->rb_right;
		xp = rb_parent(z);
		removed_black = is_black(z);
		change_child(z, x, xp, root);
		if (x != NULL)
			set_parent(x, xp);
		if (xp != NULL)
			aug->propagate(xp, NULL);
	} else {
		/* Two children: z's successor y takes z's place.  */
		y = z->rb_right;
		while (y->rb_left != NULL)
			y = y->rb_left;
		removed_black = is_black(y);
		x = y->rb_right;
		if (rb_parent(y) == z) {
			xp = y;
		} else {
			xp = rb_parent(y);
			xp->rb_left = x;	/* y was a left child */
			if (x != NULL)
				set_parent(x, xp);
			y->rb_right = z->rb_right;
			set_parent(y->rb_right, y);
		}
		zp = rb_parent(z);
		change_child(z, y, zp, root);
		y->rb_left = z->rb_left;
		set_parent(y->rb_left, y);
		set_parent_color(y, zp, is_black(z));
		/*
		 * y now heads z's old subtree but carries z's value, which
		 * still counts z.  Recompute below y (propagation may stop
		 * early there, harmlessly), then from y up: y's stale value
		 * must not be mistaken for an unchanged one.
		 */
		aug->copy(z, y);
		if (xp != y)
			aug->propagate(xp, y);
		aug->propagate(y, NULL);
	}

	if (removed_black)
		erase_fixup(x, xp, root, aug);
}

void
linux_rb_insert_color(struct rb_node *node, struct rb_root *root)
{

	insert_fixup(node, root, &dummy_callbacks);
}

void
linux_rb_insert_augmented(struct rb_node *node, struct rb_root *root,
    const struct rb_augment_callbacks *aug)
{

	insert_fixup(node, root, aug);
}

void
linux_rb_erase(struct rb_node *node, struct rb_root *root)
{

	erase(node, root, &dummy_callbacks);
}

void
linux_rb_erase_augmented(struct rb_node *node, struct rb_root *root,
    const struct rb_augment_callbacks *aug)
{

	erase(node, root, aug);
}

struct rb_node *
linux_rb_first(const struct rb_root *root)
{
	struct rb_node *n = root->rb_node;

	if (n == NULL)
		return NULL;
	while (n->rb_left != NULL)
		n = n->rb_left;
	return n;
}

struct rb_node *
linux_rb_last(const struct rb_root *root)
{
	struct rb_node *n = root->rb_node;

	if (n == NULL)
		return NULL;
	while (n->rb_right != NULL)
		n = n->rb_right;
	return n;
}

struct rb_node *
linux_rb_next(const struct rb_node *node)
{
	struct rb_node *n, *p;

	if (RB_EMPTY_NODE(node))
		return NULL;
	if (node->rb_right != NULL) {
		n = node->rb_right;
		while (n->rb_left != NULL)
			n = n->rb_left;
		return n;
	}
	/* Up until we arrive from a left child.  */
	n = __UNCONST(node);
	while ((p = rb_parent(n)) != NULL && n == p->rb_right)
		n = p;
	return p;
}

struct rb_node *
linux_rb_prev(const struct rb_node *node)
{
	struct rb_node *n, *p;

	if (RB_EMPTY_NODE(node))
		return NULL;
	if (node->rb_left != NULL) {
		n = node->rb_left;
		while (n->rb_right != NULL)
			n = n->rb_right;
		return n;
	}
	n = __UNCONST(node);
	while ((p = rb_parent(n)) != NULL && n == p->rb_left)
		n = p;
	return p;
}

/* Put new in victim's place, with its colour; victim leaves the tree.  */
void
linux_rb_replace_node(struct rb_node *victim, struct rb_node *new,
    struct rb_root *root)
{
	struct rb_node *p = rb_parent(victim);

	*new = *victim;
	if (victim->rb_left != NULL)
		set_parent(victim->rb_left, new);
	if (victim->rb_right != NULL)
		set_parent(victim->rb_right, new);
	change_child(victim, new, p, root);
}

static struct rb_node *
leftmost_leaf(struct rb_node *n)
{

	for (;;) {
		if (n->rb_left != NULL)
			n = n->rb_left;
		else if (n->rb_right != NULL)
			n = n->rb_right;
		else
			return n;
	}
}

struct rb_node *
linux_rb_first_postorder(const struct rb_root *root)
{

	return root->rb_node == NULL ? NULL : leftmost_leaf(root->rb_node);
}

struct rb_node *
linux_rb_next_postorder(const struct rb_node *node)
{
	struct rb_node *p;

	if (node == NULL)
		return NULL;
	p = rb_parent(node);
	/* After a left child comes its sibling subtree, then the parent.  */
	if (p != NULL && node == p->rb_left && p->rb_right != NULL)
		return leftmost_leaf(p->rb_right);
	return p;
}

/*
 * The generic interval tree of struct interval_tree_node.
 */
#define	IT_START(node)	((node)->start)
#define	IT_LAST(node)	((node)->last)

INTERVAL_TREE_DEFINE(struct interval_tree_node, rb, unsigned long,
    __subtree_last, IT_START, IT_LAST, /* extern */, interval_tree)
