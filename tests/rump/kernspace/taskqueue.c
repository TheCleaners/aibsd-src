/*	$NetBSD$	*/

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
 * Tests of taskqueue(9), run in a rump kernel (t_taskqueue) and in the
 * kernel (the taskqueue_tester module).  Each test returns NULL, or
 * the place where it failed.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/cprng.h>
#include <sys/cpu.h>
#include <sys/kcpuset.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/pset.h>
#include <sys/sched.h>
#include <sys/taskqueue.h>

#include "taskqueue_tests.h"

#define	_STR(x)	#x
#define	STR(x)	_STR(x)
#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" STR(__LINE__) ": " #cond;	      \
	} while (0)

static void
nap(int nticks)
{

	kpause("tqtest", false, nticks, NULL);
}

/*
 * A task that counts its runs and the enqueues they stood for, and
 * records the order of the runs of tasks that share a log.
 */
struct tlog {
	kmutex_t	lock;
	int		n;
	int		order[16];
};

struct ctask {
	struct task	task;
	volatile u_int	started;
	volatile u_int	runs;
	volatile u_int	pending;
	int		id;
	int		delay;
	struct tlog	*log;
	struct timespec	when;		/* a timeout task: its first run */
};

static void
ctask_fn(void *arg, int pending)
{
	struct ctask *ct = arg;

	atomic_inc_uint(&ct->started);
	if (ct->log != NULL) {
		mutex_enter(&ct->log->lock);
		if (ct->log->n < (int)__arraycount(ct->log->order))
			ct->log->order[ct->log->n++] = ct->id;
		mutex_exit(&ct->log->lock);
	}
	if (ct->delay)
		nap(ct->delay);
	atomic_add_int(&ct->pending, pending);
	atomic_inc_uint(&ct->runs);
}

static void
ctask_init(struct ctask *ct, int prio, int id, struct tlog *log)
{

	memset(ct, 0, sizeof(*ct));
	ct->id = id;
	ct->log = log;
	TASK_INIT(&ct->task, prio, ctask_fn, ct);
}

/*
 * Tasks that return once as many of them run at once as the queue has
 * threads: then every thread is up, and idle when they are drained.
 */
#define	TQ_MAXTHREADS	8

struct muster {
	struct task	task[TQ_MAXTHREADS];
	kmutex_t	lock;
	kcondvar_t	cv;
	int		want;
	int		inside;
};

static void
muster_fn(void *arg, int pending)
{
	struct muster *mu = arg;

	mutex_enter(&mu->lock);
	if (++mu->inside == mu->want)
		cv_broadcast(&mu->cv);
	while (mu->inside < mu->want)
		cv_wait(&mu->cv, &mu->lock);
	mutex_exit(&mu->lock);
}

/*
 * A queue with its threads, all of them idle: the tests that block
 * the queue to pile tasks up need that, because a block does not hold
 * back a thread that is on its way to the queue.
 */
static void
tq_make(struct taskqueue **tqp, int nthreads, bool fast)
{
	struct muster mu;
	int i;

	KASSERT(nthreads <= TQ_MAXTHREADS);

	if (fast)
		*tqp = taskqueue_create_fast("tqtest", M_WAITOK,
		    taskqueue_thread_enqueue, tqp);
	else
		*tqp = taskqueue_create("tqtest", M_WAITOK,
		    taskqueue_thread_enqueue, tqp);
	if (taskqueue_start_threads(tqp, nthreads, PRI_NONE, "tqtest") != 0)
		panic("taskqueue_start_threads");

	mutex_init(&mu.lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&mu.cv, "tqmuster");
	mu.want = nthreads;
	mu.inside = 0;
	for (i = 0; i < nthreads; i++) {
		TASK_INIT(&mu.task[i], 0, muster_fn, &mu);
		taskqueue_enqueue(*tqp, &mu.task[i]);
	}
	for (i = 0; i < nthreads; i++)
		taskqueue_drain(*tqp, &mu.task[i]);
	cv_destroy(&mu.cv);
	mutex_destroy(&mu.lock);
}

/*
 * A task runs once however often it was enqueued before it started,
 * and is told how often.
 */
static const char *
test_pending(bool fast)
{
	struct taskqueue *tq;
	struct ctask ct;
	u_int pend;

	tq_make(&tq, 1, fast);
	ctask_init(&ct, 0, 0, NULL);

	CHECK(taskqueue_enqueue(tq, &ct.task) == 0);
	taskqueue_drain(tq, &ct.task);
	CHECK(ct.runs == 1 && ct.pending == 1);
	CHECK(!taskqueue_poll_is_busy(tq, &ct.task));

	taskqueue_block(tq);
	CHECK(taskqueue_enqueue(tq, &ct.task) == 0);
	CHECK(taskqueue_enqueue(tq, &ct.task) == 0);
	CHECK(taskqueue_enqueue(tq, &ct.task) == 0);
	CHECK(taskqueue_enqueue_flags(tq, &ct.task,
	    TASKQUEUE_FAIL_IF_PENDING) == EEXIST);
	CHECK(taskqueue_poll_is_busy(tq, &ct.task));
	nap(3);
	CHECK(ct.runs == 1);
	taskqueue_unblock(tq);
	taskqueue_drain(tq, &ct.task);
	CHECK(ct.runs == 2 && ct.pending == 4);

	/* A cancelled task does not run and the count is reported. */
	taskqueue_block(tq);
	CHECK(taskqueue_enqueue(tq, &ct.task) == 0);
	CHECK(taskqueue_enqueue(tq, &ct.task) == 0);
	pend = 99;
	CHECK(taskqueue_cancel(tq, &ct.task, &pend) == 0);
	CHECK(pend == 2);
	CHECK(taskqueue_cancel(tq, &ct.task, &pend) == 0);
	CHECK(pend == 0);
	taskqueue_unblock(tq);
	taskqueue_drain_all(tq);
	CHECK(ct.runs == 2 && ct.pending == 4);

	taskqueue_free(tq);
	return NULL;
}

static const char *
test_basic(void)
{

	return test_pending(false);
}

static const char *
test_basic_fast(void)
{

	return test_pending(true);
}

/*
 * Tasks run by priority, highest first, and in the order of their
 * enqueueing within one priority.
 */
static const char *
test_priority(void)
{
	static const int prio[] = { 1, 5, 3, 5, 0, 3, 200 };
	static const int want[] = { 6, 1, 3, 2, 5, 0, 4 };
	struct taskqueue *tq;
	struct ctask ct[__arraycount(prio)];
	struct tlog log;
	u_int i;

	mutex_init(&log.lock, MUTEX_DEFAULT, IPL_NONE);
	log.n = 0;
	tq_make(&tq, 1, false);
	taskqueue_block(tq);
	for (i = 0; i < __arraycount(prio); i++) {
		ctask_init(&ct[i], prio[i], i, &log);
		CHECK(taskqueue_enqueue(tq, &ct[i].task) == 0);
	}
	taskqueue_unblock(tq);
	taskqueue_quiesce(tq);
	CHECK(log.n == __arraycount(prio));
	for (i = 0; i < __arraycount(prio); i++)
		CHECK(log.order[i] == want[i]);
	taskqueue_free(tq);
	mutex_destroy(&log.lock);
	return NULL;
}

/*
 * A block keeps an enqueue from waking an idle thread, and that is
 * all: a thread at work takes what is queued.  So a task can be
 * drained while the queue is blocked.
 */
static const char *
test_block(void)
{
	struct taskqueue *tq;
	struct ctask ct[4], hold;
	u_int i;

	tq_make(&tq, 1, false);
	for (i = 0; i < __arraycount(ct); i++)
		ctask_init(&ct[i], 0, i, NULL);
	ctask_init(&hold, 0, 9, NULL);
	hold.delay = hz / 5 + 2;

	/*
	 * The thread is idle once a drain has returned.  Tasks enqueued
	 * under a block do not wake it.
	 */
	CHECK(taskqueue_enqueue(tq, &ct[0].task) == 0);
	taskqueue_drain(tq, &ct[0].task);
	CHECK(ct[0].runs == 1);
	taskqueue_block(tq);
	for (i = 0; i < __arraycount(ct); i++)
		CHECK(taskqueue_enqueue(tq, &ct[i].task) == 0);
	nap(5);
	for (i = 0; i < __arraycount(ct); i++) {
		CHECK(ct[i].runs == (i == 0));
		CHECK(taskqueue_poll_is_busy(tq, &ct[i].task));
	}
	taskqueue_unblock(tq);
	taskqueue_drain_all(tq);
	for (i = 0; i < __arraycount(ct); i++)
		CHECK(ct[i].runs == 1 + (i == 0));

	/* Running the queue by hand is not held back. */
	taskqueue_block(tq);
	CHECK(taskqueue_enqueue(tq, &ct[0].task) == 0);
	taskqueue_run(tq);
	CHECK(ct[0].runs == 3);
	taskqueue_unblock(tq);

	/*
	 * Block, drain, unblock.  A task queued behind one that runs:
	 * the thread is at work and takes it, block or not.
	 */
	CHECK(taskqueue_enqueue(tq, &hold.task) == 0);
	while (hold.started == 0)
		nap(1);
	CHECK(taskqueue_enqueue(tq, &ct[1].task) == 0);
	taskqueue_block(tq);
	CHECK(ct[1].runs == 1);
	taskqueue_drain(tq, &ct[1].task);
	CHECK(hold.runs == 1);
	CHECK(ct[1].runs == 2);
	taskqueue_unblock(tq);

	/* The same for the task that runs. */
	CHECK(taskqueue_enqueue(tq, &hold.task) == 0);
	while (hold.started == 1)
		nap(1);
	taskqueue_block(tq);
	CHECK(hold.runs == 1);
	taskqueue_drain(tq, &hold.task);
	CHECK(hold.runs == 2);
	taskqueue_unblock(tq);

	/* And for a task enqueued under the block while the thread works. */
	CHECK(taskqueue_enqueue(tq, &hold.task) == 0);
	while (hold.started == 2)
		nap(1);
	taskqueue_block(tq);
	CHECK(taskqueue_enqueue(tq, &ct[2].task) == 0);
	taskqueue_drain(tq, &ct[2].task);
	CHECK(hold.runs == 3);
	CHECK(ct[2].runs == 2);
	taskqueue_unblock(tq);

	/* Freeing a blocked queue runs what is on it. */
	taskqueue_drain_all(tq);
	taskqueue_block(tq);
	CHECK(taskqueue_enqueue(tq, &ct[3].task) == 0);
	taskqueue_free(tq);
	CHECK(ct[3].runs == 2);
	return NULL;
}

/*
 * Drain waits for a running task; cancel reports one as busy; an
 * enqueue during the run makes the task run again.
 */
static const char *
test_drain(void)
{
	struct taskqueue *tq;
	struct ctask ct, ct2;
	u_int pend;
	int i;

	tq_make(&tq, 2, false);
	ctask_init(&ct, 0, 0, NULL);
	ctask_init(&ct2, 0, 1, NULL);
	ct.delay = hz / 2;

	CHECK(taskqueue_enqueue(tq, &ct.task) == 0);
	for (i = 0; i < 10 * hz && ct.task.ta_pending != 0; i++)
		nap(1);
	CHECK(ct.task.ta_pending == 0);
	CHECK(ct.runs == 0);			/* asleep in its function */
	CHECK(taskqueue_poll_is_busy(tq, &ct.task));
	pend = 99;
	CHECK(taskqueue_cancel(tq, &ct.task, &pend) == EBUSY);
	CHECK(pend == 0);
	CHECK(taskqueue_enqueue_flags(tq, &ct.task,
	    TASKQUEUE_FAIL_IF_CANCELING) == ECANCELED);
	CHECK(taskqueue_enqueue(tq, &ct.task) == 0);
	taskqueue_drain(tq, &ct.task);
	CHECK(ct.runs == 2 && ct.pending == 2);

	/* drain_all: what is queued and what runs, on both threads. */
	ct.delay = 5;
	ct2.delay = 5;
	CHECK(taskqueue_enqueue(tq, &ct.task) == 0);
	CHECK(taskqueue_enqueue(tq, &ct2.task) == 0);
	taskqueue_drain_all(tq);
	CHECK(ct.runs == 3 && ct2.runs == 1);

	taskqueue_free(tq);
	return NULL;
}

/*
 * A drain of a queued task returns when the task is cancelled.
 */
struct drainer {
	struct taskqueue	*tq;
	struct task		*task;
	volatile u_int		done;
};

static void
drainer_thread(void *arg)
{
	struct drainer *d = arg;

	taskqueue_drain(d->tq, d->task);
	atomic_store_release(&d->done, 1);
	kthread_exit(0);
}

static const char *
test_drain_cancel(void)
{
	struct taskqueue *tq;
	struct ctask ct;
	struct drainer d;
	struct lwp *l;
	u_int pend;
	int i;

	tq_make(&tq, 1, false);
	ctask_init(&ct, 0, 0, NULL);
	taskqueue_block(tq);
	CHECK(taskqueue_enqueue(tq, &ct.task) == 0);
	d.tq = tq;
	d.task = &ct.task;
	d.done = 0;
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    NULL, drainer_thread, &d, &l, "tqdrainer") == 0);
	nap(hz / 10);
	CHECK(atomic_load_acquire(&d.done) == 0);
	CHECK(taskqueue_cancel(tq, &ct.task, &pend) == 0);
	CHECK(pend == 1);
	for (i = 0; i < 10 * hz && atomic_load_acquire(&d.done) == 0; i++)
		nap(1);
	CHECK(atomic_load_acquire(&d.done) == 1);
	(void)kthread_join(l);
	taskqueue_unblock(tq);
	taskqueue_free(tq);
	CHECK(ct.runs == 0);
	return NULL;
}

/*
 * Quiesce waits for a task that enqueues itself a number of times.
 */
struct requeue {
	struct task		task;
	struct taskqueue	*tq;
	int			left;
	int			runs;
};

static void
requeue_fn(void *arg, int pending)
{
	struct requeue *r = arg;

	r->runs++;
	nap(1);
	if (--r->left > 0)
		taskqueue_enqueue(r->tq, &r->task);
}

static const char *
test_quiesce(void)
{
	struct taskqueue *tq;
	struct requeue r;

	tq_make(&tq, 1, false);
	r.tq = tq;
	r.left = 20;
	r.runs = 0;
	TASK_INIT(&r.task, 0, requeue_fn, &r);
	CHECK(taskqueue_enqueue(tq, &r.task) == 0);
	taskqueue_quiesce(tq);
	CHECK(r.runs == 20 && r.left == 0);
	taskqueue_free(tq);
	return NULL;
}

/*
 * Timeout tasks.
 */
static void
ttask_fn(void *arg, int pending)
{
	struct ctask *ct = arg;

	if (ct->runs == 0)
		nanouptime(&ct->when);
	atomic_add_int(&ct->pending, pending);
	atomic_inc_uint(&ct->runs);
}

static const char *
test_timeout_on(bool fast)
{
	struct taskqueue *tq;
	struct timeout_task tt;
	struct ctask ct;
	struct timespec ts0, ts1;
	u_int pend;
	int i, t0;

	tq_make(&tq, 1, fast);
	memset(&ct, 0, sizeof(ct));
	TIMEOUT_TASK_INIT(tq, &tt, 0, ttask_fn, &ct);

	/*
	 * Not before its time, and then once.  By the clock, taken when
	 * the task runs, not by getticks(): a CPU counts the ticks of
	 * its callouts by its own clock interrupt, which is not in step
	 * with the one that getticks() counts by, and the first tick is
	 * a part of one.  That part is all that is allowed for.
	 */
	nanouptime(&ts0);
	CHECK(taskqueue_enqueue_timeout(tq, &tt, hz / 5) == 0);
	for (i = 0; i < 10 * hz && ct.runs == 0; i++)
		nap(1);
	CHECK(ct.runs == 1 && ct.pending == 1);
	timespecsub(&ct.when, &ts0, &ts1);
	CHECK(ts1.tv_sec > 0 ||
	    ts1.tv_nsec / 1000 >= (long)(hz / 5 - 1) * tick);

	/* Zero ticks: at once. */
	CHECK(taskqueue_enqueue_timeout(tq, &tt, 0) == 0);
	taskqueue_drain_timeout(tq, &tt);
	CHECK(ct.runs == 2);

	/* A cancelled timeout never fires, and counts as one pending. */
	CHECK(taskqueue_enqueue_timeout(tq, &tt, 100 * hz) == 0);
	CHECK(taskqueue_enqueue_timeout(tq, &tt, hz / 10) == 1);
	pend = 99;
	CHECK(taskqueue_cancel_timeout(tq, &tt, &pend) == 0);
	CHECK(pend == 1);
	nap(hz / 5);
	CHECK(ct.runs == 2);
	CHECK(taskqueue_cancel_timeout(tq, &tt, &pend) == 0);
	CHECK(pend == 0);

	/*
	 * Negative ticks arm a timeout that is not armed and leave an
	 * armed one alone.
	 */
	t0 = getticks();
	CHECK(taskqueue_enqueue_timeout(tq, &tt, -(hz / 10)) == 0);
	CHECK(taskqueue_enqueue_timeout(tq, &tt, -(100 * hz)) == 1);
	for (i = 0; i < 10 * hz && ct.runs == 2; i++)
		nap(1);
	CHECK(ct.runs == 3);
	CHECK(getticks() - t0 < 50 * hz);

	/* Draining stops a timeout that has not fired. */
	CHECK(taskqueue_enqueue_timeout(tq, &tt, 100 * hz) == 0);
	taskqueue_drain_timeout(tq, &tt);
	CHECK(ct.runs == 3);
	CHECK(taskqueue_cancel_timeout(tq, &tt, &pend) == 0);
	CHECK(pend == 0);

	/* Freeing the queue waits for an armed timeout and runs it. */
	CHECK(taskqueue_enqueue_timeout(tq, &tt, hz / 10) == 0);
	taskqueue_free(tq);
	CHECK(ct.runs == 4);
	return NULL;
}

static const char *
test_timeout(void)
{

	return test_timeout_on(false);
}

static const char *
test_timeout_fast(void)
{

	return test_timeout_on(true);
}

/*
 * The system's queues, the thread callbacks and taskqueue_member().
 */
struct member {
	struct task		task;
	struct taskqueue	*tq;
	struct lwp		*l;
	int			member;
	int			softint;
};

static void
member_fn(void *arg, int pending)
{
	struct member *m = arg;

	m->l = curlwp;
	m->member = taskqueue_member(m->tq, curlwp);
	m->softint = (curlwp->l_pflag & LP_INTR) != 0;
}

static void
count_cb(void *arg)
{

	atomic_inc_uint(arg);
}

static const char *
test_system(void)
{
	struct taskqueue *tq, *sys[4];
	struct member m;
	u_int ninit = 0, nfini = 0;
	u_int i;

	sys[0] = taskqueue_thread;
	sys[1] = taskqueue_swi;
	sys[2] = taskqueue_swi_giant;
	sys[3] = taskqueue_fast;
	for (i = 0; i < __arraycount(sys); i++) {
		CHECK(sys[i] != NULL);
		memset(&m, 0, sizeof(m));
		m.tq = sys[i];
		TASK_INIT(&m.task, 0, member_fn, &m);
		CHECK(taskqueue_enqueue(sys[i], &m.task) == 0);
		taskqueue_drain(sys[i], &m.task);
		CHECK(m.l != NULL);
		CHECK(m.member == (i == 0));
		CHECK(m.softint == (i != 0));
		CHECK(!taskqueue_member(sys[i], curlwp));
	}

	tq = taskqueue_create("tqtest", M_WAITOK, taskqueue_thread_enqueue,
	    &tq);
	CHECK(tq != NULL);
	taskqueue_set_callback(tq, TASKQUEUE_CALLBACK_TYPE_INIT, count_cb,
	    &ninit);
	taskqueue_set_callback(tq, TASKQUEUE_CALLBACK_TYPE_SHUTDOWN, count_cb,
	    &nfini);
	CHECK(taskqueue_start_threads(&tq, 0, PRI_NONE, "x") == EINVAL);
	CHECK(taskqueue_start_threads(&tq, 3, PRI_NONE, "tqtest%d", 7) == 0);
	memset(&m, 0, sizeof(m));
	m.tq = tq;
	TASK_INIT(&m.task, 0, member_fn, &m);
	CHECK(taskqueue_enqueue(tq, &m.task) == 0);
	taskqueue_drain(tq, &m.task);
	CHECK(m.member && !m.softint);
	taskqueue_free(tq);
	CHECK(ninit == 3 && nfini == 3);

	/* A queue without threads or tasks can be freed. */
	tq = taskqueue_create_fast("tqtest", M_NOWAIT,
	    taskqueue_thread_enqueue, &tq);
	CHECK(tq != NULL);
	taskqueue_free(tq);
	return NULL;
}

/*
 * The threads of a queue started with a CPU set run its callbacks and
 * tasks on the CPUs of the set only.  Where the kernel cannot place
 * threads, they run all the same.
 */
struct where {
	struct task	task;
	u_int		target;
	volatile u_int	runs;
	volatile u_int	elsewhere;
};

static void
where_fn(void *arg, int pending)
{
	struct where *w = arg;

	if (cpu_index(curcpu()) != w->target)
		atomic_inc_uint(&w->elsewhere);
	atomic_inc_uint(&w->runs);
	nap(1);
}

static void
where_cb(void *arg)
{
	struct where *w = arg;

	if (cpu_index(curcpu()) != w->target)
		atomic_inc_uint(&w->elsewhere);
}

static const char *
test_cpuset(void)
{
	struct taskqueue *tq;
	struct where w[4];
	struct cpu_info *ci, *target = NULL;
	CPU_INFO_ITERATOR cii;
	kcpuset_t *set;
	bool placed;
	u_int i, r;
	int error;

	/* The last CPU that is online and in no processor set. */
	for (CPU_INFO_FOREACH(cii, ci)) {
		if ((ci->ci_schedstate.spc_flags & SPCF_OFFLINE) == 0 &&
		    ci->ci_schedstate.spc_psid == PS_NONE)
			target = ci;
	}
	CHECK(target != NULL);
	kcpuset_create(&set, true);
	kcpuset_set(set, cpu_index(target));

	/* Can this kernel place threads at all? */
	error = lwp_setaffinity(curlwp, set);
	placed = (error == 0);
	if (placed) {
		yield();
		CHECK(curcpu() == target);
		CHECK(lwp_setaffinity(curlwp, NULL) == 0);
	} else
		CHECK(error == EOPNOTSUPP);

	memset(w, 0, sizeof(w));
	tq = taskqueue_create("tqtest", M_WAITOK, taskqueue_thread_enqueue,
	    &tq);
	w[0].target = cpu_index(target);
	taskqueue_set_callback(tq, TASKQUEUE_CALLBACK_TYPE_INIT, where_cb,
	    &w[0]);
	taskqueue_set_callback(tq, TASKQUEUE_CALLBACK_TYPE_SHUTDOWN, where_cb,
	    &w[0]);
	for (i = 0; i < __arraycount(w); i++) {
		w[i].target = cpu_index(target);
		TASK_INIT(&w[i].task, 0, where_fn, &w[i]);
		/* Tasks that wait for the threads to come up. */
		CHECK(taskqueue_enqueue(tq, &w[i].task) == 0);
	}
	CHECK(taskqueue_start_threads_cpuset(&tq, 0, PRI_NONE, set,
	    "x") == EINVAL);
	CHECK(taskqueue_start_threads_cpuset(&tq, 3, PRI_NONE, set,
	    "tqtest") == 0);
	/* The set was copied. */
	kcpuset_destroy(set);
	for (r = 0; r < 20; r++) {
		for (i = 0; i < __arraycount(w); i++)
			taskqueue_enqueue(tq, &w[i].task);
		nap(1);
	}
	taskqueue_free(tq);
	for (i = 0; i < __arraycount(w); i++) {
		CHECK(w[i].runs > 0);
		if (placed)
			CHECK(w[i].elsewhere == 0);
	}
	return NULL;
}

/*
 * A queue with several threads runs several tasks at once.
 */
struct meet {
	struct task	task[2];
	kmutex_t	lock;
	kcondvar_t	cv;
	int		inside;
	bool		met;
};

static void
meet_fn(void *arg, int pending)
{
	struct meet *m = arg;
	int i;

	mutex_enter(&m->lock);
	if (++m->inside == 2) {
		m->met = true;
		cv_broadcast(&m->cv);
	}
	for (i = 0; i < 20 && !m->met; i++)
		cv_timedwait(&m->cv, &m->lock, hz / 2);
	m->inside--;
	mutex_exit(&m->lock);
}

static const char *
test_parallel(void)
{
	struct taskqueue *tq;
	struct meet m;

	memset(&m, 0, sizeof(m));
	mutex_init(&m.lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&m.cv, "tqmeet");
	tq_make(&tq, 2, false);
	TASK_INIT(&m.task[0], 0, meet_fn, &m);
	TASK_INIT(&m.task[1], 0, meet_fn, &m);
	CHECK(taskqueue_enqueue(tq, &m.task[0]) == 0);
	CHECK(taskqueue_enqueue(tq, &m.task[1]) == 0);
	taskqueue_drain_all(tq);
	CHECK(m.met);
	taskqueue_free(tq);
	cv_destroy(&m.cv);
	mutex_destroy(&m.lock);
	return NULL;
}

/*
 * Stress: threads enqueue, cancel, drain, block and unblock a few
 * shared tasks and timeout tasks on one queue.  Every enqueue that
 * was accepted is accounted for: a run reported it as pending, or a
 * cancel did.
 */
#define	STRESS_TASKS	4
#define	STRESS_TTASKS	3

struct stress {
	struct taskqueue	*tq;
	struct ctask		ct[STRESS_TASKS];
	struct timeout_task	tt[STRESS_TTASKS];
	struct ctask		ttc[STRESS_TTASKS];
	volatile u_int		enq;		/* accepted enqueues */
	volatile u_int		cancelled;	/* pending counts cancelled */
	volatile u_int		tenq;		/* timeout requests */
	volatile u_int		tcancelled;
	u_int			running;	/* stress threads */
	kmutex_t		lock;
	kcondvar_t		cv;
	int			loops;
};

static void
stress_thread(void *arg)
{
	struct stress *s = arg;
	struct ctask *ct;
	u_int pend, r;
	int i, n;

	for (i = 0; i < s->loops; i++) {
		r = cprng_fast32();
		ct = &s->ct[r % STRESS_TASKS];
		n = (r >> 8) % STRESS_TTASKS;
		switch ((r >> 16) % 16) {
		case 0: case 1: case 2: case 3: case 4: case 5:
			if (taskqueue_enqueue(s->tq, &ct->task) == 0)
				atomic_inc_uint(&s->enq);
			break;
		case 6:
			if (taskqueue_enqueue_flags(s->tq, &ct->task,
			    TASKQUEUE_FAIL_IF_PENDING |
			    TASKQUEUE_FAIL_IF_CANCELING) == 0)
				atomic_inc_uint(&s->enq);
			break;
		case 7: case 8:
			(void)taskqueue_cancel(s->tq, &ct->task, &pend);
			atomic_add_int(&s->cancelled, pend);
			break;
		case 9:
			taskqueue_drain(s->tq, &ct->task);
			break;
		case 10: case 11:
			atomic_inc_uint(&s->tenq);
			(void)taskqueue_enqueue_timeout(s->tq, &s->tt[n],
			    (r >> 20) % 3);
			break;
		case 12:
			(void)taskqueue_cancel_timeout(s->tq, &s->tt[n],
			    &pend);
			atomic_add_int(&s->tcancelled, pend);
			break;
		case 13:
			taskqueue_block(s->tq);
			if (((r >> 24) & 15) == 0)
				nap(1);
			else if ((r >> 24) & 1)
				yield();
			taskqueue_unblock(s->tq);
			break;
		case 14:
			if (((r >> 24) & 7) == 0)
				taskqueue_drain_all(s->tq);
			break;
		case 15:
			yield();
			break;
		}
		/* A rump kernel does not preempt: let the others run. */
		if ((i & 255) == 0)
			nap(1);
	}

	mutex_enter(&s->lock);
	s->running--;
	cv_broadcast(&s->cv);
	mutex_exit(&s->lock);
	kthread_exit(0);
}

static const char *
test_stress_on(bool fast, int nthreads, int loops)
{
	struct stress *s;
	u_int i, pend, ran, tran;
	int error;

	s = kmem_zalloc(sizeof(*s), KM_SLEEP);
	mutex_init(&s->lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&s->cv, "tqstress");
	s->loops = loops;
	tq_make(&s->tq, 4, fast);
	for (i = 0; i < STRESS_TASKS; i++)
		ctask_init(&s->ct[i], i & 1, i, NULL);
	for (i = 0; i < STRESS_TTASKS; i++)
		TIMEOUT_TASK_INIT(s->tq, &s->tt[i], 0, ttask_fn, &s->ttc[i]);

	s->running = nthreads;
	for (i = 0; i < (u_int)nthreads; i++) {
		error = kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL,
		    stress_thread, s, NULL, "tqstress%u", i);
		if (error)
			panic("kthread_create: %d", error);
	}
	mutex_enter(&s->lock);
	while (s->running != 0)
		cv_wait(&s->cv, &s->lock);
	mutex_exit(&s->lock);

	/* Another thread's block may have been lifted by a third. */
	taskqueue_unblock(s->tq);
	for (i = 0; i < STRESS_TTASKS; i++) {
		(void)taskqueue_cancel_timeout(s->tq, &s->tt[i], &pend);
		s->tcancelled += pend;
		taskqueue_drain_timeout(s->tq, &s->tt[i]);
	}
	taskqueue_quiesce(s->tq);
	taskqueue_free(s->tq);

	ran = 0;
	for (i = 0; i < STRESS_TASKS; i++) {
		CHECK(s->ct[i].runs <= s->ct[i].pending);
		ran += s->ct[i].pending;
	}
	CHECK(s->enq == ran + s->cancelled);
	CHECK(ran != 0);
	/*
	 * A timeout stands for one or more requests, so only bounds
	 * hold: nothing ran or was cancelled that was not asked for.
	 */
	tran = 0;
	for (i = 0; i < STRESS_TTASKS; i++)
		tran += s->ttc[i].pending;
	CHECK(tran + s->tcancelled <= s->tenq);
	CHECK(tran != 0);

	cv_destroy(&s->cv);
	mutex_destroy(&s->lock);
	kmem_free(s, sizeof(*s));
	return NULL;
}

static const char *
test_stress(void)
{

	return test_stress_on(false, 8, 20000);
}

static const char *
test_stress_fast(void)
{

	return test_stress_on(true, 8, 20000);
}

/*
 * Tasks enqueued before the queue is freed have run when
 * taskqueue_free() returns.
 */
static const char *
test_free_runs(void)
{
	struct taskqueue *tq;
	struct ctask ct[8];
	u_int i, round;

	for (round = 0; round < 200; round++) {
		tq_make(&tq, 1 + round % 3, (round & 1) != 0);
		for (i = 0; i < __arraycount(ct); i++) {
			ctask_init(&ct[i], i % 3, i, NULL);
			CHECK(taskqueue_enqueue(tq, &ct[i].task) == 0);
		}
		taskqueue_free(tq);
		for (i = 0; i < __arraycount(ct); i++)
			CHECK(ct[i].runs == 1);
	}
	return NULL;
}

const struct taskqueue_test taskqueue_tests[] = {
	{ "basic",		test_basic },
	{ "basic_fast",		test_basic_fast },
	{ "priority",		test_priority },
	{ "block",		test_block },
	{ "drain",		test_drain },
	{ "drain_cancel",	test_drain_cancel },
	{ "quiesce",		test_quiesce },
	{ "timeout",		test_timeout },
	{ "timeout_fast",	test_timeout_fast },
	{ "system",		test_system },
	{ "cpuset",		test_cpuset },
	{ "parallel",		test_parallel },
	{ "free_runs",		test_free_runs },
	{ "stress",		test_stress },
	{ "stress_fast",	test_stress_fast },
	{ NULL,			NULL },
};

const char *
taskqueue_test_run(const char *name)
{
	const struct taskqueue_test *t;

	for (t = taskqueue_tests; t->name != NULL; t++) {
		if (strcmp(t->name, name) == 0)
			return t->fn();
	}
	return "no such test";
}

void
rumptest_taskqueue(const char *name)
{
	const char *msg;

	msg = taskqueue_test_run(name);
	if (msg != NULL)
		panic("taskqueue test %s: %s", name, msg);
}
