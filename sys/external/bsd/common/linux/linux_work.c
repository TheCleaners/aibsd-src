/*	$NetBSD: linux_work.c,v 1.61 2022/04/09 23:43:31 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_work.c,v 1.61 2022/04/09 23:43:31 riastradh Exp $");

#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/callout.h>
#include <sys/condvar.h>
#include <sys/errno.h>
#include <sys/kmem.h>
#include <sys/kernel.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#ifndef _MODULE
#include <sys/once.h>
#include <sys/stdarg.h>
#endif
#include <sys/queue.h>
#include <sys/sched.h>
#include <sys/sdt.h>

#include <linux/workqueue.h>

TAILQ_HEAD(work_head, work_struct);
TAILQ_HEAD(dwork_head, delayed_work);

/*
 * A worker thread.  On Linux a work function may wait for other work on
 * its own queue, as long as max_active allows: when a worker sleeps
 * another one goes on.  So here too: there is a worker for whatever is
 * queued, up to that limit.  An ordered queue has one, always.
 */
struct linux_worker {
	struct workqueue_struct	*wk_wq;
	struct work_struct	*wk_work;	/* what it runs, or NULL */
	void			(*wk_func)(struct work_struct *);
	uint64_t		wk_seq;		/* that one's work_seq */
	struct lwp		*wk_lwp;
	TAILQ_ENTRY(linux_worker) wk_entry;
};
TAILQ_HEAD(worker_head, linux_worker);

struct workqueue_struct {
	char			wq_namebuf[32];
	kmutex_t		wq_lock;
	kcondvar_t		wq_cv;	    /* workers, for work */
	kcondvar_t		wq_donecv;  /* others, for workers and RCU */
	struct dwork_head	wq_delayed; /* delayed work scheduled */
	struct work_head	wq_rcu;	    /* RCU work scheduled */
	struct work_head	wq_queue;   /* work to run */
	struct work_head	wq_dqueue;  /* delayed work to run now */
	struct worker_head	wq_workers;
	struct worker_head	wq_exited;  /* to be joined */
	unsigned		wq_nworkers;
	unsigned		wq_nidle;   /* waiting for work */
	unsigned		wq_max;	    /* most workers */
	int			wq_flags;
	bool			wq_dying;
	uint64_t		wq_seq;	    /* work_seq of the latest */
	uint64_t		wq_stuck;   /* manager: that of the first */
	const char		*wq_name;

	/* workqueue_manager.wm_lock */
	bool			wq_asked;   /* on wm_queues */
	TAILQ_ENTRY(workqueue_struct) wq_askentry;
};

/*
 * The thread that makes workers, and joins those that have gone: whoever
 * queues work may not sleep.  Lock order: wq_lock, wm_lock.
 */
static struct {
	kmutex_t		wm_lock;
	kcondvar_t		wm_cv;
	TAILQ_HEAD(, workqueue_struct) wm_queues;
	struct workqueue_struct	*wm_current;
	bool			wm_dying;
	struct lwp		*wm_lwp;
} workqueue_manager;

/* A worker that is not the only one goes after so long without work. */
unsigned linux_worker_idle_ms __read_mostly = 30 * 1000;

static void __dead	linux_workqueue_thread(void *);
static void __dead	linux_workqueue_manager(void *);
static int		worker_create(struct workqueue_struct *);
static void		work_dequeue(struct workqueue_struct *,
			    struct work_head *, struct work_struct *);
static void		worker_wake(struct workqueue_struct *);
static void		work_enqueue(struct workqueue_struct *,
			    struct work_head *, struct work_struct *);
static struct work_struct *
			work_next(struct workqueue_struct *,
			    struct work_head **);
static struct linux_worker *
			work_worker(struct workqueue_struct *,
			    const struct work_struct *);
static void		workers_join(struct workqueue_struct *);
static bool		wait_for_work(struct workqueue_struct *,
			    struct work_struct *, uint64_t);
static void		linux_workqueue_timeout(void *);
static bool		work_claimed(struct work_struct *,
			    struct workqueue_struct *);
static struct workqueue_struct *
			work_queue(struct work_struct *);
static bool		acquire_work(struct work_struct *,
			    struct workqueue_struct *);
static void		release_work(struct work_struct *,
			    struct workqueue_struct *);
static bool		cancel_work_wait(struct work_struct *);
static bool		cancel_delayed_work_wait(struct delayed_work *);
static void		unclaim_work(struct work_struct *,
			    struct workqueue_struct *, bool);
static void		wait_for_current_work(struct work_struct *,
			    struct workqueue_struct *);
static void		dw_callout_init(struct workqueue_struct *,
			    struct delayed_work *);
static void		dw_callout_destroy(struct workqueue_struct *,
			    struct delayed_work *);
static void		cancel_delayed_work_done(struct workqueue_struct *,
			    struct delayed_work *);

SDT_PROBE_DEFINE2(sdt, linux, work, acquire,
    "struct work_struct *"/*work*/, "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE2(sdt, linux, work, release,
    "struct work_struct *"/*work*/, "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE2(sdt, linux, work, queue,
    "struct work_struct *"/*work*/, "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE2(sdt, linux, work, rcu,
    "struct rcu_work *"/*work*/, "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE2(sdt, linux, work, cancel,
    "struct work_struct *"/*work*/, "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE3(sdt, linux, work, schedule,
    "struct delayed_work *"/*dw*/, "struct workqueue_struct *"/*wq*/,
    "unsigned long"/*ticks*/);
SDT_PROBE_DEFINE2(sdt, linux, work, timer,
    "struct delayed_work *"/*dw*/, "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE2(sdt, linux, work, wait__start,
    "struct delayed_work *"/*dw*/, "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE2(sdt, linux, work, wait__done,
    "struct delayed_work *"/*dw*/, "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE2(sdt, linux, work, run,
    "struct work_struct *"/*work*/, "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE2(sdt, linux, work, done,
    "struct work_struct *"/*work*/, "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE2(sdt, linux, work, worker__start,
    "struct workqueue_struct *"/*wq*/, "unsigned"/*nworkers*/);
SDT_PROBE_DEFINE2(sdt, linux, work, worker__exit,
    "struct workqueue_struct *"/*wq*/, "unsigned"/*nworkers*/);
SDT_PROBE_DEFINE1(sdt, linux, work, flush__self,
    "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE1(sdt, linux, work, flush__start,
    "struct workqueue_struct *"/*wq*/);
SDT_PROBE_DEFINE1(sdt, linux, work, flush__done,
    "struct workqueue_struct *"/*wq*/);

static specificdata_key_t workqueue_key __read_mostly;

struct workqueue_struct	*system_highpri_wq __read_mostly;
struct workqueue_struct	*system_long_wq __read_mostly;
struct workqueue_struct	*system_power_efficient_wq __read_mostly;
struct workqueue_struct	*system_unbound_wq __read_mostly;
struct workqueue_struct	*system_wq __read_mostly;

static inline uintptr_t
atomic_cas_uintptr(volatile uintptr_t *p, uintptr_t old, uintptr_t new)
{

	return (uintptr_t)atomic_cas_ptr(p, (void *)old, (void *)new);
}


/*
 * Arm dw's callout ticks from now, and record when it will fire where
 * Linux code looks for it (dw->timer.expires).
 */
static void
dw_callout_schedule(struct delayed_work *dw, int ticks)
{

	dw->timer.expires = getticks() + (unsigned long)ticks;
	callout_schedule(&dw->dw_callout, ticks);
}
static void
workqueue_manager_fini(void)
{

	if (workqueue_manager.wm_lwp != NULL) {
		mutex_enter(&workqueue_manager.wm_lock);
		workqueue_manager.wm_dying = true;
		cv_broadcast(&workqueue_manager.wm_cv);
		mutex_exit(&workqueue_manager.wm_lock);
		(void)kthread_join(workqueue_manager.wm_lwp);
		workqueue_manager.wm_lwp = NULL;
	}
	KASSERT(TAILQ_EMPTY(&workqueue_manager.wm_queues));
	cv_destroy(&workqueue_manager.wm_cv);
	mutex_destroy(&workqueue_manager.wm_lock);
}

/*
 * linux_workqueue_init()
 *
 *	Initialize the Linux workqueue subsystem.  Return 0 on success,
 *	NetBSD error on failure.
 */
static int
linux_workqueue_init0(void)
{
	int error;

	/* A second start would set up locks and threads in use. */
	KASSERTMSG(workqueue_manager.wm_lwp == NULL,
	    "Linux work queues started twice");

	error = lwp_specific_key_create(&workqueue_key, NULL);
	if (error)
		return error;

	mutex_init(&workqueue_manager.wm_lock, MUTEX_DEFAULT, IPL_VM);
	cv_init(&workqueue_manager.wm_cv, "lnxwqmgr");
	TAILQ_INIT(&workqueue_manager.wm_queues);
	workqueue_manager.wm_current = NULL;
	workqueue_manager.wm_dying = false;
	error = kthread_create(PRI_NONE,
	    KTHREAD_MPSAFE|KTHREAD_TS|KTHREAD_MUSTJOIN, NULL,
	    &linux_workqueue_manager, NULL, &workqueue_manager.wm_lwp,
	    "lnxwqmgr");
	if (error) {
		workqueue_manager.wm_lwp = NULL;
		goto out;
	}

	system_highpri_wq = alloc_workqueue("lnxhipwq", 0, 0);
	if (system_highpri_wq == NULL) {
		error = ENOMEM;
		goto out;
	}

	system_long_wq = alloc_workqueue("lnxlngwq", 0, 0);
	if (system_long_wq == NULL) {
		error = ENOMEM;
		goto out;
	}

	system_power_efficient_wq = alloc_workqueue("lnxpwrwq", 0, 0);
	if (system_power_efficient_wq == NULL) {
		error = ENOMEM;
		goto out;
	}

	system_unbound_wq = alloc_workqueue("lnxubdwq", 0, 0);
	if (system_unbound_wq == NULL) {
		error = ENOMEM;
		goto out;
	}

	system_wq = alloc_workqueue("lnxsyswq", 0, 0);
	if (system_wq == NULL) {
		error = ENOMEM;
		goto out;
	}

	/* Success!  */
	error = 0;

out:	if (error) {
		if (system_highpri_wq)
			destroy_workqueue(system_highpri_wq);
		if (system_long_wq)
			destroy_workqueue(system_long_wq);
		if (system_power_efficient_wq)
			destroy_workqueue(system_power_efficient_wq);
		if (system_unbound_wq)
			destroy_workqueue(system_unbound_wq);
		if (system_wq)
			destroy_workqueue(system_wq);
		workqueue_manager_fini();
		lwp_specific_key_delete(workqueue_key);
	}

	return error;
}

/*
 * linux_workqueue_fini()
 *
 *	Destroy the Linux workqueue subsystem.  Never fails.
 */
static void
linux_workqueue_fini0(void)
{

	destroy_workqueue(system_wq);
	destroy_workqueue(system_unbound_wq);
	destroy_workqueue(system_power_efficient_wq);
	destroy_workqueue(system_long_wq);
	destroy_workqueue(system_highpri_wq);
	workqueue_manager_fini();
	lwp_specific_key_delete(workqueue_key);
}

#ifndef _MODULE
static ONCE_DECL(linux_workqueue_init_once);
#endif

int
linux_workqueue_init(void)
{
#ifdef _MODULE
	return linux_workqueue_init0();
#else
	return INIT_ONCE(&linux_workqueue_init_once, &linux_workqueue_init0);
#endif
}

void
linux_workqueue_fini(void)
{
#ifdef _MODULE
	return linux_workqueue_fini0();
#else
	return FINI_ONCE(&linux_workqueue_init_once, &linux_workqueue_fini0);
#endif
}

/*
 * Workqueues
 */

/*
 * alloc_workqueue(fmt, flags, max_active, ...)
 *
 *	Create a workqueue named by the printf format.  max_active is
 *	the limit on work items in flight, 0 for the default; with 1
 *	they run in order.  (Linux counts per CPU, or per NUMA node.)
 *	Return NULL on failure, pointer to struct workqueue_struct
 *	object on success.
 */
struct workqueue_struct *
linux_alloc_workqueue_fmt(int flags, unsigned max_active, const char *fmt,
    ...)
{
	struct workqueue_struct *wq;
	const char *name;
	va_list va;
	int error;

	wq = kmem_zalloc(sizeof(*wq), KM_SLEEP);
	va_start(va, fmt);
	vsnprintf(wq->wq_namebuf, sizeof(wq->wq_namebuf), fmt, va);
	va_end(va);
	name = wq->wq_namebuf;

	mutex_init(&wq->wq_lock, MUTEX_DEFAULT, IPL_VM);
	cv_init(&wq->wq_cv, name);
	cv_init(&wq->wq_donecv, "lnxwork");
	TAILQ_INIT(&wq->wq_delayed);
	TAILQ_INIT(&wq->wq_rcu);
	TAILQ_INIT(&wq->wq_queue);
	TAILQ_INIT(&wq->wq_dqueue);
	TAILQ_INIT(&wq->wq_workers);
	TAILQ_INIT(&wq->wq_exited);
	wq->wq_max = max_active == 0 ? WQ_DFL_ACTIVE :
	    MIN(max_active, WQ_MAX_ACTIVE);
	wq->wq_flags = 0;
	wq->wq_dying = false;
	wq->wq_seq = 0;
	wq->wq_name = name;

	/* One is always there, even when there is no memory for more. */
	error = worker_create(wq);
	if (error)
		goto fail0;

	return wq;

fail0:	KASSERT(TAILQ_EMPTY(&wq->wq_dqueue));
	KASSERT(TAILQ_EMPTY(&wq->wq_queue));
	KASSERT(TAILQ_EMPTY(&wq->wq_rcu));
	KASSERT(TAILQ_EMPTY(&wq->wq_delayed));
	cv_destroy(&wq->wq_donecv);
	cv_destroy(&wq->wq_cv);
	mutex_destroy(&wq->wq_lock);
	kmem_free(wq, sizeof(*wq));
	return NULL;
}

/*
 * workers_join(wq)
 *
 *	Free the workers that have left.
 */
static void
workers_join(struct workqueue_struct *wq)
{
	struct linux_worker *wk;

	mutex_enter(&wq->wq_lock);
	while ((wk = TAILQ_FIRST(&wq->wq_exited)) != NULL) {
		TAILQ_REMOVE(&wq->wq_exited, wk, wk_entry);
		mutex_exit(&wq->wq_lock);
		(void)kthread_join(wk->wk_lwp);
		kmem_free(wk, sizeof(*wk));
		mutex_enter(&wq->wq_lock);
	}
	mutex_exit(&wq->wq_lock);
}

/*
 * destroy_workqueue(wq)
 *
 *	Destroy a workqueue created with wq.  Cancel any pending
 *	delayed work.  Wait for all queued work to complete.
 *
 *	May sleep.
 */
void
destroy_workqueue(struct workqueue_struct *wq)
{

	/*
	 * Cancel all delayed work.  We do this first because any
	 * delayed work that that has already timed out, which we can't
	 * cancel, may have queued new work.
	 */
	mutex_enter(&wq->wq_lock);
	while (!TAILQ_EMPTY(&wq->wq_delayed)) {
		struct delayed_work *const dw = TAILQ_FIRST(&wq->wq_delayed);

		KASSERT(work_queue(&dw->work) == wq);
		KASSERTMSG((dw->dw_state == DELAYED_WORK_SCHEDULED ||
			dw->dw_state == DELAYED_WORK_RESCHEDULED ||
			dw->dw_state == DELAYED_WORK_CANCELLED),
		    "delayed work %p in bad state: %d",
		    dw, dw->dw_state);

		/*
		 * Mark it cancelled and try to stop the callout before
		 * it starts.
		 *
		 * If it's too late and the callout has already begun
		 * to execute, then it will notice that we asked to
		 * cancel it and remove itself from the queue before
		 * returning.
		 *
		 * If we stopped the callout before it started,
		 * however, then we can safely destroy the callout and
		 * dissociate it from the workqueue ourselves.
		 */
		SDT_PROBE2(sdt, linux, work, cancel,  &dw->work, wq);
		dw->dw_state = DELAYED_WORK_CANCELLED;
		if (!callout_halt(&dw->dw_callout, &wq->wq_lock))
			cancel_delayed_work_done(wq, dw);
	}
	mutex_exit(&wq->wq_lock);

	/* Wait for all scheduled RCU work to complete.  */
	mutex_enter(&wq->wq_lock);
	while (!TAILQ_EMPTY(&wq->wq_rcu))
		cv_wait(&wq->wq_donecv, &wq->wq_lock);
	mutex_exit(&wq->wq_lock);

	/*
	 * At this point, no new work can be put on the queue.
	 */

	/* Tell the workers to exit once there is no work, and wait.  */
	mutex_enter(&wq->wq_lock);
	wq->wq_dying = true;
	cv_broadcast(&wq->wq_cv);
	while (wq->wq_nworkers > 0)
		cv_wait(&wq->wq_donecv, &wq->wq_lock);
	mutex_exit(&wq->wq_lock);

	/* The manager has nothing to do for it any more.  */
	mutex_enter(&workqueue_manager.wm_lock);
	if (wq->wq_asked) {
		TAILQ_REMOVE(&workqueue_manager.wm_queues, wq, wq_askentry);
		wq->wq_asked = false;
	}
	while (workqueue_manager.wm_current == wq)
		cv_wait(&workqueue_manager.wm_cv, &workqueue_manager.wm_lock);
	mutex_exit(&workqueue_manager.wm_lock);
	workers_join(wq);

	KASSERT(wq->wq_dying);
	KASSERT(wq->wq_flags == 0);
	KASSERT(!wq->wq_asked);
	KASSERT(wq->wq_nworkers == 0);
	KASSERT(TAILQ_EMPTY(&wq->wq_workers));
	KASSERT(TAILQ_EMPTY(&wq->wq_dqueue));
	KASSERT(TAILQ_EMPTY(&wq->wq_queue));
	KASSERT(TAILQ_EMPTY(&wq->wq_rcu));
	KASSERT(TAILQ_EMPTY(&wq->wq_delayed));
	cv_destroy(&wq->wq_donecv);
	cv_destroy(&wq->wq_cv);
	mutex_destroy(&wq->wq_lock);

	kmem_free(wq, sizeof(*wq));
}

/*
 * Work thread and callout
 */

/*
 * worker_create(wq)
 *
 *	Add a worker to wq.  May sleep.
 */
static int
worker_create(struct workqueue_struct *wq)
{
	struct linux_worker *wk;
	unsigned n;
	int error;

	wk = kmem_zalloc(sizeof(*wk), KM_SLEEP);
	wk->wk_wq = wq;

	mutex_enter(&wq->wq_lock);
	n = ++wq->wq_nworkers;
	TAILQ_INSERT_TAIL(&wq->wq_workers, wk, wk_entry);
	mutex_exit(&wq->wq_lock);

	error = kthread_create(PRI_NONE,
	    KTHREAD_MPSAFE|KTHREAD_TS|KTHREAD_MUSTJOIN, NULL,
	    &linux_workqueue_thread, wk, &wk->wk_lwp, "%s", wq->wq_name);
	if (error) {
		mutex_enter(&wq->wq_lock);
		TAILQ_REMOVE(&wq->wq_workers, wk, wk_entry);
		wq->wq_nworkers--;
		cv_broadcast(&wq->wq_donecv);
		mutex_exit(&wq->wq_lock);
		kmem_free(wk, sizeof(*wk));
		return error;
	}
	SDT_PROBE2(sdt, linux, work, worker__start,  wq, n);
	return 0;
}

/*
 * manager_ask(wq)
 *
 *	Have the manager look at wq.  Caller must hold wq's lock.
 */
static void
manager_ask(struct workqueue_struct *wq)
{

	KASSERT(mutex_owned(&wq->wq_lock));

	mutex_enter(&workqueue_manager.wm_lock);
	if (!wq->wq_asked) {
		wq->wq_asked = true;
		TAILQ_INSERT_TAIL(&workqueue_manager.wm_queues, wq,
		    wq_askentry);
		cv_broadcast(&workqueue_manager.wm_cv);
	}
	mutex_exit(&workqueue_manager.wm_lock);
}

/*
 * worker_wake(wq)
 *
 *	There is work on wq that nobody has taken yet: wake a worker
 *	for it, or have one made.  Caller must hold wq's lock.
 *
 *	A worker that was woken before and has not run yet still counts
 *	as idle.  It calls this for what it leaves.
 */
static void
worker_wake(struct workqueue_struct *wq)
{

	KASSERT(mutex_owned(&wq->wq_lock));

	if (wq->wq_nidle > 0)
		cv_signal(&wq->wq_cv);
	else if (wq->wq_nworkers < wq->wq_max)
		manager_ask(wq);
}

/*
 * manager_look(wq)
 *
 *	Join the workers of wq that have left, and make one if there is
 *	work for it.  True if it is to be looked at again in a while.
 */
static bool
manager_look(struct workqueue_struct *wq)
{
	const struct linux_worker *wk;
	const struct work_struct *work;
	unsigned awake = 0;
	bool wanted;

	workers_join(wq);

	mutex_enter(&wq->wq_lock);
	wanted = wq->wq_nidle == 0 && wq->wq_nworkers < wq->wq_max &&
	    (work = work_next(wq, NULL)) != NULL;
	if (wanted && work->work_seq != wq->wq_stuck) {
		/*
		 * More threads than CPUs are of use only to those that
		 * sleep.  l_stat may change under us, so this is only
		 * to wait a little: if the same work is still the
		 * first next time, it gets a worker in any case.
		 */
		wq->wq_stuck = work->work_seq;
		TAILQ_FOREACH(wk, &wq->wq_workers, wk_entry) {
			if (atomic_load_relaxed(&wk->wk_lwp->l_stat) !=
			    LSSLEEP)
				awake++;
		}
	}
	mutex_exit(&wq->wq_lock);

	if (!wanted)
		return false;
	return awake >= ncpu || worker_create(wq) != 0;
}

/*
 * linux_workqueue_manager(cookie)
 */
static void __dead
linux_workqueue_manager(void *cookie)
{
	struct workqueue_struct *wq;
	bool again;

	mutex_enter(&workqueue_manager.wm_lock);
	for (;;) {
		wq = TAILQ_FIRST(&workqueue_manager.wm_queues);
		if (wq == NULL) {
			if (workqueue_manager.wm_dying)
				break;
			cv_wait(&workqueue_manager.wm_cv,
			    &workqueue_manager.wm_lock);
			continue;
		}
		TAILQ_REMOVE(&workqueue_manager.wm_queues, wq, wq_askentry);
		wq->wq_asked = false;
		workqueue_manager.wm_current = wq;
		mutex_exit(&workqueue_manager.wm_lock);

		again = manager_look(wq);
		if (again) {
			mutex_enter(&wq->wq_lock);
			manager_ask(wq);
			mutex_exit(&wq->wq_lock);
		}

		mutex_enter(&workqueue_manager.wm_lock);
		workqueue_manager.wm_current = NULL;
		cv_broadcast(&workqueue_manager.wm_cv);
		if (again) {
			mutex_exit(&workqueue_manager.wm_lock);
			kpause("lnxwqmgr", false, 1, NULL);
			mutex_enter(&workqueue_manager.wm_lock);
		}
	}
	mutex_exit(&workqueue_manager.wm_lock);

	kthread_exit(0);
}

/*
 * work_enqueue(wq, q, work)
 *
 *	Put work, claimed by wq, on q to be run, and see to it that
 *	somebody runs it.  Caller must hold wq's lock.
 */
static void
work_enqueue(struct workqueue_struct *wq, struct work_head *q,
    struct work_struct *work)
{

	KASSERT(work_claimed(work, wq));

	work->work_seq = ++wq->wq_seq;
	TAILQ_INSERT_TAIL(q, work, work_entry);
	SDT_PROBE2(sdt, linux, work, queue,  work, wq);
	worker_wake(wq);
}

/*
 * work_dequeue(wq, q, work)
 *
 *	Take work off q, not to be run: who waits for it, or for the
 *	queue, need not any longer.  Caller must hold wq's lock.
 */
static void
work_dequeue(struct workqueue_struct *wq, struct work_head *q,
    struct work_struct *work)
{

	KASSERT(work_claimed(work, wq));

	TAILQ_REMOVE(q, work, work_entry);
	cv_broadcast(&wq->wq_donecv);
}

/*
 * work_worker(wq, work)
 *
 *	The worker that runs work, or NULL.  Does not dereference work.
 *	Caller must hold wq's lock.
 */
static struct linux_worker *
work_worker(struct workqueue_struct *wq, const struct work_struct *work)
{
	struct linux_worker *wk;

	KASSERT(mutex_owned(&wq->wq_lock));

	TAILQ_FOREACH(wk, &wq->wq_workers, wk_entry) {
		if (wk->wk_work == work)
			return wk;
	}
	return NULL;
}

/*
 * work_next(wq, qp)
 *
 *	The work that was queued first of all that can be run now, and
 *	the list it is on; or NULL.  Work that is running is not run by
 *	a second worker at the same time: the first one finds it when
 *	it is done.  Other work at the address of work that has freed
 *	itself is told apart by its function, as on Linux.
 *
 *	Caller must hold wq's lock.
 */
static struct work_struct *
work_next(struct workqueue_struct *wq, struct work_head **qp)
{
	struct work_head *const q[2] = { &wq->wq_queue, &wq->wq_dqueue };
	struct work_struct *work, *next = NULL;
	const struct linux_worker *wk;
	unsigned i;

	KASSERT(mutex_owned(&wq->wq_lock));

	for (i = 0; i < 2; i++) {
		TAILQ_FOREACH(work, q[i], work_entry) {
			TAILQ_FOREACH(wk, &wq->wq_workers, wk_entry) {
				if (wk->wk_work == work &&
				    wk->wk_func == work->func)
					break;
			}
			if (wk == NULL)
				break;
		}
		if (work != NULL &&
		    (next == NULL || work->work_seq < next->work_seq)) {
			next = work;
			if (qp != NULL)
				*qp = q[i];
		}
	}
	return next;
}

/*
 * linux_workqueue_thread(cookie)
 *
 *	Main function for a workqueue's worker threads.  Waits until
 *	there is work queued, takes the first off the queue, executes
 *	it, and repeats, until dying or not needed any more.
 */
static void __dead
linux_workqueue_thread(void *cookie)
{
	struct linux_worker *const wk = cookie;
	struct workqueue_struct *const wq = wk->wk_wq;
	struct work_head *q;
	struct work_struct *work;
	bool idled = false;
	unsigned n;

	lwp_setspecific(workqueue_key, wk);

	mutex_enter(&wq->wq_lock);
	for (;;) {
		void (*func)(struct work_struct *);

		/*
		 * Wait until there's activity.  If there's no work and
		 * we're dying, stop here.  Work that is left then is
		 * running too, and its worker sees to it.
		 */
		if ((work = work_next(wq, &q)) == NULL) {
			if (wq->wq_dying || (idled && wq->wq_nworkers > 1))
				break;
			wq->wq_nidle++;
			idled = cv_timedwait(&wq->wq_cv, &wq->wq_lock,
			    wq->wq_nworkers > 1 ?
			    MAX(1, mstohz(linux_worker_idle_ms)) : 0) != 0;
			wq->wq_nidle--;
			continue;
		}
		idled = false;

		KASSERT(work_queue(work) == wq);
		KASSERT(work_claimed(work, wq));
		KASSERTMSG((q != &wq->wq_dqueue ||
			container_of(work, struct delayed_work,
			    work)->dw_state == DELAYED_WORK_IDLE),
		    "delayed work %p queued and scheduled", work);

		TAILQ_REMOVE(q, work, work_entry);
		KASSERT(wk->wk_work == NULL);
		wk->wk_work = work;
		wk->wk_func = func = work->func;
		wk->wk_seq = work->work_seq;
		release_work(work, wq);
		/* Can't dereference work after this point.  */

		/* This one may wait for what is left.  */
		if (work_next(wq, NULL) != NULL)
			worker_wake(wq);

		mutex_exit(&wq->wq_lock);
		SDT_PROBE2(sdt, linux, work, run,  work, wq);
		(*func)(work);
		SDT_PROBE2(sdt, linux, work, done,  work, wq);

		/*
		 * Work that is always queued again by the time it is
		 * done never lets this thread sleep, and on a kernel
		 * without kernel preemption nothing else takes the CPU
		 * from it.
		 */
		preempt_point();
		mutex_enter(&wq->wq_lock);

		KASSERT(wk->wk_work == work);
		wk->wk_work = NULL;
		cv_broadcast(&wq->wq_donecv);
	}

	TAILQ_REMOVE(&wq->wq_workers, wk, wk_entry);
	TAILQ_INSERT_TAIL(&wq->wq_exited, wk, wk_entry);
	n = --wq->wq_nworkers;
	SDT_PROBE2(sdt, linux, work, worker__exit,  wq, n);
	if (!wq->wq_dying)
		manager_ask(wq);	/* to join us */
	cv_broadcast(&wq->wq_donecv);
	mutex_exit(&wq->wq_lock);

	kthread_exit(0);
}

/*
 * linux_workqueue_timeout(cookie)
 *
 *	Delayed work timeout callback.
 *
 *	- If scheduled, queue it.
 *	- If rescheduled, callout_schedule ourselves again.
 *	- If cancelled, destroy the callout and release the work from
 *        the workqueue.
 */
static void
linux_workqueue_timeout(void *cookie)
{
	struct delayed_work *const dw = cookie;
	struct workqueue_struct *const wq = work_queue(&dw->work);

	KASSERTMSG(wq != NULL,
	    "delayed work %p state %d resched %d",
	    dw, dw->dw_state, dw->dw_resched);

	SDT_PROBE2(sdt, linux, work, timer,  dw, wq);

	mutex_enter(&wq->wq_lock);
	KASSERT(work_queue(&dw->work) == wq);
	switch (dw->dw_state) {
	case DELAYED_WORK_IDLE:
		panic("delayed work callout uninitialized: %p", dw);
	case DELAYED_WORK_SCHEDULED:
		dw_callout_destroy(wq, dw);
		work_enqueue(wq, &wq->wq_dqueue, &dw->work);
		break;
	case DELAYED_WORK_RESCHEDULED:
		KASSERT(dw->dw_resched >= 0);
		dw_callout_schedule(dw, dw->dw_resched);
		dw->dw_state = DELAYED_WORK_SCHEDULED;
		dw->dw_resched = -1;
		break;
	case DELAYED_WORK_CANCELLED:
		cancel_delayed_work_done(wq, dw);
		/* Can't dereference dw after this point.  */
		goto out;
	default:
		panic("delayed work callout in bad state: %p", dw);
	}
	KASSERT(dw->dw_state == DELAYED_WORK_IDLE ||
	    dw->dw_state == DELAYED_WORK_SCHEDULED);
out:	mutex_exit(&wq->wq_lock);
}

/*
 * current_work()
 *
 *	If in a workqueue worker thread, return the work it is
 *	currently executing.  Otherwise return NULL.
 */
struct work_struct *
current_work(void)
{
	const struct linux_worker *wk = lwp_getspecific(workqueue_key);

	/* If we're not a workqueue thread, then there's no work.  */
	if (wk == NULL)
		return NULL;

	/*
	 * Otherwise, this should be possible only while work is in
	 * progress.  Return the current work item.
	 */
	KASSERT(wk->wk_work != NULL);
	return wk->wk_work;
}

/*
 * Work
 */

/*
 * INIT_WORK(work, fn)
 *
 *	Initialize work for use with a workqueue to call fn in a worker
 *	thread.  There is no corresponding destruction operation.
 */
void
INIT_WORK(struct work_struct *work, void (*fn)(struct work_struct *))
{

	work->work_owner = 0;
	work->work_seq = 0;
	work->func = fn;
	work->work_disable = 0;
}

/*
 * work_disable_raise(count), work_disabled_p(count)
 *
 *	A disabler and a queuer need not share a lock: for a work item
 *	that was never queued, the cancel in disable_work_sync finds no
 *	queue and takes none.  So the disabler raises the count and
 *	then reads work_owner; the queuer claims the work item in
 *	work_owner and then reads the count.  With each store made
 *	before the load that follows it, one of the two sees the
 *	other: the queuer gives its claim back, or the disabler finds
 *	the queue and takes the work item off under its lock
 *	(tests/models/linux/WorkDisable.tla).
 */
static void
work_disable_raise(volatile unsigned *count)
{

	atomic_inc_uint(count);
#ifndef __HAVE_ATOMIC_AS_MEMBAR
	membar_sync();
#endif
}

/* Call with the work item claimed, or the answer may be stale.  */
static bool
work_disabled_p(volatile unsigned *count)
{

#ifndef __HAVE_ATOMIC_AS_MEMBAR
	membar_sync();
#endif
	return atomic_load_relaxed(count) != 0;
}

/*
 * disable_work(work), disable_work_sync(work), enable_work(work)
 *
 *	Linux 6.10's disabling: queue_work refuses a disabled work item
 *	(returning false) until each disable is balanced by an enable.
 *	The disables also cancel it; _sync waits for a running instance.
 *	They return whether it was pending; enable_work, whether it is
 *	enabled again.
 */
bool
disable_work(struct work_struct *work)
{

	work_disable_raise(&work->work_disable);
	return cancel_work(work);
}

bool
disable_work_sync(struct work_struct *work)
{

	work_disable_raise(&work->work_disable);
	return cancel_work_wait(work);
}

bool
enable_work(struct work_struct *work)
{

	KASSERT(work->work_disable > 0);
	return atomic_dec_uint_nv(&work->work_disable) == 0;
}

/*
 * work_claimed(work, wq)
 *
 *	True if work is currently claimed by a workqueue, meaning it is
 *	either on the queue or scheduled in a callout.  The workqueue
 *	must be wq, and caller must hold wq's lock.
 */
static bool
work_claimed(struct work_struct *work, struct workqueue_struct *wq)
{

	KASSERT(work_queue(work) == wq);
	KASSERT(mutex_owned(&wq->wq_lock));

	return atomic_load_relaxed(&work->work_owner) & 1;
}

/*
 * work_pending(work)
 *
 *	True if work is currently claimed by any workqueue, scheduled
 *	to run on that workqueue.
 */
bool
work_pending(const struct work_struct *work)
{

	return atomic_load_relaxed(&work->work_owner) & 1;
}

/*
 * work_queue(work)
 *
 *	Return the last queue that work was queued on, or NULL if it
 *	was never queued.
 */
static struct workqueue_struct *
work_queue(struct work_struct *work)
{

	return (struct workqueue_struct *)
	    (atomic_load_relaxed(&work->work_owner) & ~(uintptr_t)1);
}

/*
 * acquire_work(work, wq)
 *
 *	Try to claim work for wq.  If work is already claimed, it must
 *	be claimed by wq; return false.  If work is not already
 *	claimed, claim it, issue a memory barrier to match any prior
 *	release_work, and return true.
 *
 *	Caller must hold wq's lock.
 */
static bool
acquire_work(struct work_struct *work, struct workqueue_struct *wq)
{
	uintptr_t owner0, owner;

	KASSERT(mutex_owned(&wq->wq_lock));
	KASSERT(((uintptr_t)wq & 1) == 0);

	owner = (uintptr_t)wq | 1;
	do {
		owner0 = atomic_load_relaxed(&work->work_owner);
		if (owner0 & 1) {
			KASSERT((owner0 & ~(uintptr_t)1) == (uintptr_t)wq);
			return false;
		}
		KASSERT(owner0 == (uintptr_t)NULL || owner0 == (uintptr_t)wq);
	} while (atomic_cas_uintptr(&work->work_owner, owner0, owner) !=
	    owner0);

	KASSERT(work_queue(work) == wq);
	membar_acquire();
	SDT_PROBE2(sdt, linux, work, acquire,  work, wq);
	return true;
}

/*
 * release_work(work, wq)
 *
 *	Issue a memory barrier to match any subsequent acquire_work and
 *	dissociate work from wq.
 *
 *	Caller must hold wq's lock and work must be associated with wq.
 */
static void
release_work(struct work_struct *work, struct workqueue_struct *wq)
{

	KASSERT(work_queue(work) == wq);
	KASSERT(mutex_owned(&wq->wq_lock));

	SDT_PROBE2(sdt, linux, work, release,  work, wq);
	membar_release();

	/*
	 * Non-interlocked r/m/w is safe here because nobody else can
	 * write to this while the claimed bit is set and the workqueue
	 * lock is held.
	 */
	atomic_store_relaxed(&work->work_owner,
	    atomic_load_relaxed(&work->work_owner) & ~(uintptr_t)1);
}

/*
 * unclaim_work(work, wq, fresh)
 *
 *	Give back a claim just made by acquire_work and not acted on.
 *	If work had no queue before the claim (fresh), it has none
 *	again: a work item that was refused has not been on wq.
 *
 *	Caller must hold wq's lock.
 */
static void
unclaim_work(struct work_struct *work, struct workqueue_struct *wq,
    bool fresh)
{

	release_work(work, wq);
	if (fresh)
		atomic_store_relaxed(&work->work_owner, 0);
}

/*
 * schedule_work(work)
 *
 *	If work is not already queued on system_wq, queue it to be run
 *	by system_wq's worker thread when it next can.  True if it was
 *	newly queued, false if it was already queued.  If the work was
 *	already running, queue it to run again.
 *
 *	Caller must ensure work is not queued to run on a different
 *	workqueue.
 */
bool
schedule_work(struct work_struct *work)
{

	return queue_work(system_wq, work);
}

/*
 * queue_work(wq, work)
 *
 *	If work is not already queued on wq, queue it to be run by wq's
 *	worker thread when it next can.  True if it was newly queued,
 *	false if it was already queued.  If the work was already
 *	running, queue it to run again.
 *
 *	Caller must ensure work is not queued to run on a different
 *	workqueue.
 */
bool
queue_work(struct workqueue_struct *wq, struct work_struct *work)
{
	bool newly_queued, fresh;

	KASSERT(wq != NULL);

	mutex_enter(&wq->wq_lock);
	fresh = (work_queue(work) == NULL);
	if (!acquire_work(work, wq)) {
		/*
		 * It was already on this workqueue.  Nothing to do
		 * since it is already queued.
		 */
		newly_queued = false;
	} else if (__predict_false(work_disabled_p(&work->work_disable))) {
		/* Disabled: give the claim back.  */
		unclaim_work(work, wq, fresh);
		newly_queued = false;
	} else {
		/*
		 * It wasn't on any workqueue at all.  Put it on this
		 * one, and signal the worker thread that there is work
		 * to do.
		 */
		work_enqueue(wq, &wq->wq_queue, work);
		newly_queued = true;
	}
	mutex_exit(&wq->wq_lock);

	return newly_queued;
}

/*
 * work_awaits_rcu(work, wq)
 *
 *	True if work, claimed by wq, is waiting for an RCU grace period
 *	(queue_rcu_work) rather than on a list of work to run.  Its
 *	callback has been handed to call_rcu and cannot be taken back:
 *	such work cannot be taken off its list by a cancel, only
 *	dropped by the callback itself.
 *
 *	Caller must hold wq's lock.
 */
static bool
work_awaits_rcu(struct work_struct *work, struct workqueue_struct *wq)
{
	struct work_struct *w;

	KASSERT(mutex_owned(&wq->wq_lock));

	TAILQ_FOREACH(w, &wq->wq_rcu, work_entry) {
		if (w == work)
			return true;
	}
	return false;
}

/*
 * cancel_work(work)
 *
 *	If work was queued, remove it from the queue and return true.
 *	If work was not queued, return false.  Work may still be
 *	running when this returns.
 */
bool
cancel_work(struct work_struct *work)
{
	struct workqueue_struct *wq;
	bool cancelled_p = false;

	/* If there's no workqueue, nothing to cancel.   */
	if ((wq = work_queue(work)) == NULL)
		goto out;

	mutex_enter(&wq->wq_lock);
	if (__predict_false(work_queue(work) != wq)) {
		/*
		 * It has finished execution or been cancelled by
		 * another thread, and has been moved off the
		 * workqueue, so it's too to cancel.
		 */
		cancelled_p = false;
	} else {
		/* Check whether it's on the queue.  */
		if (!work_claimed(work, wq)) {
			/* Not on the queue.  Couldn't cancel it.  */
			cancelled_p = false;
		} else if (__predict_false(work_awaits_rcu(work, wq))) {
			/*
			 * Waiting for a grace period: its callback
			 * will come and needs it.  Not cancelled; if
			 * the caller disabled it, the callback drops
			 * it instead of queueing it.
			 */
			cancelled_p = false;
		} else {
			/*
			 * It is still on the queue.  Take it off the
			 * queue and report successful cancellation.
			 */
			work_dequeue(wq, &wq->wq_queue, work);
			SDT_PROBE2(sdt, linux, work, cancel,  work, wq);
			release_work(work, wq);
			/* Can't dereference work after this point.  */
			cancelled_p = true;
		}
	}
	mutex_exit(&wq->wq_lock);

out:	return cancelled_p;
}

/*
 * cancel_work_sync(work)
 *
 *	If work was queued, remove it from the queue and return true.
 *	If work was not queued, return false.  Either way, if work is
 *	currently running, wait for it to complete.
 *
 *	May sleep.
 */
bool
cancel_work_sync(struct work_struct *work)
{
	bool cancelled_p;

	/*
	 * Disabled for as long as we wait, as in Linux: otherwise the
	 * run we wait for could queue the work item again behind us.
	 */
	work_disable_raise(&work->work_disable);
	cancelled_p = cancel_work_wait(work);
	atomic_dec_uint(&work->work_disable);

	return cancelled_p;
}

/*
 * cancel_work_wait(work)
 *
 *	cancel_work_sync for a caller that has disabled work.
 */
static bool
cancel_work_wait(struct work_struct *work)
{
	struct workqueue_struct *wq;
	bool cancelled_p = false;

	/* If there's no workqueue, nothing to cancel.   */
	if ((wq = work_queue(work)) == NULL)
		goto out;

	mutex_enter(&wq->wq_lock);
	if (__predict_false(work_queue(work) != wq)) {
		/*
		 * It has finished execution or been cancelled by
		 * another thread, and has been moved off the
		 * workqueue, so it's too late to cancel.
		 */
		cancelled_p = false;
	} else {
		/*
		 * If it is waiting for a grace period, wait for its
		 * callback: the caller has disabled the work, so the
		 * callback drops it -- unless it ran before it could
		 * see that, in which case the work is on the queue.
		 */
		while (work_claimed(work, wq) && work_awaits_rcu(work, wq)) {
			KASSERT(work->work_disable > 0);
			cv_wait(&wq->wq_donecv, &wq->wq_lock);
			cancelled_p = true;
		}
		/* Check whether it's on the queue.  */
		if (work_claimed(work, wq)) {
			/*
			 * It is still on the queue.  Take it off the
			 * queue and report successful cancellation.
			 */
			work_dequeue(wq, &wq->wq_queue, work);
			SDT_PROBE2(sdt, linux, work, cancel,  work, wq);
			release_work(work, wq);
			/* Can't dereference work after this point.  */
			cancelled_p = true;
		}
		/* If it's still running, wait for it to complete.  */
		if (work_worker(wq, work) != NULL)
			wait_for_current_work(work, wq);
	}
	mutex_exit(&wq->wq_lock);

out:	return cancelled_p;
}

/*
 * wait_for_current_work(work, wq)
 *
 *	wq must be currently executing work.  Wait for it to finish:
 *	for this run, not for one that is queued meanwhile.
 *
 *	Does not dereference work.
 */
static void
wait_for_current_work(struct work_struct *work, struct workqueue_struct *wq)
{
	const struct linux_worker *wk;
	uint64_t seq = 0;

	KASSERT(mutex_owned(&wq->wq_lock));
	KASSERT(work_worker(wq, work) != NULL);

	SDT_PROBE2(sdt, linux, work, wait__start,  work, wq);
	TAILQ_FOREACH(wk, &wq->wq_workers, wk_entry) {
		if (wk->wk_work == work)
			seq = MAX(seq, wk->wk_seq);
	}
again:	TAILQ_FOREACH(wk, &wq->wq_workers, wk_entry) {
		if (wk->wk_work == work && wk->wk_seq <= seq) {
			cv_wait(&wq->wq_donecv, &wq->wq_lock);
			goto again;
		}
	}
	SDT_PROBE2(sdt, linux, work, wait__done,  work, wq);
}

/*
 * Delayed work
 */

/*
 * INIT_DELAYED_WORK(dw, fn)
 *
 *	Initialize dw for use with a workqueue to call fn in a worker
 *	thread after a delay.  There is no corresponding destruction
 *	operation.
 */
void
INIT_DELAYED_WORK(struct delayed_work *dw, void (*fn)(struct work_struct *))
{

	INIT_WORK(&dw->work, fn);
	dw->dw_state = DELAYED_WORK_IDLE;
	dw->dw_resched = -1;

	/*
	 * Defer callout_init until we are going to schedule the
	 * callout, which can then callout_destroy it, because
	 * otherwise since there's no DESTROY_DELAYED_WORK or anything
	 * we have no opportunity to call callout_destroy.
	 */
}

/*
 * schedule_delayed_work(dw, ticks)
 *
 *	If it is not currently scheduled, schedule dw to run after
 *	ticks on system_wq.  If currently executing and not already
 *	rescheduled, reschedule it.  True if it was newly scheduled,
 *	false if it was already scheduled.
 *
 *	If ticks == 0, queue it to run as soon as the worker can,
 *	without waiting for the next callout tick to run.
 */
bool
schedule_delayed_work(struct delayed_work *dw, unsigned long ticks)
{

	return queue_delayed_work(system_wq, dw, ticks);
}

/*
 * dw_callout_init(wq, dw)
 *
 *	Initialize the callout of dw and transition to
 *	DELAYED_WORK_SCHEDULED.  Caller must use callout_schedule.
 */
static void
dw_callout_init(struct workqueue_struct *wq, struct delayed_work *dw)
{

	KASSERT(mutex_owned(&wq->wq_lock));
	KASSERT(work_queue(&dw->work) == wq);
	KASSERT(dw->dw_state == DELAYED_WORK_IDLE);

	callout_init(&dw->dw_callout, CALLOUT_MPSAFE);
	callout_setfunc(&dw->dw_callout, &linux_workqueue_timeout, dw);
	TAILQ_INSERT_HEAD(&wq->wq_delayed, dw, dw_entry);
	dw->dw_state = DELAYED_WORK_SCHEDULED;
}

/*
 * dw_callout_destroy(wq, dw)
 *
 *	Destroy the callout of dw and transition to DELAYED_WORK_IDLE.
 */
static void
dw_callout_destroy(struct workqueue_struct *wq, struct delayed_work *dw)
{

	KASSERT(mutex_owned(&wq->wq_lock));
	KASSERT(work_queue(&dw->work) == wq);
	KASSERT(dw->dw_state == DELAYED_WORK_SCHEDULED ||
	    dw->dw_state == DELAYED_WORK_RESCHEDULED ||
	    dw->dw_state == DELAYED_WORK_CANCELLED);

	TAILQ_REMOVE(&wq->wq_delayed, dw, dw_entry);
	callout_destroy(&dw->dw_callout);
	dw->dw_resched = -1;
	dw->dw_state = DELAYED_WORK_IDLE;
}

/*
 * cancel_delayed_work_done(wq, dw)
 *
 *	Complete cancellation of a delayed work: transition from
 *	DELAYED_WORK_CANCELLED to DELAYED_WORK_IDLE and off the
 *	workqueue.  Caller must not dereference dw after this returns.
 */
static void
cancel_delayed_work_done(struct workqueue_struct *wq, struct delayed_work *dw)
{

	KASSERT(mutex_owned(&wq->wq_lock));
	KASSERT(work_queue(&dw->work) == wq);
	KASSERT(dw->dw_state == DELAYED_WORK_CANCELLED);

	dw_callout_destroy(wq, dw);
	release_work(&dw->work, wq);
	/* Can't dereference dw after this point.  */
}

/*
 * queue_delayed_work(wq, dw, ticks)
 *
 *	If it is not currently scheduled, schedule dw to run after
 *	ticks on wq.  If currently queued, remove it from the queue
 *	first.
 *
 *	If ticks == 0, queue it to run as soon as the worker can,
 *	without waiting for the next callout tick to run.
 */
bool
queue_delayed_work(struct workqueue_struct *wq, struct delayed_work *dw,
    unsigned long ticks)
{
	bool newly_queued;
	bool claimed, fresh;

	mutex_enter(&wq->wq_lock);
	fresh = (work_queue(&dw->work) == NULL);
	claimed = acquire_work(&dw->work, wq);
	if (__predict_false(work_disabled_p(&dw->work.work_disable))) {
		/*
		 * Disabled: give a new claim back, and leave one that
		 * was there to the disabler, which is cancelling it.
		 */
		if (claimed)
			unclaim_work(&dw->work, wq, fresh);
		mutex_exit(&wq->wq_lock);
		return false;
	}
	if (__predict_true(claimed)) {
		/*
		 * It wasn't on any workqueue at all.  Schedule it to
		 * run on this one.
		 */
		KASSERT(dw->dw_state == DELAYED_WORK_IDLE);
		if (ticks == 0) {
			work_enqueue(wq, &wq->wq_dqueue, &dw->work);
		} else {
			/*
			 * Initialize a callout and schedule to run
			 * after a delay.
			 */
			dw_callout_init(wq, dw);
			dw_callout_schedule(dw, MIN(INT_MAX, ticks));
			SDT_PROBE3(sdt, linux, work, schedule,  dw, wq, ticks);
		}
		newly_queued = true;
	} else {
		/* It was already on this workqueue.  */
		switch (dw->dw_state) {
		case DELAYED_WORK_IDLE:
		case DELAYED_WORK_SCHEDULED:
		case DELAYED_WORK_RESCHEDULED:
			/* On the queue or already scheduled.  Leave it.  */
			newly_queued = false;
			break;
		case DELAYED_WORK_CANCELLED:
			/*
			 * Scheduled and the callout began, but it was
			 * cancelled.  Reschedule it.
			 */
			if (ticks == 0) {
				dw->dw_state = DELAYED_WORK_SCHEDULED;
				SDT_PROBE2(sdt, linux, work, queue,
				    &dw->work, wq);
			} else {
				dw->dw_state = DELAYED_WORK_RESCHEDULED;
				dw->dw_resched = MIN(INT_MAX, ticks);
				SDT_PROBE3(sdt, linux, work, schedule,
				    dw, wq, ticks);
			}
			newly_queued = true;
			break;
		default:
			panic("invalid delayed work state: %d",
			    dw->dw_state);
		}
	}
	mutex_exit(&wq->wq_lock);

	return newly_queued;
}

/*
 * mod_delayed_work(wq, dw, ticks)
 *
 *	Schedule dw to run after ticks.  If scheduled or queued,
 *	reschedule.  If ticks == 0, run without delay.
 *
 *	True if it modified the timer of an already scheduled work,
 *	false if it newly scheduled the work.
 */
bool
mod_delayed_work(struct workqueue_struct *wq, struct delayed_work *dw,
    unsigned long ticks)
{
	bool timer_modified;
	bool claimed, fresh;

	mutex_enter(&wq->wq_lock);
	fresh = (work_queue(&dw->work) == NULL);
	claimed = acquire_work(&dw->work, wq);
	if (__predict_false(work_disabled_p(&dw->work.work_disable))) {
		/* As in queue_delayed_work.  */
		if (claimed)
			unclaim_work(&dw->work, wq, fresh);
		mutex_exit(&wq->wq_lock);
		return false;
	}
	if (claimed) {
		/*
		 * It wasn't on any workqueue at all.  Schedule it to
		 * run on this one.
		 */
		KASSERT(dw->dw_state == DELAYED_WORK_IDLE);
		if (ticks == 0) {
			/*
			 * Run immediately: put it on the queue and
			 * signal the worker thread.
			 */
			work_enqueue(wq, &wq->wq_dqueue, &dw->work);
		} else {
			/*
			 * Initialize a callout and schedule to run
			 * after a delay.
			 */
			dw_callout_init(wq, dw);
			dw_callout_schedule(dw, MIN(INT_MAX, ticks));
			SDT_PROBE3(sdt, linux, work, schedule,  dw, wq, ticks);
		}
		timer_modified = false;
	} else {
		/* It was already on this workqueue.  */
		switch (dw->dw_state) {
		case DELAYED_WORK_IDLE:
			/* On the queue.  */
			if (ticks == 0) {
				/* Leave it be.  */
				SDT_PROBE2(sdt, linux, work, cancel,
				    &dw->work, wq);
				SDT_PROBE2(sdt, linux, work, queue,
				    &dw->work, wq);
			} else {
				/* Remove from the queue and schedule.  */
				work_dequeue(wq, &wq->wq_dqueue, &dw->work);
				dw_callout_init(wq, dw);
				dw_callout_schedule(dw,
				    MIN(INT_MAX, ticks));
				SDT_PROBE2(sdt, linux, work, cancel,
				    &dw->work, wq);
				SDT_PROBE3(sdt, linux, work, schedule,
				    dw, wq, ticks);
			}
			timer_modified = true;
			break;
		case DELAYED_WORK_SCHEDULED:
			/*
			 * It is scheduled to run after a delay.  Try
			 * to stop it and reschedule it; if we can't,
			 * either reschedule it or cancel it to put it
			 * on the queue, and inform the callout.
			 */
			if (callout_stop(&dw->dw_callout)) {
				/* Can't stop, callout has begun.  */
				if (ticks == 0) {
					/*
					 * We don't actually need to do
					 * anything.  The callout will
					 * queue it as soon as it gets
					 * the lock.
					 */
					SDT_PROBE2(sdt, linux, work, cancel,
					    &dw->work, wq);
					SDT_PROBE2(sdt, linux, work, queue,
					    &dw->work, wq);
				} else {
					/* Ask the callout to reschedule.  */
					dw->dw_state = DELAYED_WORK_RESCHEDULED;
					dw->dw_resched = MIN(INT_MAX, ticks);
					SDT_PROBE2(sdt, linux, work, cancel,
					    &dw->work, wq);
					SDT_PROBE3(sdt, linux, work, schedule,
					    dw, wq, ticks);
				}
			} else {
				/* We stopped the callout before it began.  */
				if (ticks == 0) {
					/*
					 * Run immediately: destroy the
					 * callout, put it on the
					 * queue, and signal the worker
					 * thread.
					 */
					dw_callout_destroy(wq, dw);
					SDT_PROBE2(sdt, linux, work, cancel,
					    &dw->work, wq);
					work_enqueue(wq, &wq->wq_dqueue,
					    &dw->work);
				} else {
					/*
					 * Reschedule the callout.  No
					 * state change.
					 */
					dw_callout_schedule(dw,
					    MIN(INT_MAX, ticks));
					SDT_PROBE2(sdt, linux, work, cancel,
					    &dw->work, wq);
					SDT_PROBE3(sdt, linux, work, schedule,
					    dw, wq, ticks);
				}
			}
			timer_modified = true;
			break;
		case DELAYED_WORK_RESCHEDULED:
			/*
			 * Someone rescheduled it after the callout
			 * started but before the poor thing even had a
			 * chance to acquire the lock.
			 */
			if (ticks == 0) {
				/*
				 * We can just switch back to
				 * DELAYED_WORK_SCHEDULED so that the
				 * callout will queue the work as soon
				 * as it gets the lock.
				 */
				dw->dw_state = DELAYED_WORK_SCHEDULED;
				dw->dw_resched = -1;
				SDT_PROBE2(sdt, linux, work, cancel,
				    &dw->work, wq);
				SDT_PROBE2(sdt, linux, work, queue,
				    &dw->work, wq);
			} else {
				/* Change the rescheduled time.  */
				dw->dw_resched = ticks;
				SDT_PROBE2(sdt, linux, work, cancel,
				    &dw->work, wq);
				SDT_PROBE3(sdt, linux, work, schedule,
				    dw, wq, ticks);
			}
			timer_modified = true;
			break;
		case DELAYED_WORK_CANCELLED:
			/*
			 * Someone cancelled it after the callout
			 * started but before the poor thing even had a
			 * chance to acquire the lock.
			 */
			if (ticks == 0) {
				/*
				 * We can just switch back to
				 * DELAYED_WORK_SCHEDULED so that the
				 * callout will queue the work as soon
				 * as it gets the lock.
				 */
				dw->dw_state = DELAYED_WORK_SCHEDULED;
				SDT_PROBE2(sdt, linux, work, queue,
				    &dw->work, wq);
			} else {
				/* Ask it to reschedule.  */
				dw->dw_state = DELAYED_WORK_RESCHEDULED;
				dw->dw_resched = MIN(INT_MAX, ticks);
				SDT_PROBE3(sdt, linux, work, schedule,
				    dw, wq, ticks);
			}
			timer_modified = false;
			break;
		default:
			panic("invalid delayed work state: %d", dw->dw_state);
		}
	}
	mutex_exit(&wq->wq_lock);

	return timer_modified;
}

/*
 * cancel_delayed_work(dw)
 *
 *	If work was scheduled or queued, remove it from the schedule or
 *	queue and return true.  If work was not scheduled or queued,
 *	return false.  Note that work may already be running; if it
 *	hasn't been rescheduled or requeued, then cancel_delayed_work
 *	will return false, and either way, cancel_delayed_work will NOT
 *	wait for the work to complete.
 */
bool
cancel_delayed_work(struct delayed_work *dw)
{
	struct workqueue_struct *wq;
	bool cancelled_p;

	/* If there's no workqueue, nothing to cancel.   */
	if ((wq = work_queue(&dw->work)) == NULL)
		return false;

	mutex_enter(&wq->wq_lock);
	if (__predict_false(work_queue(&dw->work) != wq)) {
		cancelled_p = false;
	} else {
		switch (dw->dw_state) {
		case DELAYED_WORK_IDLE:
			/*
			 * It is either on the queue or already running
			 * or both.
			 */
			if (work_claimed(&dw->work, wq)) {
				/* On the queue.  Remove and release.  */
				work_dequeue(wq, &wq->wq_dqueue, &dw->work);
				SDT_PROBE2(sdt, linux, work, cancel,
				    &dw->work, wq);
				release_work(&dw->work, wq);
				/* Can't dereference dw after this point.  */
				cancelled_p = true;
			} else {
				/* Not on the queue, so didn't cancel.  */
				cancelled_p = false;
			}
			break;
		case DELAYED_WORK_SCHEDULED:
			/*
			 * If it is scheduled, mark it cancelled and
			 * try to stop the callout before it starts.
			 *
			 * If it's too late and the callout has already
			 * begun to execute, tough.
			 *
			 * If we stopped the callout before it started,
			 * however, then destroy the callout and
			 * dissociate it from the workqueue ourselves.
			 */
			dw->dw_state = DELAYED_WORK_CANCELLED;
			cancelled_p = true;
			SDT_PROBE2(sdt, linux, work, cancel,  &dw->work, wq);
			if (!callout_stop(&dw->dw_callout))
				cancel_delayed_work_done(wq, dw);
			break;
		case DELAYED_WORK_RESCHEDULED:
			/*
			 * If it is being rescheduled, the callout has
			 * already fired.  We must ask it to cancel.
			 */
			dw->dw_state = DELAYED_WORK_CANCELLED;
			dw->dw_resched = -1;
			cancelled_p = true;
			SDT_PROBE2(sdt, linux, work, cancel,  &dw->work, wq);
			break;
		case DELAYED_WORK_CANCELLED:
			/*
			 * If it is being cancelled, the callout has
			 * already fired.  There is nothing more for us
			 * to do.  Someone else claims credit for
			 * cancelling it.
			 */
			cancelled_p = false;
			break;
		default:
			panic("invalid delayed work state: %d",
			    dw->dw_state);
		}
	}
	mutex_exit(&wq->wq_lock);

	return cancelled_p;
}

/*
 * cancel_delayed_work_sync(dw)
 *
 *	If work was scheduled or queued, remove it from the schedule or
 *	queue and return true.  If work was not scheduled or queued,
 *	return false.  Note that work may already be running; if it
 *	hasn't been rescheduled or requeued, then cancel_delayed_work
 *	will return false; either way, wait for it to complete.
 */
bool
cancel_delayed_work_sync(struct delayed_work *dw)
{
	bool cancelled_p;

	/* Disabled for as long as we wait; see cancel_work_sync.  */
	work_disable_raise(&dw->work.work_disable);
	cancelled_p = cancel_delayed_work_wait(dw);
	atomic_dec_uint(&dw->work.work_disable);

	return cancelled_p;
}

/*
 * cancel_delayed_work_wait(dw)
 *
 *	cancel_delayed_work_sync for a caller that has disabled dw.
 */
static bool
cancel_delayed_work_wait(struct delayed_work *dw)
{
	struct workqueue_struct *wq;
	bool cancelled_p;

	/* If there's no workqueue, nothing to cancel.  */
	if ((wq = work_queue(&dw->work)) == NULL)
		return false;

	mutex_enter(&wq->wq_lock);
	if (__predict_false(work_queue(&dw->work) != wq)) {
		cancelled_p = false;
	} else {
		switch (dw->dw_state) {
		case DELAYED_WORK_IDLE:
			/*
			 * It is either on the queue or already running
			 * or both.
			 */
			if (work_claimed(&dw->work, wq)) {
				/* On the queue.  Remove and release.  */
				work_dequeue(wq, &wq->wq_dqueue, &dw->work);
				SDT_PROBE2(sdt, linux, work, cancel,
				    &dw->work, wq);
				release_work(&dw->work, wq);
				/* Can't dereference dw after this point.  */
				cancelled_p = true;
			} else {
				/* Not on the queue, so didn't cancel. */
				cancelled_p = false;
			}
			break;
		case DELAYED_WORK_SCHEDULED:
			/*
			 * If it is scheduled, mark it cancelled and
			 * try to stop the callout before it starts.
			 *
			 * If it's too late and the callout has already
			 * begun to execute, we must wait for it to
			 * complete.  But we got in soon enough to ask
			 * the callout not to run, so we successfully
			 * cancelled it in that case.
			 *
			 * If we stopped the callout before it started,
			 * then we must destroy the callout and
			 * dissociate it from the workqueue ourselves.
			 */
			dw->dw_state = DELAYED_WORK_CANCELLED;
			SDT_PROBE2(sdt, linux, work, cancel,  &dw->work, wq);
			if (!callout_halt(&dw->dw_callout, &wq->wq_lock))
				cancel_delayed_work_done(wq, dw);
			cancelled_p = true;
			break;
		case DELAYED_WORK_RESCHEDULED:
			/*
			 * If it is being rescheduled, the callout has
			 * already fired.  We must ask it to cancel and
			 * wait for it to complete.
			 */
			dw->dw_state = DELAYED_WORK_CANCELLED;
			dw->dw_resched = -1;
			SDT_PROBE2(sdt, linux, work, cancel,  &dw->work, wq);
			(void)callout_halt(&dw->dw_callout, &wq->wq_lock);
			cancelled_p = true;
			break;
		case DELAYED_WORK_CANCELLED:
			/*
			 * If it is being cancelled, the callout has
			 * already fired.  We need only wait for it to
			 * complete.  Someone else, however, claims
			 * credit for cancelling it.
			 */
			(void)callout_halt(&dw->dw_callout, &wq->wq_lock);
			cancelled_p = false;
			break;
		default:
			panic("invalid delayed work state: %d",
			    dw->dw_state);
		}
		/*
		 * Whatever state it was in, a run may be in progress:
		 * a work item that schedules itself again is scheduled
		 * and running at once.  Wait for it to complete.  Does
		 * not dereference dw.
		 */
		if (work_worker(wq, &dw->work) != NULL)
			wait_for_current_work(&dw->work, wq);
	}
	mutex_exit(&wq->wq_lock);

	return cancelled_p;
}

/*
 * Flush
 */

/*
 * flush_scheduled_work()
 *
 *	Wait for all work queued on system_wq to complete.  This does
 *	not include delayed work.
 */
void
flush_scheduled_work(void)
{

	flush_workqueue(system_wq);
}

/*
 * flush_workqueue(wq)
 *
 *	Wait for all work queued on wq to complete: the work on the
 *	queue and the delayed work whose delay is over.  This does not
 *	include delayed work still waiting for its delay.
 *
 *	Work is numbered as it is queued, and both queues are in that
 *	order: what was queued before now has run when neither the first
 *	of a queue nor what a worker runs has a number up to the latest.
 */
void
flush_workqueue(struct workqueue_struct *wq)
{
	const struct linux_worker *wk = lwp_getspecific(workqueue_key);
	const struct work_struct *work;
	uint64_t seq;

	if (wk != NULL && wk->wk_wq == wq) {
		SDT_PROBE1(sdt, linux, work, flush__self,  wq);
		return;
	}

	SDT_PROBE1(sdt, linux, work, flush__start,  wq);
	mutex_enter(&wq->wq_lock);
	seq = wq->wq_seq;
	for (;;) {
		if ((work = TAILQ_FIRST(&wq->wq_queue)) != NULL &&
		    work->work_seq <= seq)
			goto wait;
		if ((work = TAILQ_FIRST(&wq->wq_dqueue)) != NULL &&
		    work->work_seq <= seq)
			goto wait;
		TAILQ_FOREACH(wk, &wq->wq_workers, wk_entry) {
			if (wk->wk_work != NULL && wk->wk_seq <= seq)
				goto wait;
		}
		break;
wait:		cv_wait(&wq->wq_donecv, &wq->wq_lock);
	}
	mutex_exit(&wq->wq_lock);
	SDT_PROBE1(sdt, linux, work, flush__done,  wq);
}

/*
 * wait_for_work(wq, work, seq)
 *
 *	Wait until work, as it was queued with the number seq or
 *	before, is neither on a queue nor running.  True if that took
 *	waiting.  Does not dereference work.
 *
 *	Caller must hold wq's lock.
 */
static bool
wait_for_work(struct workqueue_struct *wq, struct work_struct *work,
    uint64_t seq)
{
	struct work_head *const q[2] = { &wq->wq_queue, &wq->wq_dqueue };
	const struct linux_worker *const self = lwp_getspecific(workqueue_key);
	const struct linux_worker *wk;
	const struct work_struct *w;
	bool waited = false;
	unsigned i;

	KASSERT(mutex_owned(&wq->wq_lock));

	/* Not for ourselves, nor for what only we can run.  */
	if (self != NULL && self->wk_wq == wq &&
	    (self->wk_work == work || wq->wq_max == 1))
		return false;

again:	for (i = 0; i < 2; i++) {
		TAILQ_FOREACH(w, q[i], work_entry) {
			if (w == work && w->work_seq <= seq)
				goto wait;
		}
	}
	TAILQ_FOREACH(wk, &wq->wq_workers, wk_entry) {
		if (wk->wk_work == work && wk->wk_seq <= seq)
			goto wait;
	}
	return waited;

wait:	waited = true;
	cv_wait(&wq->wq_donecv, &wq->wq_lock);
	goto again;
}

/*
 * drain_workqueue(wq)
 *
 *	Repeatedly flush wq until there is no more work.
 */
void
drain_workqueue(struct workqueue_struct *wq)
{
	const struct linux_worker *wk;
	unsigned ntries = 0;
	bool done;

	do {
		if (ntries++ == 10 || (ntries % 100) == 0)
			printf("linux workqueue %s"
			    ": still clogged after %u flushes",
			    wq->wq_name, ntries);
		flush_workqueue(wq);
		mutex_enter(&wq->wq_lock);
		done = true;
		TAILQ_FOREACH(wk, &wq->wq_workers, wk_entry)
			done &= wk->wk_work == NULL;
		done &= TAILQ_EMPTY(&wq->wq_queue);
		done &= TAILQ_EMPTY(&wq->wq_dqueue);
		mutex_exit(&wq->wq_lock);
	} while (!done);
}

/*
 * flush_work(work)
 *
 *	If work is queued or currently executing, wait for it to
 *	complete.
 *
 *	Return true if we waited to flush it, false if it was already
 *	idle.
 */
bool
flush_work(struct work_struct *work)
{
	struct workqueue_struct *wq;
	bool waited;

	/* If there's no workqueue, nothing to flush.  */
	if ((wq = work_queue(work)) == NULL)
		return false;

	mutex_enter(&wq->wq_lock);
	waited = wait_for_work(wq, work, work->work_seq);
	mutex_exit(&wq->wq_lock);

	return waited;
}

/*
 * flush_delayed_work(dw)
 *
 *	If dw is scheduled to run after a delay, queue it immediately
 *	instead.  Then, if dw is queued or currently executing, wait
 *	for it to complete.
 */
bool
flush_delayed_work(struct delayed_work *dw)
{
	struct workqueue_struct *wq;
	bool waited = false;

	/* If there's no workqueue, nothing to flush.  */
	if ((wq = work_queue(&dw->work)) == NULL)
		return false;

	mutex_enter(&wq->wq_lock);
	if (__predict_false(work_queue(&dw->work) != wq)) {
		/*
		 * Moved off the queue already (and possibly to another
		 * queue, though that would be ill-advised), so it must
		 * have completed, and we have nothing more to do.
		 */
		waited = false;
	} else {
		switch (dw->dw_state) {
		case DELAYED_WORK_IDLE:
			/*
			 * It has a workqueue assigned and the callout
			 * is idle, so it must be in progress or on the
			 * queue.  In that case, we'll wait for it to
			 * complete.
			 */
			break;
		case DELAYED_WORK_CANCELLED:
			/*
			 * Someone is cancelling it and waits for the
			 * callout, which will let go of it.  It is no
			 * longer to run: leave it, and wait below for
			 * a run in progress.
			 */
			break;
		case DELAYED_WORK_SCHEDULED:
		case DELAYED_WORK_RESCHEDULED:
			/*
			 * The callout is scheduled, and may have even
			 * started.  Mark it as scheduled so that if
			 * the callout has fired it will queue the work
			 * itself.  Try to stop the callout -- if we
			 * can, queue the work now; if we can't, wait
			 * for the callout to complete, which entails
			 * queueing it.
			 */
			dw->dw_state = DELAYED_WORK_SCHEDULED;
			if (!callout_halt(&dw->dw_callout, &wq->wq_lock)) {
				/*
				 * We stopped it before it ran.  No
				 * state change in the interim is
				 * possible.  Destroy the callout and
				 * queue it ourselves.
				 */
				KASSERT(dw->dw_state ==
				    DELAYED_WORK_SCHEDULED);
				dw_callout_destroy(wq, dw);
				work_enqueue(wq, &wq->wq_dqueue, &dw->work);
			}
			break;
		default:
			panic("invalid delayed work state: %d", dw->dw_state);
		}
		waited = wait_for_work(wq, &dw->work, dw->work.work_seq);
	}
	mutex_exit(&wq->wq_lock);

	return waited;
}

/*
 * delayed_work_pending(dw)
 *
 *	True if dw is currently scheduled to execute, false if not.
 */
bool
delayed_work_pending(const struct delayed_work *dw)
{

	return work_pending(&dw->work);
}

/*
 * INIT_RCU_WORK(rw, fn)
 *
 *	Initialize rw for use with a workqueue to call fn in a worker
 *	thread after an RCU grace period.  There is no corresponding
 *	destruction operation.
 */
void
INIT_RCU_WORK(struct rcu_work *rw, void (*fn)(struct work_struct *))
{

	INIT_WORK(&rw->work, fn);
}

static void
queue_rcu_work_cb(struct rcu_head *r)
{
	struct rcu_work *rw = container_of(r, struct rcu_work, rw_rcu);
	struct workqueue_struct *wq = work_queue(&rw->work);

	mutex_enter(&wq->wq_lock);
	KASSERT(work_pending(&rw->work));
	KASSERT(work_queue(&rw->work) == wq);
	destroy_rcu_head(&rw->rw_rcu);
	TAILQ_REMOVE(&wq->wq_rcu, &rw->work, work_entry);
	if (__predict_false(work_disabled_p(&rw->work.work_disable))) {
		/*
		 * Disabled since it was queued, by a disable or by a
		 * cancel that is waiting for us: drop it.
		 */
		SDT_PROBE2(sdt, linux, work, cancel,  &rw->work, wq);
		release_work(&rw->work, wq);
		/* Can't dereference rw after this point.  */
	} else {
		work_enqueue(wq, &wq->wq_queue, &rw->work);
	}
	cv_broadcast(&wq->wq_donecv);
	mutex_exit(&wq->wq_lock);
}

/*
 * queue_rcu_work(wq, rw)
 *
 *	Schedule rw to run on wq after an RCU grace period.
 */
void
queue_rcu_work(struct workqueue_struct *wq, struct rcu_work *rw)
{
	bool fresh;

	mutex_enter(&wq->wq_lock);
	fresh = (work_queue(&rw->work) == NULL);
	if (!acquire_work(&rw->work, wq)) {
		/* Already waiting or queued.  */
	} else if (__predict_false(work_disabled_p(&rw->work.work_disable))) {
		unclaim_work(&rw->work, wq, fresh);
	} else {
		init_rcu_head(&rw->rw_rcu);
		SDT_PROBE2(sdt, linux, work, rcu,  rw, wq);
		TAILQ_INSERT_TAIL(&wq->wq_rcu, &rw->work, work_entry);
		call_rcu(&rw->rw_rcu, &queue_rcu_work_cb);
	}
	mutex_exit(&wq->wq_lock);
}

/* Disable dw: it cannot be queued until enabled; whether it was pending.  */
bool
disable_delayed_work_sync(struct delayed_work *dw)
{

	work_disable_raise(&dw->work.work_disable);
	return cancel_delayed_work_wait(dw);
}

/* Undo one disable; true when dw can be queued again.  */
bool
enable_delayed_work(struct delayed_work *dw)
{
	unsigned old;

	do {
		old = dw->work.work_disable;
		if (old == 0)
			return true;
	} while (atomic_cas_uint(&dw->work.work_disable, old, old - 1) != old);
	return old == 1;
}
