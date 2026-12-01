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

#ifndef	_LINUX_LIST_LRU_H_
#define	_LINUX_LIST_LRU_H_

/*
 * LRU lists of objects a shrinker can walk and reclaim from.  Linux
 * keeps one list per NUMA node and memory cgroup; here there is one
 * list, and node and cgroup arguments are ignored.  The walk callback
 * runs with the list's lock held and says what it did (enum
 * lru_status); linux_shrinker.c.
 */

#include <linux/list.h>
#include <linux/spinlock.h>
#include <linux/types.h>

struct mem_cgroup;

enum lru_status {
	LRU_REMOVED,		/* removed it (list_lru_isolate*) */
	LRU_REMOVED_RETRY,	/* removed it and dropped the lock */
	LRU_ROTATE,		/* move it to the tail */
	LRU_SKIP,		/* leave it */
	LRU_RETRY,		/* dropped the lock: start over */
	LRU_STOP,		/* stop walking */
};

struct list_lru_one {
	spinlock_t		lock;
	struct list_head	list;
	long			nr_items;
};

struct list_lru {
	struct list_lru_one	node;
};

typedef enum lru_status (*list_lru_walk_cb)(struct list_head *,
    struct list_lru_one *, void *);

#define	list_lru_init		linux_list_lru_init
#define	list_lru_destroy	linux_list_lru_destroy
#define	list_lru_add		linux_list_lru_add
#define	list_lru_add_obj	linux_list_lru_add_obj
#define	list_lru_del		linux_list_lru_del
#define	list_lru_del_obj	linux_list_lru_del_obj
#define	list_lru_count		linux_list_lru_count
#define	list_lru_count_one	linux_list_lru_count_one
#define	list_lru_count_node	linux_list_lru_count_node
#define	list_lru_isolate	linux_list_lru_isolate
#define	list_lru_isolate_move	linux_list_lru_isolate_move
#define	list_lru_walk		linux_list_lru_walk
#define	list_lru_walk_node	linux_list_lru_walk_node

int		list_lru_init(struct list_lru *);
void		list_lru_destroy(struct list_lru *);
bool		list_lru_add(struct list_lru *, struct list_head *, int,
		    struct mem_cgroup *);
bool		list_lru_add_obj(struct list_lru *, struct list_head *);
bool		list_lru_del(struct list_lru *, struct list_head *, int,
		    struct mem_cgroup *);
bool		list_lru_del_obj(struct list_lru *, struct list_head *);
unsigned long	list_lru_count(struct list_lru *);
unsigned long	list_lru_count_one(struct list_lru *, int,
		    struct mem_cgroup *);
unsigned long	list_lru_count_node(struct list_lru *, int);
void		list_lru_isolate(struct list_lru_one *, struct list_head *);
void		list_lru_isolate_move(struct list_lru_one *,
		    struct list_head *, struct list_head *);
unsigned long	list_lru_walk(struct list_lru *, list_lru_walk_cb, void *,
		    unsigned long);
unsigned long	list_lru_walk_node(struct list_lru *, int, list_lru_walk_cb,
		    void *, unsigned long *);

#endif	/* _LINUX_LIST_LRU_H_ */
