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
 * Shrinkers on UVM reclaim hooks, and LRU lists for them; see
 * <linux/shrinker.h>, <linux/list_lru.h>.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>

#include <uvm/uvm_reclaim.h>

#include <linux/list_lru.h>
#include <linux/printk.h>
#include <linux/shrinker.h>
#include <linux/slab.h>

/*
 * Shrinkers
 */

static size_t
shrinker_hook_count(void *arg)
{
	struct shrinker *s = arg;
	struct shrink_control sc = { .gfp_mask = GFP_KERNEL, .nid = 0 };
	unsigned long n;

	n = (*s->count_objects)(s, &sc);
	return n == SHRINK_EMPTY ? 0 : n;
}

static size_t
shrinker_hook_reclaim(void *arg, size_t target)
{
	struct shrinker *s = arg;
	const unsigned long batch = s->batch > 0 ? s->batch : SHRINK_BATCH;
	struct shrink_control sc;
	unsigned long r;
	size_t freed = 0;

	while (freed < target) {
		memset(&sc, 0, sizeof(sc));
		sc.gfp_mask = GFP_KERNEL;
		sc.nr_to_scan = MIN(batch, target - freed);
		sc.nr_scanned = sc.nr_to_scan;
		r = (*s->scan_objects)(s, &sc);
		if (r == SHRINK_STOP || r == 0)
			break;
		freed += r;
	}
	return freed;
}

struct shrinker *
shrinker_alloc(unsigned flags, const char *fmt, ...)
{
	struct shrinker *s;
	va_list va;

	s = kzalloc(sizeof(*s), GFP_KERNEL);
	if (s == NULL)
		return NULL;
	s->flags = flags;
	s->seeks = DEFAULT_SEEKS;
	va_start(va, fmt);
	s->s_name = kvasprintf(GFP_KERNEL, fmt, va);
	va_end(va);
	return s;
}

void
shrinker_register(struct shrinker *s)
{

	KASSERT(!s->s_registered);
	KASSERT(s->count_objects != NULL && s->scan_objects != NULL);
	s->s_hook.urh_count = shrinker_hook_count;
	s->s_hook.urh_reclaim = shrinker_hook_reclaim;
	s->s_hook.urh_arg = s;
	s->s_hook.urh_name = s->s_name;
	uvm_reclaim_hook_add(&s->s_hook);
	s->s_registered = true;
}

/* Unregisters (waiting for running scans) and frees.  */
void
shrinker_free(struct shrinker *s)
{

	if (s == NULL)
		return;
	if (s->s_registered)
		uvm_reclaim_hook_remove(&s->s_hook);
	kfree(s->s_name);
	kfree(s);
}

void
synchronize_shrinkers(void)
{

	uvm_reclaim_barrier();
}

/*
 * LRU lists
 */

int
list_lru_init(struct list_lru *lru)
{

	spin_lock_init(&lru->node.lock);
	INIT_LIST_HEAD(&lru->node.list);
	lru->node.nr_items = 0;
	return 0;
}

void
list_lru_destroy(struct list_lru *lru)
{

	KASSERT(list_empty(&lru->node.list));
	spin_lock_destroy(&lru->node.lock);
}

/* Add item unless it is on a list already; true if added.  */
bool
list_lru_add(struct list_lru *lru, struct list_head *item, int nid,
    struct mem_cgroup *memcg)
{
	struct list_lru_one *l = &lru->node;
	bool added = false;

	spin_lock(&l->lock);
	if (list_empty(item)) {
		list_add_tail(item, &l->list);
		l->nr_items++;
		added = true;
	}
	spin_unlock(&l->lock);
	return added;
}

bool
list_lru_add_obj(struct list_lru *lru, struct list_head *item)
{

	return list_lru_add(lru, item, 0, NULL);
}

bool
list_lru_del(struct list_lru *lru, struct list_head *item, int nid,
    struct mem_cgroup *memcg)
{
	struct list_lru_one *l = &lru->node;
	bool deleted = false;

	spin_lock(&l->lock);
	if (!list_empty(item)) {
		list_del_init(item);
		l->nr_items--;
		deleted = true;
	}
	spin_unlock(&l->lock);
	return deleted;
}

bool
list_lru_del_obj(struct list_lru *lru, struct list_head *item)
{

	return list_lru_del(lru, item, 0, NULL);
}

unsigned long
list_lru_count(struct list_lru *lru)
{
	long n = READ_ONCE(lru->node.nr_items);

	return n > 0 ? n : 0;
}

unsigned long
list_lru_count_one(struct list_lru *lru, int nid, struct mem_cgroup *memcg)
{

	return list_lru_count(lru);
}

unsigned long
list_lru_count_node(struct list_lru *lru, int nid)
{

	return list_lru_count(lru);
}

/* From a walk callback: take item off the list.  */
void
list_lru_isolate(struct list_lru_one *list, struct list_head *item)
{

	list_del_init(item);
	list->nr_items--;
}

/* From a walk callback: move item to head (e.g. a dispose list).  */
void
list_lru_isolate_move(struct list_lru_one *list, struct list_head *item,
    struct list_head *head)
{

	list_move(item, head);
	list->nr_items--;
}

/*
 * list_lru_walk_node(lru, nid, isolate, arg, &nr_to_walk)
 *
 *	Call isolate on items from the head, with the list's lock held,
 *	until *nr_to_walk items have been visited or isolate says stop.
 *	Returns the number removed.
 */
unsigned long
list_lru_walk_node(struct list_lru *lru, int nid, list_lru_walk_cb isolate,
    void *arg, unsigned long *nr_to_walk)
{
	struct list_lru_one *l = &lru->node;
	struct list_head *item, *next;
	unsigned long removed = 0;

	spin_lock(&l->lock);
restart:
	list_for_each_safe(item, next, &l->list) {
		if (*nr_to_walk == 0)
			break;
		--*nr_to_walk;
		switch ((*isolate)(item, l, arg)) {
		case LRU_REMOVED:
			removed++;
			break;
		case LRU_REMOVED_RETRY:
			removed++;
			/* FALLTHROUGH */
		case LRU_RETRY:
			/* The callback dropped and retook the lock.  */
			goto restart;
		case LRU_ROTATE:
			list_move_tail(item, &l->list);
			break;
		case LRU_SKIP:
			break;
		case LRU_STOP:
			goto out;
		}
	}
out:	spin_unlock(&l->lock);
	return removed;
}

unsigned long
list_lru_walk(struct list_lru *lru, list_lru_walk_cb isolate, void *arg,
    unsigned long nr_to_walk)
{

	return list_lru_walk_node(lru, 0, isolate, arg, &nr_to_walk);
}
