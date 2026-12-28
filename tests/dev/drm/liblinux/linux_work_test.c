/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
 */

/*
 * Kernel-side tests of the Linux workqueues (linux_work.c): several
 * workers for a queue.  See drm_linux_tests.h.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/kernel.h>
#include <sys/proc.h>
#include <sys/systm.h>

#include <linux/completion.h>
#include <linux/workqueue.h>

#include "drm_linux_tests.h"

extern unsigned linux_worker_idle_ms;

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

#define	NW	12

struct tw {
	struct work_struct	work;
	struct delayed_work	dwork;
	struct completion	started, go;
	volatile unsigned	runs;
	volatile unsigned	in;		/* running now */
	volatile bool		waited;		/* go came in time */
	volatile bool		twice;		/* two at a time */
	struct tw		*other;
	struct workqueue_struct	*wq;
};

static struct tw tw[NW];
static volatile unsigned running, most;

static void
tw_enter(struct tw *t)
{
	unsigned n, m;

	if (atomic_inc_uint_nv(&t->in) != 1)
		t->twice = true;
	n = atomic_inc_uint_nv(&running);
	while ((m = most) < n && atomic_cas_uint(&most, m, n) != m)
		continue;
	complete(&t->started);
}

static void
tw_leave(struct tw *t)
{

	atomic_dec_uint(&running);
	atomic_dec_uint(&t->in);
	atomic_inc_uint(&t->runs);
}

/* Runs until it is told to go. */
static void
tw_block(struct work_struct *work)
{
	struct tw *t = container_of(work, struct tw, work);

	tw_enter(t);
	t->waited = wait_for_completion_timeout(&t->go, 5 * hz) != 0;
	tw_leave(t);
}

static void
tw_quick(struct work_struct *work)
{
	struct tw *t = container_of(work, struct tw, work);

	tw_enter(t);
	tw_leave(t);
}

/* Queues another one to the same queue and waits until that has run. */
static void
tw_depend(struct work_struct *work)
{
	struct tw *t = container_of(work, struct tw, work);

	tw_enter(t);
	queue_work(t->wq, &t->other->work);
	t->waited = wait_for_completion_timeout(&t->other->started, hz) != 0;
	tw_leave(t);
}

/* The same with flush_work(). */
static void
tw_flusher(struct work_struct *work)
{
	struct tw *t = container_of(work, struct tw, work);

	tw_enter(t);
	queue_work(t->wq, &t->other->work);
	flush_work(&t->other->work);
	t->waited = t->other->runs == 1;
	tw_leave(t);
}

static void
tw_sleepy(struct work_struct *work)
{
	struct tw *t = container_of(work, struct tw, work);

	tw_enter(t);
	kpause("tw", false, 1, NULL);
	tw_leave(t);
}

static void
tw_cancel(struct work_struct *work)
{
	struct tw *t = container_of(work, struct tw, work);

	tw_enter(t);
	kpause("tw", false, MAX(1, hz / 20), NULL);
	t->waited = cancel_work_sync(&t->other->work);
	tw_leave(t);
}

static void
tw_dquick(struct work_struct *work)
{
	struct tw *t = container_of(work, struct tw, dwork.work);

	tw_enter(t);
	tw_leave(t);
}

static void
tw_setup(void)
{

	drm_linux_test_setup();
	linux_workqueue_init();
}

static void
tw_init(struct workqueue_struct *wq, void (*fn)(struct work_struct *))
{
	unsigned i;

	memset(tw, 0, sizeof(tw));
	running = most = 0;
	for (i = 0; i < NW; i++) {
		INIT_WORK(&tw[i].work, fn);
		INIT_DELAYED_WORK(&tw[i].dwork, tw_dquick);
		init_completion(&tw[i].started);
		init_completion(&tw[i].go);
		tw[i].wq = wq;
	}
}

/* Work that waits for other work on its queue. */
const char *
drm_linux_test_work_depend(void)
{
	struct workqueue_struct *wq;
	unsigned i;

	tw_setup();
	/* As the drivers do it, on the common queue. */
	tw_init(NULL, tw_depend);
	tw[0].wq = system_wq;
	INIT_WORK(&tw[1].work, tw_quick);
	tw[0].other = &tw[1];
	queue_work(system_wq, &tw[0].work);
	flush_work(&tw[0].work);
	CHECK(tw[0].runs == 1);
	CHECK(tw[0].waited);

	/* A chain, each queued when nobody is free. */
	wq = alloc_workqueue("chain", 0, 0);
	CHECK(wq != NULL);
	tw_init(wq, tw_depend);
	for (i = 0; i + 1 < NW; i++)
		tw[i].other = &tw[i + 1];
	INIT_WORK(&tw[NW - 1].work, tw_quick);
	queue_work(wq, &tw[0].work);
	flush_work(&tw[0].work);
	drain_workqueue(wq);
	for (i = 0; i + 1 < NW; i++)
		CHECK(tw[i].waited);

	/* flush_work() of another one, from a worker. */
	tw_init(wq, tw_flusher);
	tw[0].other = &tw[1];
	INIT_WORK(&tw[1].work, tw_sleepy);
	queue_work(wq, &tw[0].work);
	flush_work(&tw[0].work);
	CHECK(tw[0].waited);

	/* Queued at once, before a worker has woken up. */
	tw_init(wq, tw_block);
	INIT_WORK(&tw[1].work, tw_quick);
	queue_work(wq, &tw[0].work);
	queue_work(wq, &tw[1].work);
	CHECK(wait_for_completion_timeout(&tw[1].started, hz) != 0);
	complete(&tw[0].go);
	destroy_workqueue(wq);
	CHECK(tw[0].waited);

	/* An ordered queue does not do that. */
	wq = alloc_ordered_workqueue("order", 0);
	CHECK(wq != NULL);
	tw_init(wq, tw_depend);
	tw[0].other = &tw[1];
	INIT_WORK(&tw[1].work, tw_quick);
	queue_work(wq, &tw[0].work);
	flush_workqueue(wq);
	CHECK(!tw[0].waited);
	destroy_workqueue(wq);
	CHECK(tw[1].runs == 1);
	return NULL;
}

/* No more at a time than max_active, but that many. */
const char *
drm_linux_test_work_limit(void)
{
	static const unsigned limit[] = { 1, 3, 0 };
	struct workqueue_struct *wq;
	unsigned i, j, n;

	tw_setup();
	for (j = 0; j < __arraycount(limit); j++) {
		wq = alloc_workqueue("limit", 0, limit[j]);
		CHECK(wq != NULL);
		tw_init(wq, tw_block);
		n = limit[j] == 0 ? NW : limit[j];
		for (i = 0; i < NW; i++)
			queue_work(wq, &tw[i].work);
		for (i = 0; i < n; i++)
			CHECK(wait_for_completion_timeout(&tw[i].started,
			    2 * hz) != 0);
		kpause("tw", false, MAX(1, hz / 20), NULL);
		CHECK(running == n);
		for (i = 0; i < NW; i++)
			complete(&tw[i].go);
		flush_workqueue(wq);
		for (i = 0; i < NW; i++) {
			CHECK(tw[i].runs == 1);
			CHECK(tw[i].waited);
		}
		CHECK(most == n);
		destroy_workqueue(wq);
	}
	return NULL;
}

/* A flush waits for what was there before, and for nothing else. */
const char *
drm_linux_test_work_flush(void)
{
	struct workqueue_struct *wq;
	unsigned i, t0;

	tw_setup();
	wq = alloc_workqueue("flush", 0, 0);
	CHECK(wq != NULL);

	/* One work item, while another does not end. */
	tw_init(wq, tw_block);
	INIT_WORK(&tw[1].work, tw_sleepy);
	queue_work(wq, &tw[0].work);
	queue_work(wq, &tw[1].work);
	CHECK(flush_work(&tw[1].work));
	CHECK(tw[1].runs == 1);
	CHECK(tw[0].runs == 0);
	CHECK(!flush_work(&tw[1].work));
	queue_delayed_work(wq, &tw[2].dwork, 100 * hz);
	CHECK(flush_delayed_work(&tw[2].dwork));
	CHECK(tw[2].runs == 1);
	CHECK(tw[0].runs == 0);
	complete(&tw[0].go);
	flush_workqueue(wq);
	CHECK(tw[0].runs == 1);

	/* All of it, on both lists and running in several workers. */
	tw_init(wq, tw_sleepy);
	for (i = 0; i < NW; i++) {
		queue_work(wq, &tw[i].work);
		queue_delayed_work(wq, &tw[i].dwork, 0);
	}
	flush_workqueue(wq);
	for (i = 0; i < NW; i++)
		CHECK(tw[i].runs == 2);
	destroy_workqueue(wq);

	/* What is cancelled is not waited for: the flusher is woken. */
	wq = alloc_ordered_workqueue("flush1", 0);
	CHECK(wq != NULL);
	tw_init(wq, tw_block);
	queue_work(wq, &tw[0].work);
	wait_for_completion(&tw[0].started);
	queue_work(wq, &tw[1].work);
	INIT_WORK(&tw[2].work, tw_cancel);
	tw[2].other = &tw[1];
	queue_work(system_wq, &tw[2].work);
	t0 = getticks();
	CHECK(flush_work(&tw[1].work));
	CHECK(getticks() - t0 < 2 * hz);
	flush_work(&tw[2].work);
	CHECK(tw[2].waited);
	complete(&tw[0].go);
	destroy_workqueue(wq);
	CHECK(tw[1].runs == 0);
	return NULL;
}

/* A work item never runs in two workers, however often it is queued. */
const char *
drm_linux_test_work_once(void)
{
	struct workqueue_struct *wq;
	unsigned i, j, n;

	tw_setup();
	wq = alloc_workqueue("once", 0, 0);
	CHECK(wq != NULL);
	tw_init(wq, tw_block);
	queue_work(wq, &tw[0].work);
	wait_for_completion(&tw[0].started);
	CHECK(queue_work(wq, &tw[0].work));	/* to run again */
	CHECK(!queue_work(wq, &tw[0].work));

	/* It holds up nobody else. */
	INIT_WORK(&tw[1].work, tw_quick);
	queue_work(wq, &tw[1].work);
	CHECK(wait_for_completion_timeout(&tw[1].started, 2 * hz) != 0);
	kpause("tw", false, MAX(1, hz / 20), NULL);
	CHECK(tw[0].in == 1);
	complete(&tw[0].go);
	complete(&tw[0].go);
	CHECK(flush_work(&tw[0].work));
	CHECK(tw[0].runs == 2);
	CHECK(!tw[0].twice);

	/* Many of them, often. */
	tw_init(wq, tw_sleepy);
	for (j = 0; j < 200; j++) {
		for (i = 0; i < NW; i++)
			queue_work(wq, &tw[(i * 5 + j) % NW].work);
		if (j % 16 == 0)
			cancel_work_sync(&tw[j % NW].work);
		if (tw[j % NW].in != 0 && j % 16 == 0 &&
		    !work_pending(&tw[j % NW].work))
			return "running after cancel_work_sync";
		if (j % 7 == 0)
			kpause("tw", false, 1, NULL);
	}
	drain_workqueue(wq);
	CHECK(running == 0);
	for (n = i = 0; i < NW; i++) {
		CHECK(!tw[i].twice);
		n += tw[i].runs;
	}
	CHECK(n >= NW);
	destroy_workqueue(wq);
	return NULL;
}

/* Workers go when there is nothing to do, and come again. */
const char *
drm_linux_test_work_idle(void)
{
	const unsigned idle = linux_worker_idle_ms;
	struct workqueue_struct *wq;
	unsigned i, j;

	tw_setup();
	linux_worker_idle_ms = 20;
	wq = alloc_workqueue("idle", 0, 0);
	CHECK(wq != NULL);
	for (j = 0; j < 20; j++) {
		tw_init(wq, tw_block);
		for (i = 0; i < NW; i++)
			queue_work(wq, &tw[i].work);
		for (i = 0; i < NW; i++)
			CHECK(wait_for_completion_timeout(&tw[i].started,
			    2 * hz) != 0);
		for (i = 0; i < NW; i++)
			complete(&tw[i].go);
		flush_workqueue(wq);
		CHECK(most == NW);
		/* Before, about when, and after they go. */
		kpause("tw", false, MAX(1, mstohz(10 + j * 2)), NULL);
	}
	destroy_workqueue(wq);
	linux_worker_idle_ms = idle;
	return NULL;
}
