/*	$NetBSD: interval_tree_generic.h,v 1.5 2021/12/19 12:33:11 riastradh Exp $	*/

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

#ifndef	_LINUX_INTERVAL_TREE_GENERIC_H_
#define	_LINUX_INTERVAL_TREE_GENERIC_H_

/*
 * INTERVAL_TREE_DEFINE(ITSTRUCT, ITRB, ITTYPE, ITSUBTREE, ITSTART, ITLAST,
 *     ITSTATIC, ITPREFIX)
 *
 *	Generate an interval tree of ITSTRUCT nodes, linked through the
 *	struct rb_node ITRB, holding closed intervals
 *	[ITSTART(node), ITLAST(node)] of type ITTYPE, ordered by start.
 *	Each node caches in ITSUBTREE the largest ITLAST in its subtree
 *	(an augmented red-black tree), so overlap queries can prune.
 *	Defines, with linkage ITSTATIC:
 *
 *	ITPREFIX_insert(node, root)		root: struct rb_root_cached *
 *	ITPREFIX_remove(node, root)
 *	ITPREFIX_iter_first(root, start, last)	first node overlapping
 *						[start, last], by start
 *	ITPREFIX_iter_next(node, start, last)	next such node after node
 *
 *	and the augment callbacks ITPREFIX_augment, for callers that
 *	insert by hand.
 */

#include <linux/rbtree_augmented.h>

#define	INTERVAL_TREE_DEFINE(ITSTRUCT, ITRB, ITTYPE, ITSUBTREE, ITSTART,     \
	    ITLAST, ITSTATIC, ITPREFIX)					      \
									      \
RB_DECLARE_CALLBACKS_MAX(static, ITPREFIX ## _augment, ITSTRUCT, ITRB,	      \
    ITTYPE, ITSUBTREE, ITLAST);						      \
									      \
ITSTATIC void								      \
ITPREFIX ## _insert(ITSTRUCT *node, struct rb_root_cached *root)	      \
{									      \
	struct rb_node **link = &root->rb_root.rb_node, *rb_parent = NULL;    \
	ITTYPE start = ITSTART(node), last = ITLAST(node);		      \
	ITSTRUCT *parent;						      \
	bool leftmost = true;						      \
									      \
	while (*link != NULL) {						      \
		rb_parent = *link;					      \
		parent = rb_entry(rb_parent, ITSTRUCT, ITRB);		      \
		if (parent->ITSUBTREE < last)				      \
			parent->ITSUBTREE = last;			      \
		if (start < ITSTART(parent)) {				      \
			link = &parent->ITRB.rb_left;			      \
		} else {						      \
			link = &parent->ITRB.rb_right;			      \
			leftmost = false;				      \
		}							      \
	}								      \
	node->ITSUBTREE = last;						      \
	rb_link_node(&node->ITRB, rb_parent, link);			      \
	rb_insert_augmented_cached(&node->ITRB, root, leftmost,		      \
	    &ITPREFIX ## _augment);					      \
}									      \
									      \
ITSTATIC void								      \
ITPREFIX ## _remove(ITSTRUCT *node, struct rb_root_cached *root)	      \
{									      \
	rb_erase_augmented_cached(&node->ITRB, root, &ITPREFIX ## _augment); \
}									      \
									      \
/*									      \
 * Leftmost node in node's subtree overlapping [start, last].  Caller	      \
 * ensures start <= node->ITSUBTREE.  If the left subtree reaches start,  \
 * any overlap there sorts first; otherwise only node and its right	      \
 * subtree can overlap, and none can if node starts after last.		      \
 */									      \
static ITSTRUCT *							      \
ITPREFIX ## _subtree_search(ITSTRUCT *node, ITTYPE start, ITTYPE last)	      \
{									      \
	for (;;) {							      \
		if (node->ITRB.rb_left != NULL) {			      \
			ITSTRUCT *left = rb_entry(node->ITRB.rb_left,	      \
			    ITSTRUCT, ITRB);				      \
			if (start <= left->ITSUBTREE) {			      \
				node = left;				      \
				continue;				      \
			}						      \
		}							      \
		if (ITSTART(node) > last)				      \
			return NULL;					      \
		if (start <= ITLAST(node))				      \
			return node;					      \
		if (node->ITRB.rb_right == NULL)			      \
			return NULL;					      \
		node = rb_entry(node->ITRB.rb_right, ITSTRUCT, ITRB);	      \
		if (start > node->ITSUBTREE)				      \
			return NULL;					      \
	}								      \
}									      \
									      \
ITSTATIC ITSTRUCT *							      \
ITPREFIX ## _iter_first(struct rb_root_cached *root, ITTYPE start,	      \
    ITTYPE last)							      \
{									      \
	ITSTRUCT *node, *leftmost;					      \
									      \
	if (root->rb_root.rb_node == NULL)				      \
		return NULL;						      \
	node = rb_entry(root->rb_root.rb_node, ITSTRUCT, ITRB);		      \
	if (node->ITSUBTREE < start)	/* everything ends too early */      \
		return NULL;						      \
	leftmost = rb_entry(root->rb_leftmost, ITSTRUCT, ITRB);		      \
	if (ITSTART(leftmost) > last)	/* everything starts too late */     \
		return NULL;						      \
	return ITPREFIX ## _subtree_search(node, start, last);		      \
}									      \
									      \
ITSTATIC ITSTRUCT *							      \
ITPREFIX ## _iter_next(ITSTRUCT *node, ITTYPE start, ITTYPE last)	      \
{									      \
	struct rb_node *rb = node->ITRB.rb_right, *prev;		      \
									      \
	for (;;) {							      \
		/* Successors in the right subtree come first.  */	      \
		if (rb != NULL) {					      \
			ITSTRUCT *right = rb_entry(rb, ITSTRUCT, ITRB);	      \
			if (start <= right->ITSUBTREE)			      \
				return ITPREFIX ## _subtree_search(right,     \
				    start, last);			      \
		}							      \
		/* Climb to the first ancestor we reach from the left.  */  \
		do {							      \
			rb = rb_parent(&node->ITRB);			      \
			if (rb == NULL)					      \
				return NULL;				      \
			prev = &node->ITRB;				      \
			node = rb_entry(rb, ITSTRUCT, ITRB);		      \
			rb = node->ITRB.rb_right;			      \
		} while (prev == rb);					      \
		/* Sorted by start: past last, nothing more overlaps.  */  \
		if (ITSTART(node) > last)				      \
			return NULL;					      \
		if (start <= ITLAST(node))				      \
			return node;					      \
	}								      \
}

#endif	/* _LINUX_INTERVAL_TREE_GENERIC_H_ */
