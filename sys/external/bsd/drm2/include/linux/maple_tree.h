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

#ifndef _LINUX_MAPLE_TREE_H_
#define _LINUX_MAPLE_TREE_H_

/*
 * Linux's maple tree, as far as drivers use it: a map from disjoint
 * ranges [index, last] of unsigned long to non-NULL entries, walked
 * with a cursor (struct ma_state, made with MA_STATE).  Here a NetBSD
 * red-black tree of range nodes, ordered by index (linux_maple_tree.c).
 *
 * As in Linux, the caller serializes access: with MT_FLAGS_LOCK_EXTERN
 * by its own lock (mt_set_external_lock records it, for assertions);
 * otherwise by mt->ma_lock.  The mas_* calls take no lock.
 *
 * Cursor semantics follow Linux:
 *   mas_walk	the entry whose range holds mas->index, setting
 *		[index, last] to its range -- or, if none, NULL and the
 *		range of the empty gap around mas->index;
 *   mas_store_gfp  map [index, last] to the entry, overwriting what
 *		overlaps (ranges partly covered are trimmed or split);
 *   mas_erase	remove the entry whose range holds mas->index;
 *   mas_find	the next entry, at or after mas->index on the first call
 *		and after the previous one later, whose range starts at or
 *		before max;
 *   mas_for_each  every entry from there up to max; erasing the
 *		current one inside the loop is allowed.
 */

#include <sys/types.h>
#include <sys/rbtree.h>

#include <linux/gfp.h>
#include <linux/spinlock.h>

#define	MT_FLAGS_ALLOC_RANGE	0x01
#define	MT_FLAGS_USE_RCU	0x02
#define	MT_FLAGS_LOCK_IRQ	0x100
#define	MT_FLAGS_LOCK_BH	0x200
#define	MT_FLAGS_LOCK_EXTERN	0x300

struct maple_tree {
	spinlock_t		ma_lock;
	unsigned int		ma_flags;
	void			*ma_external_lock;
	rb_tree_t		ma_tree;
	unsigned long		ma_count;	/* nodes */
};

struct ma_state {
	struct maple_tree	*tree;
	unsigned long		index;
	unsigned long		last;
	bool			started;	/* mas_find has returned */
	bool			done;		/* past ULONG_MAX */
};

#define	MA_STATE(name, mt, first, end)					      \
	struct ma_state name = {					      \
		.tree = (mt),						      \
		.index = (first),					      \
		.last = (end),						      \
		.started = false,					      \
		.done = false,						      \
	}

#define	mt_init_flags		linux_mt_init_flags
#define	mt_init			linux_mt_init
#define	__mt_destroy		linux___mt_destroy
#define	mtree_empty		linux_mtree_empty
#define	mtree_load		linux_mtree_load
#define	mas_walk		linux_mas_walk
#define	mas_store_gfp		linux_mas_store_gfp
#define	mas_erase		linux_mas_erase
#define	mas_find		linux_mas_find

void	mt_init_flags(struct maple_tree *, unsigned int);
void	mt_init(struct maple_tree *);
void	__mt_destroy(struct maple_tree *);
bool	mtree_empty(const struct maple_tree *);
void	*mtree_load(struct maple_tree *, unsigned long);
void	*mas_walk(struct ma_state *);
int	mas_store_gfp(struct ma_state *, void *, gfp_t);
void	*mas_erase(struct ma_state *);
void	*mas_find(struct ma_state *, unsigned long);

#define	mt_set_external_lock(mt, lock)					      \
	((void)((mt)->ma_external_lock = (lock)))
#define	mtree_destroy(mt)	__mt_destroy(mt)
#define	mas_for_each(mas, entry, max)					      \
	while (((entry) = mas_find((mas), (max))) != NULL)

#endif	/* _LINUX_MAPLE_TREE_H_ */
