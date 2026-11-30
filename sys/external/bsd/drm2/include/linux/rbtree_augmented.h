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

#ifndef	_LINUX_RBTREE_AUGMENTED_H_
#define	_LINUX_RBTREE_AUGMENTED_H_

/*
 * Augmented red-black trees: each node caches a value computed from
 * its subtree (e.g. the largest interval end, for interval trees).
 *
 * The caller keeps the cached values right on its own descent when
 * inserting (as for any rb_link_node), then calls rb_insert_augmented;
 * rebalancing calls back:
 *
 *	rotate(old, new)	new has taken old's place in a rotation:
 *				new gets old's value; recompute old's
 *	copy(old, new)		new has taken old's place on erase:
 *				new gets old's value
 *	propagate(node, stop)	recompute node and its ancestors, up to
 *				but not including stop (NULL: the root),
 *				stopping early once a value is unchanged
 */

#include <linux/rbtree.h>

struct rb_augment_callbacks {
	void	(*propagate)(struct rb_node *, struct rb_node *);
	void	(*copy)(struct rb_node *, struct rb_node *);
	void	(*rotate)(struct rb_node *, struct rb_node *);
};

#define	rb_insert_augmented	linux_rb_insert_augmented
#define	rb_erase_augmented	linux_rb_erase_augmented

void	rb_insert_augmented(struct rb_node *, struct rb_root *,
	    const struct rb_augment_callbacks *);
void	rb_erase_augmented(struct rb_node *, struct rb_root *,
	    const struct rb_augment_callbacks *);

static inline void
rb_insert_augmented_cached(struct rb_node *node, struct rb_root_cached *root,
    bool leftmost, const struct rb_augment_callbacks *augment)
{
	if (leftmost)
		root->rb_leftmost = node;
	rb_insert_augmented(node, &root->rb_root, augment);
}

static inline void
rb_erase_augmented_cached(struct rb_node *node, struct rb_root_cached *root,
    const struct rb_augment_callbacks *augment)
{
	if (root->rb_leftmost == node)
		root->rb_leftmost = rb_next(node);
	rb_erase_augmented(node, &root->rb_root, augment);
}

/*
 * RB_DECLARE_CALLBACKS(RBSTATIC, RBNAME, RBSTRUCT, RBFIELD, RBAUGMENTED,
 *     RBCOMPUTE)
 *
 *	Define `RBSTATIC const struct rb_augment_callbacks RBNAME' for
 *	nodes of type RBSTRUCT linked through RBFIELD, caching in
 *	RBAUGMENTED.  RBCOMPUTE(node, exit) recomputes and stores node's
 *	value, returning true -- only when exit is true -- if the value
 *	was already right, to end propagation early.
 */
#define	RB_DECLARE_CALLBACKS(RBSTATIC, RBNAME, RBSTRUCT, RBFIELD,	      \
	    RBAUGMENTED, RBCOMPUTE)					      \
static void								      \
RBNAME ## _propagate(struct rb_node *rb, struct rb_node *stop)		      \
{									      \
	while (rb != stop) {						      \
		RBSTRUCT *node = rb_entry(rb, RBSTRUCT, RBFIELD);	      \
		if (RBCOMPUTE(node, true))				      \
			break;						      \
		rb = rb_parent(&node->RBFIELD);				      \
	}								      \
}									      \
static void								      \
RBNAME ## _copy(struct rb_node *rb_old, struct rb_node *rb_new)	      \
{									      \
	RBSTRUCT *old = rb_entry(rb_old, RBSTRUCT, RBFIELD);		      \
	RBSTRUCT *new = rb_entry(rb_new, RBSTRUCT, RBFIELD);		      \
	new->RBAUGMENTED = old->RBAUGMENTED;				      \
}									      \
static void								      \
RBNAME ## _rotate(struct rb_node *rb_old, struct rb_node *rb_new)	      \
{									      \
	RBSTRUCT *old = rb_entry(rb_old, RBSTRUCT, RBFIELD);		      \
	RBSTRUCT *new = rb_entry(rb_new, RBSTRUCT, RBFIELD);		      \
	new->RBAUGMENTED = old->RBAUGMENTED;				      \
	(void)RBCOMPUTE(old, false);					      \
}									      \
RBSTATIC const struct rb_augment_callbacks RBNAME = {			      \
	.propagate = RBNAME ## _propagate,				      \
	.copy = RBNAME ## _copy,					      \
	.rotate = RBNAME ## _rotate,					      \
};

/*
 * RB_DECLARE_CALLBACKS_MAX(RBSTATIC, RBNAME, RBSTRUCT, RBFIELD, RBTYPE,
 *     RBAUGMENTED, RBCOMPUTE)
 *
 *	The common case: the cached value is the maximum, over the
 *	subtree, of RBCOMPUTE(node), a per-node value of type RBTYPE.
 */
#define	RB_DECLARE_CALLBACKS_MAX(RBSTATIC, RBNAME, RBSTRUCT, RBFIELD,	      \
	    RBTYPE, RBAUGMENTED, RBCOMPUTE)				      \
static inline bool							      \
RBNAME ## _compute_max(RBSTRUCT *node, bool exit)			      \
{									      \
	RBSTRUCT *child;						      \
	RBTYPE max = RBCOMPUTE(node);					      \
	if (node->RBFIELD.rb_left != NULL) {				      \
		child = rb_entry(node->RBFIELD.rb_left, RBSTRUCT, RBFIELD);   \
		if (child->RBAUGMENTED > max)				      \
			max = child->RBAUGMENTED;			      \
	}								      \
	if (node->RBFIELD.rb_right != NULL) {				      \
		child = rb_entry(node->RBFIELD.rb_right, RBSTRUCT, RBFIELD);  \
		if (child->RBAUGMENTED > max)				      \
			max = child->RBAUGMENTED;			      \
	}								      \
	if (exit && node->RBAUGMENTED == max)				      \
		return true;						      \
	node->RBAUGMENTED = max;					      \
	return false;							      \
}									      \
RB_DECLARE_CALLBACKS(RBSTATIC, RBNAME, RBSTRUCT, RBFIELD, RBAUGMENTED,	      \
    RBNAME ## _compute_max)

#endif	/* _LINUX_RBTREE_AUGMENTED_H_ */
