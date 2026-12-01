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
 * LRU lists and shrinkers (linux_shrinker.c), and through them the UVM
 * reclaim hooks (uvm/uvm_reclaim.c) that the page daemon runs when
 * memory is short.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <uvm/uvm_reclaim.h>

#include <linux/list_lru.h>
#include <linux/shrinker.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

struct item {
	struct list_head	lru;
	int			n;
};

static struct list_head dispose;

static enum lru_status
walk_cb(struct list_head *li, struct list_lru_one *l, void *arg)
{
	struct item *it = container_of(li, struct item, lru);

	if (it->n == 99)
		return LRU_STOP;
	if (it->n % 2 == 0) {
		list_lru_isolate_move(l, li, &dispose);
		return LRU_REMOVED;
	}
	if (it->n == 1)
		return LRU_ROTATE;
	return LRU_SKIP;
}

static int
first_n(struct list_lru *lru)
{

	return container_of(lru->node.list.next, struct item, lru)->n;
}

const char *
drm_linux_test_shrinker_list_lru(void)
{
	struct list_lru lru;
	struct item it[6];
	unsigned long nr;
	int i;

	drm_linux_test_setup();
	CHECK(list_lru_init(&lru) == 0);
	for (i = 0; i < 6; i++) {
		it[i].n = i;
		INIT_LIST_HEAD(&it[i].lru);
		CHECK(list_lru_add(&lru, &it[i].lru, 0, NULL));
	}
	CHECK(list_lru_count(&lru) == 6);
	CHECK(!list_lru_add_obj(&lru, &it[0].lru));	/* already on it */
	CHECK(list_lru_del_obj(&lru, &it[5].lru));
	CHECK(!list_lru_del_obj(&lru, &it[5].lru));
	CHECK(list_lru_count(&lru) == 5);		/* 0 1 2 3 4 */

	/* Walk 3: removes 0 and 2, rotates 1.  */
	INIT_LIST_HEAD(&dispose);
	nr = 3;
	CHECK(list_lru_walk_node(&lru, 0, walk_cb, NULL, &nr) == 2);
	CHECK(nr == 0);
	CHECK(list_lru_count(&lru) == 3);		/* 3 4 1 */
	CHECK(first_n(&lru) == 3);
	CHECK(container_of(dispose.next, struct item, lru)->n == 2);

	/* Stop at 99, after removing 4.  */
	it[5].n = 99;
	CHECK(list_lru_add_obj(&lru, &it[5].lru));	/* 3 4 1 99 */
	CHECK(list_lru_walk(&lru, walk_cb, NULL, 100) == 1);
	CHECK(list_lru_count(&lru) == 3);		/* 3 1 99 */

	/* Empty it.  */
	while (!list_empty(&lru.node.list))
		list_lru_del_obj(&lru,
		    lru.node.list.next);
	CHECK(list_lru_count(&lru) == 0);
	list_lru_destroy(&lru);
	return NULL;
}

struct tpool {
	unsigned long	objects;
	unsigned	calls;
	unsigned long	largest_scan;
	bool		stop;
};

static unsigned long
tpool_count(struct shrinker *s, struct shrink_control *sc)
{
	struct tpool *p = s->private_data;

	return p->objects ? p->objects : SHRINK_EMPTY;
}

static unsigned long
tpool_scan(struct shrinker *s, struct shrink_control *sc)
{
	struct tpool *p = s->private_data;
	unsigned long n = MIN(sc->nr_to_scan, p->objects);

	p->calls++;
	p->largest_scan = MAX(p->largest_scan, sc->nr_to_scan);
	if (p->stop)
		return SHRINK_STOP;
	p->objects -= n;
	sc->nr_scanned = n;
	return n;
}

static struct shrinker *
tpool_shrinker(struct tpool *p, long batch)
{
	struct shrinker *s = shrinker_alloc(0, "test-%s", "pool");

	if (s == NULL)
		return NULL;
	s->count_objects = tpool_count;
	s->scan_objects = tpool_scan;
	s->batch = batch;
	s->private_data = p;
	shrinker_register(s);
	return s;
}

const char *
drm_linux_test_shrinker_reclaim(void)
{
	struct tpool a = { .objects = 1000 }, b = { .objects = 100 };
	struct shrinker *sa, *sb;

	drm_linux_test_setup();

	/* One shrinker: the target, in batches of SHRINK_BATCH.  */
	CHECK((sa = tpool_shrinker(&a, 0)) != NULL);
	CHECK(uvm_reclaim_run(300) == 300);
	CHECK(a.objects == 700);
	CHECK(a.calls == 3);			/* 128 + 128 + 44 */
	CHECK(a.largest_scan == SHRINK_BATCH);

	/* Two: shares by what each could free (700 : 100).  */
	CHECK((sb = tpool_shrinker(&b, 10)) != NULL);
	a.calls = b.calls = 0;
	CHECK(uvm_reclaim_run(80) == 80);
	CHECK(a.objects == 630);		/* ceil(80 * 700/800) = 70 */
	CHECK(b.objects == 90);			/* the remaining 10 */
	CHECK(b.largest_scan == 10);		/* its own batch */

	/* SHRINK_STOP ends a shrinker's turn.  */
	b.stop = true;
	b.calls = 0;
	(void)uvm_reclaim_run(800);
	CHECK(b.calls == 1);
	CHECK(b.objects == 90);
	b.stop = false;

	/* Nothing to free: SHRINK_EMPTY counts as none.  */
	a.objects = b.objects = 0;
	CHECK(uvm_reclaim_run(100) == 0);

	/* Freed shrinkers are gone, and synchronize returns.  */
	shrinker_free(sa);
	shrinker_free(sb);
	b.objects = 50;
	CHECK(uvm_reclaim_run(50) == 0);
	synchronize_shrinkers();
	return NULL;
}
