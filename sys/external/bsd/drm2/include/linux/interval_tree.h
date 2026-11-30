/*	$NetBSD: interval_tree.h,v 1.14 2023/05/01 09:41:55 riastradh Exp $	*/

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

/*
 * XXX WARNING: This does not actually implement interval trees -- it
 * only implements trees of intervals.  In particular, it does not
 * support finding all intervals that contain a given point, or that
 * intersect with a given interval.  Another way to look at it is that
 * this is an interval tree restricted to nonoverlapping intervals.
 */

#ifndef	_LINUX_INTERVAL_TREE_H_
#define	_LINUX_INTERVAL_TREE_H_

/*
 * Interval tree of struct interval_tree_node; see
 * <linux/interval_tree_generic.h>.  Intervals are closed: [start, last].
 */

#include <linux/rbtree.h>

struct interval_tree_node {
	struct rb_node	rb;
	unsigned long	start;
	unsigned long	last;
	unsigned long	__subtree_last;
};

#define	interval_tree_insert		linux_interval_tree_insert
#define	interval_tree_remove		linux_interval_tree_remove
#define	interval_tree_iter_first	linux_interval_tree_iter_first
#define	interval_tree_iter_next		linux_interval_tree_iter_next

void	interval_tree_insert(struct interval_tree_node *,
	    struct rb_root_cached *);
void	interval_tree_remove(struct interval_tree_node *,
	    struct rb_root_cached *);
struct interval_tree_node *
	interval_tree_iter_first(struct rb_root_cached *, unsigned long,
	    unsigned long);
struct interval_tree_node *
	interval_tree_iter_next(struct interval_tree_node *, unsigned long,
	    unsigned long);

#endif	/* _LINUX_INTERVAL_TREE_H_ */
