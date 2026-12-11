/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2000 Doug Rabson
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * From FreeBSD sys/kern/subr_taskqueue.c at e5fc61423efa, on mutex(9),
 * condvar(9), kthread(9), softint(9) and callout(9).
 *
 * A queue made by taskqueue_create() has an adaptive mutex: its
 * functions may be called from threads and from software interrupt
 * handlers.  A queue made by taskqueue_create_fast() has a spin mutex
 * at IPL_SCHED: tasks may be enqueued and cancelled from hardware
 * interrupt handlers up to that level as well.  Functions that wait
 * (drain, quiesce, free) are for threads only.
 *
 * Differences from the original:
 *
 * - Waiters sleep on condition variables of the queue; a finished task
 *   wakes them only when there are any.
 * - Cancelling a queued task wakes those who drain it: it will not run.
 * - taskqueue_free() waits for armed timeout tasks before it stops the
 *   threads, so those tasks run.
 * - A timeout task's handler takes the queue's lock itself and tells a
 *   cancelled or rescheduled timeout by the armed flag and
 *   callout_pending().
 * - There are no task flags for the network epoch, no threads in a
 *   process of their own, and no times finer than a clock tick.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/callout.h>
#include <sys/condvar.h>
#include <sys/cpu.h>
#include <sys/intr.h>
#include <sys/kcpuset.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/queue.h>
#include <sys/taskqueue.h>

static void	*taskqueue_giant_ih;
static void	*taskqueue_ih;
static void	*taskqueue_fast_ih;
static void	 taskqueue_fast_enqueue(void *);
static void	 taskqueue_swi_enqueue(void *);
static void	 taskqueue_swi_giant_enqueue(void *);
static void	 taskqueue_thread_loop(void *);

struct taskqueue_busy {
	struct task		*tb_running;
	u_int			 tb_seq;
	bool			 tb_canceling;
	LIST_ENTRY(taskqueue_busy) tb_link;
};

/*
 * All members but the last four are protected by tq_lock; those are
 * constant once the queue is in use.
 */
struct taskqueue {
	STAILQ_HEAD(, task)	tq_queue;
	LIST_HEAD(, taskqueue_busy) tq_active;
	struct task		*tq_hint;
	u_int			tq_seq;
	int			tq_callouts;
	u_int			tq_waiters;	/* sleeping on tq_done_cv */
	int			tq_tcount;	/* threads not yet exited */
	int			tq_flags;
	kmutex_t		tq_lock;
	kcondvar_t		tq_work_cv;	/* threads: work or the end */
	kcondvar_t		tq_done_cv;	/* a task or barrier finished */
	kcondvar_t		tq_term_cv;	/* taskqueue_free */
	struct lwp		**tq_threads;
	int			tq_nthreads;	/* size of tq_threads */
	kcpuset_t		*tq_cpuset;	/* CPUs of the threads */
	taskqueue_enqueue_fn	tq_enqueue;
	void			*tq_context;
	taskqueue_callback_fn	tq_callbacks[TASKQUEUE_NUM_CALLBACKS];
	void			*tq_cb_contexts[TASKQUEUE_NUM_CALLBACKS];
	char			tq_name[TASKQUEUE_NAMELEN];
};

#define	TQ_FLAGS_ACTIVE		(1 << 0)
#define	TQ_FLAGS_BLOCKED	(1 << 1)

#define	DT_CALLOUT_ARMED	(1 << 0)
#define	DT_DRAIN_IN_PROGRESS	(1 << 1)

#define	TQ_LOCK(tq)		mutex_enter(&(tq)->tq_lock)
#define	TQ_UNLOCK(tq)		mutex_exit(&(tq)->tq_lock)
#define	TQ_ASSERT_LOCKED(tq)	KASSERT(mutex_owned(&(tq)->tq_lock))

static void	taskqueue_timeout_func(void *);

void
_timeout_task_init(struct taskqueue *queue, struct timeout_task *timeout_task,
    int priority, task_fn_t func, void *context)
{

	TASK_INIT(&timeout_task->t, priority, func, context);
	callout_init(&timeout_task->c, CALLOUT_MPSAFE);
	callout_setfunc(&timeout_task->c, taskqueue_timeout_func,
	    timeout_task);
	timeout_task->q = queue;
	timeout_task->f = 0;
}

/*
 * Wait for a task or a barrier to finish.
 */
static void
taskqueue_wait_done(struct taskqueue *tq)
{

	TQ_ASSERT_LOCKED(tq);
	tq->tq_waiters++;
	cv_wait(&tq->tq_done_cv, &tq->tq_lock);
	tq->tq_waiters--;
}

static struct taskqueue_busy *
task_get_busy(struct taskqueue *queue, struct task *task)
{
	struct taskqueue_busy *tb;

	TQ_ASSERT_LOCKED(queue);
	LIST_FOREACH(tb, &queue->tq_active, tb_link) {
		if (tb->tb_running == task)
			return (tb);
	}
	return (NULL);
}

static struct taskqueue *
_taskqueue_create(const char *name, int mflags,
    taskqueue_enqueue_fn enqueue, void *context, int ipl)
{
	struct taskqueue *queue;

	queue = kmem_zalloc(sizeof(*queue),
	    (mflags & M_NOWAIT) != 0 ? KM_NOSLEEP : KM_SLEEP);
	if (queue == NULL)
		return (NULL);

	snprintf(queue->tq_name, sizeof(queue->tq_name), "%s",
	    (name) ? name : "taskqueue");

	STAILQ_INIT(&queue->tq_queue);
	LIST_INIT(&queue->tq_active);
	queue->tq_enqueue = enqueue;
	queue->tq_context = context;
	queue->tq_flags |= TQ_FLAGS_ACTIVE;
	mutex_init(&queue->tq_lock, MUTEX_DEFAULT, ipl);
	cv_init(&queue->tq_work_cv, "taskq");
	cv_init(&queue->tq_done_cv, "tqdrain");
	cv_init(&queue->tq_term_cv, "tqfree");

	return (queue);
}

struct taskqueue *
taskqueue_create(const char *name, int mflags,
    taskqueue_enqueue_fn enqueue, void *context)
{

	return _taskqueue_create(name, mflags, enqueue, context, IPL_NONE);
}

struct taskqueue *
taskqueue_create_fast(const char *name, int mflags,
    taskqueue_enqueue_fn enqueue, void *context)
{

	return _taskqueue_create(name, mflags, enqueue, context, IPL_SCHED);
}

void
taskqueue_set_callback(struct taskqueue *queue,
    enum taskqueue_callback_type cb_type, taskqueue_callback_fn callback,
    void *context)
{

	KASSERTMSG(((cb_type >= TASKQUEUE_CALLBACK_TYPE_MIN) &&
	    (cb_type <= TASKQUEUE_CALLBACK_TYPE_MAX)),
	    "Callback type %d not valid, must be %d-%d", cb_type,
	    TASKQUEUE_CALLBACK_TYPE_MIN, TASKQUEUE_CALLBACK_TYPE_MAX);
	KASSERTMSG((queue->tq_callbacks[cb_type] == NULL),
	    "Re-initialization of taskqueue callback?");

	queue->tq_callbacks[cb_type] = callback;
	queue->tq_cb_contexts[cb_type] = context;
}

/*
 * An armed timeout task has fired, was cancelled, or a hold on the
 * queue's end was released.
 */
static void
taskqueue_callout_done(struct taskqueue *tq)
{

	TQ_ASSERT_LOCKED(tq);
	KASSERT(tq->tq_callouts > 0);
	if (--tq->tq_callouts == 0)
		cv_broadcast(&tq->tq_term_cv);
}

void
taskqueue_free(struct taskqueue *queue)
{
	int i;

	ASSERT_SLEEPABLE();

	TQ_LOCK(queue);
	/*
	 * Let armed timeout tasks fire while the threads still run, so
	 * their tasks run too.
	 */
	while (queue->tq_callouts > 0)
		cv_wait(&queue->tq_term_cv, &queue->tq_lock);
	queue->tq_flags &= ~(TQ_FLAGS_ACTIVE | TQ_FLAGS_BLOCKED);
	while (queue->tq_tcount > 0 || queue->tq_callouts > 0) {
		cv_broadcast(&queue->tq_work_cv);
		cv_wait(&queue->tq_term_cv, &queue->tq_lock);
	}
	KASSERTMSG(LIST_EMPTY(&queue->tq_active), "Tasks still running?");
	KASSERTMSG(queue->tq_nthreads == 0 || STAILQ_EMPTY(&queue->tq_queue),
	    "Tasks left on the queue");
	KASSERTMSG(queue->tq_callouts == 0, "Armed timeout tasks");
	TQ_UNLOCK(queue);

	for (i = 0; i < queue->tq_nthreads; i++) {
		if (queue->tq_threads[i] != NULL)
			(void)kthread_join(queue->tq_threads[i]);
	}
	if (queue->tq_threads != NULL)
		kmem_free(queue->tq_threads,
		    sizeof(queue->tq_threads[0]) * queue->tq_nthreads);
	if (queue->tq_cpuset != NULL)
		kcpuset_destroy(queue->tq_cpuset);
	cv_destroy(&queue->tq_work_cv);
	cv_destroy(&queue->tq_done_cv);
	cv_destroy(&queue->tq_term_cv);
	mutex_destroy(&queue->tq_lock);
	kmem_free(queue, sizeof(*queue));
}

/*
 * Returns with the lock released.
 */
static int
taskqueue_enqueue_locked(struct taskqueue *queue, struct task *task, int flags)
{
	struct task *ins;
	struct task *prev;
	struct taskqueue_busy *tb;

	TQ_ASSERT_LOCKED(queue);
	KASSERTMSG(task->ta_func != NULL, "enqueueing task with NULL func");
	/*
	 * Ignore canceling task if requested.
	 */
	if (__predict_false((flags & TASKQUEUE_FAIL_IF_CANCELING) != 0)) {
		tb = task_get_busy(queue, task);
		if (tb != NULL && tb->tb_canceling) {
			TQ_UNLOCK(queue);
			return (ECANCELED);
		}
	}

	/*
	 * Count multiple enqueues.
	 */
	if (task->ta_pending) {
		if (__predict_false((flags & TASKQUEUE_FAIL_IF_PENDING) != 0)) {
			TQ_UNLOCK(queue);
			return (EEXIST);
		}
		if (task->ta_pending < USHRT_MAX)
			task->ta_pending++;
		TQ_UNLOCK(queue);
		return (0);
	}

	/*
	 * Optimise cases when all tasks use small set of priorities.
	 * In case of only one priority we always insert at the end.
	 * In case of two tq_hint typically gives the insertion point.
	 * In case of more then two tq_hint should halve the search.
	 */
	prev = STAILQ_LAST(&queue->tq_queue, task, ta_link);
	if (!prev || prev->ta_priority >= task->ta_priority) {
		STAILQ_INSERT_TAIL(&queue->tq_queue, task, ta_link);
	} else {
		prev = queue->tq_hint;
		if (prev && prev->ta_priority >= task->ta_priority) {
			ins = STAILQ_NEXT(prev, ta_link);
		} else {
			prev = NULL;
			ins = STAILQ_FIRST(&queue->tq_queue);
		}
		for (; ins; prev = ins, ins = STAILQ_NEXT(ins, ta_link))
			if (ins->ta_priority < task->ta_priority)
				break;

		if (prev) {
			STAILQ_INSERT_AFTER(&queue->tq_queue, prev, task,
			    ta_link);
			queue->tq_hint = task;
		} else
			STAILQ_INSERT_HEAD(&queue->tq_queue, task, ta_link);
	}

	task->ta_pending = 1;
	if ((queue->tq_flags & TQ_FLAGS_BLOCKED) == 0)
		queue->tq_enqueue(queue->tq_context);
	TQ_UNLOCK(queue);

	return (0);
}

int
taskqueue_enqueue_flags(struct taskqueue *queue, struct task *task, int flags)
{
	int res;

	TQ_LOCK(queue);
	res = taskqueue_enqueue_locked(queue, task, flags);
	/* The lock is released inside. */

	return (res);
}

int
taskqueue_enqueue(struct taskqueue *queue, struct task *task)
{
	return (taskqueue_enqueue_flags(queue, task, 0));
}

/*
 * The callout of a timeout task.  The callout does not know the
 * queue's lock, so between the callout's firing and this function's
 * taking the lock the timeout may have been cancelled (the armed flag
 * is clear) or set to a new time (the callout is pending again).  One
 * callout's handler never runs twice at once, so there is no third
 * case.
 */
static void
taskqueue_timeout_func(void *arg)
{
	struct taskqueue *queue;
	struct timeout_task *timeout_task;

	timeout_task = arg;
	queue = timeout_task->q;
	TQ_LOCK(queue);
	if ((timeout_task->f & DT_CALLOUT_ARMED) == 0 ||
	    callout_pending(&timeout_task->c)) {
		TQ_UNLOCK(queue);
		return;
	}
	timeout_task->f &= ~DT_CALLOUT_ARMED;
	taskqueue_callout_done(queue);
	taskqueue_enqueue_locked(timeout_task->q, &timeout_task->t, 0);
	/* The lock is released inside. */
}

int
taskqueue_enqueue_timeout(struct taskqueue *queue,
    struct timeout_task *timeout_task, int nticks)
{
	int res;

	TQ_LOCK(queue);
	KASSERTMSG(timeout_task->q == NULL || timeout_task->q == queue,
	    "Migrated queue");
	timeout_task->q = queue;
	res = timeout_task->t.ta_pending;
	if (timeout_task->f & DT_DRAIN_IN_PROGRESS) {
		/* Do nothing */
		TQ_UNLOCK(queue);
		res = -1;
	} else if (nticks == 0) {
		taskqueue_enqueue_locked(queue, &timeout_task->t, 0);
		/* The lock is released inside. */
	} else {
		if ((timeout_task->f & DT_CALLOUT_ARMED) != 0) {
			res++;
		} else {
			queue->tq_callouts++;
			timeout_task->f |= DT_CALLOUT_ARMED;
			if (nticks < 0)
				nticks = -nticks; /* Ignore overflow. */
		}
		if (nticks > 0)
			callout_schedule(&timeout_task->c, nticks);
		TQ_UNLOCK(queue);
	}
	return (res);
}

static void
taskqueue_task_nop_fn(void *context, int pending)
{
}

/*
 * The function below puts a record that is on its stack on a list of
 * the queue and takes it off again before it returns.  GCC cannot see
 * the second half.
 */
#if defined(__GNUC__) && !defined(__clang__) && __GNUC_PREREQ__(12, 0)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdangling-pointer"
#endif
/*
 * Block until all currently queued tasks in this taskqueue
 * have begun execution.  Tasks queued during execution of
 * this function are ignored.
 */
static int
taskqueue_drain_tq_queue(struct taskqueue *queue)
{
	struct task t_barrier;

	if (STAILQ_EMPTY(&queue->tq_queue))
		return (0);

	/*
	 * Enqueue our barrier after all current tasks, but with
	 * the highest priority so that newly queued tasks cannot
	 * pass it.  Because of the high priority, we can not use
	 * taskqueue_enqueue_locked directly (which drops the lock
	 * anyway) so just insert it at tail while we have the
	 * queue lock.
	 */
	TASK_INIT(&t_barrier, UCHAR_MAX, taskqueue_task_nop_fn, &t_barrier);
	STAILQ_INSERT_TAIL(&queue->tq_queue, &t_barrier, ta_link);
	queue->tq_hint = &t_barrier;
	t_barrier.ta_pending = 1;

	/*
	 * Once the barrier has executed, all previously queued tasks
	 * have completed or are currently executing.
	 */
	while (t_barrier.ta_pending != 0 ||
	    task_get_busy(queue, &t_barrier) != NULL)
		taskqueue_wait_done(queue);
	return (1);
}

#if defined(__GNUC__) && !defined(__clang__) && __GNUC_PREREQ__(12, 0)
#pragma GCC diagnostic pop
#endif

/*
 * Block until all currently executing tasks for this taskqueue
 * complete.  Tasks that begin execution during the execution
 * of this function are ignored.
 */
static int
taskqueue_drain_tq_active(struct taskqueue *queue)
{
	struct taskqueue_busy *tb;
	u_int seq;

	if (LIST_EMPTY(&queue->tq_active))
		return (0);

	/* Block taskqueue_free(). */
	queue->tq_callouts++;

	/* Wait for any active task with sequence from the past. */
	seq = queue->tq_seq;
restart:
	LIST_FOREACH(tb, &queue->tq_active, tb_link) {
		if (tb->tb_running != NULL && (int)(tb->tb_seq - seq) <= 0) {
			taskqueue_wait_done(queue);
			goto restart;
		}
	}

	/* Release taskqueue_free(). */
	taskqueue_callout_done(queue);
	return (1);
}

void
taskqueue_block(struct taskqueue *queue)
{

	TQ_LOCK(queue);
	queue->tq_flags |= TQ_FLAGS_BLOCKED;
	TQ_UNLOCK(queue);
}

void
taskqueue_unblock(struct taskqueue *queue)
{

	TQ_LOCK(queue);
	queue->tq_flags &= ~TQ_FLAGS_BLOCKED;
	if (!STAILQ_EMPTY(&queue->tq_queue))
		queue->tq_enqueue(queue->tq_context);
	TQ_UNLOCK(queue);
}

/*
 * The function below puts a record that is on its stack on a list of
 * the queue and takes it off again before it returns.  GCC cannot see
 * the second half.
 */
#if defined(__GNUC__) && !defined(__clang__) && __GNUC_PREREQ__(12, 0)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdangling-pointer"
#endif
/*
 * Run the queued tasks, highest priority first, until the queue is
 * empty.  The lock is released around each task.
 *
 * A block is not looked at here.  It keeps an enqueue from notifying,
 * so a thread that is idle stays idle; one that is at work, or was
 * notified before the block, takes what is queued.  Callers block a
 * queue and then drain a task of it, which returns only because of
 * this.
 */
static void
taskqueue_run_locked(struct taskqueue *queue)
{
	struct taskqueue_busy tb;
	struct task *task;
	int pending;

	KASSERTMSG(queue != NULL, "tq is NULL");
	TQ_ASSERT_LOCKED(queue);
	tb.tb_running = NULL;
	LIST_INSERT_HEAD(&queue->tq_active, &tb, tb_link);

	while ((task = STAILQ_FIRST(&queue->tq_queue)) != NULL) {
		STAILQ_REMOVE_HEAD(&queue->tq_queue, ta_link);
		if (queue->tq_hint == task)
			queue->tq_hint = NULL;
		pending = task->ta_pending;
		KASSERT(pending > 0);
		task->ta_pending = 0;
		tb.tb_running = task;
		tb.tb_seq = ++queue->tq_seq;
		tb.tb_canceling = false;
		TQ_UNLOCK(queue);

		KASSERTMSG(task->ta_func != NULL, "task->ta_func is NULL");
		task->ta_func(task->ta_context, pending);

		TQ_LOCK(queue);
		/* The task may be gone by now: do not look at it. */
		tb.tb_running = NULL;
		if (__predict_false(queue->tq_waiters != 0))
			cv_broadcast(&queue->tq_done_cv);
	}
	LIST_REMOVE(&tb, tb_link);
}
#if defined(__GNUC__) && !defined(__clang__) && __GNUC_PREREQ__(12, 0)
#pragma GCC diagnostic pop
#endif

void
taskqueue_run(struct taskqueue *queue)
{

	TQ_LOCK(queue);
	taskqueue_run_locked(queue);
	TQ_UNLOCK(queue);
}

/*
 * Only use this function in single threaded contexts. It returns
 * non-zero if the given task is either pending or running. Else the
 * task is idle and can be queued again or freed.
 */
int
taskqueue_poll_is_busy(struct taskqueue *queue, struct task *task)
{
	int retval;

	TQ_LOCK(queue);
	retval = task->ta_pending > 0 || task_get_busy(queue, task) != NULL;
	TQ_UNLOCK(queue);

	return (retval);
}

static int
taskqueue_cancel_locked(struct taskqueue *queue, struct task *task,
    u_int *pendp)
{
	struct taskqueue_busy *tb;
	int retval = 0;

	if (task->ta_pending > 0) {
		STAILQ_REMOVE(&queue->tq_queue, task, task, ta_link);
		if (queue->tq_hint == task)
			queue->tq_hint = NULL;
		/* Someone may be draining the task that now never runs. */
		if (__predict_false(queue->tq_waiters != 0))
			cv_broadcast(&queue->tq_done_cv);
	}
	if (pendp != NULL)
		*pendp = task->ta_pending;
	task->ta_pending = 0;
	tb = task_get_busy(queue, task);
	if (tb != NULL) {
		tb->tb_canceling = true;
		retval = EBUSY;
	}

	return (retval);
}

int
taskqueue_cancel(struct taskqueue *queue, struct task *task, u_int *pendp)
{
	int error;

	TQ_LOCK(queue);
	error = taskqueue_cancel_locked(queue, task, pendp);
	TQ_UNLOCK(queue);

	return (error);
}

int
taskqueue_cancel_timeout(struct taskqueue *queue,
    struct timeout_task *timeout_task, u_int *pendp)
{
	u_int pending, pending1;
	int error;

	TQ_LOCK(queue);
	/*
	 * While the armed flag is set the timeout has not enqueued the
	 * task, whether the callout has fired or not.
	 */
	pending = 0;
	(void)callout_stop(&timeout_task->c);
	error = taskqueue_cancel_locked(queue, &timeout_task->t, &pending1);
	if ((timeout_task->f & DT_CALLOUT_ARMED) != 0) {
		timeout_task->f &= ~DT_CALLOUT_ARMED;
		taskqueue_callout_done(queue);
		pending = 1;
	}
	TQ_UNLOCK(queue);

	if (pendp != NULL)
		*pendp = pending + pending1;
	return (error);
}

void
taskqueue_drain(struct taskqueue *queue, struct task *task)
{

	ASSERT_SLEEPABLE();

	TQ_LOCK(queue);
	while (task->ta_pending != 0 || task_get_busy(queue, task) != NULL)
		taskqueue_wait_done(queue);
	TQ_UNLOCK(queue);
}

void
taskqueue_drain_all(struct taskqueue *queue)
{

	ASSERT_SLEEPABLE();

	TQ_LOCK(queue);
	(void)taskqueue_drain_tq_queue(queue);
	(void)taskqueue_drain_tq_active(queue);
	TQ_UNLOCK(queue);
}

void
taskqueue_drain_timeout(struct taskqueue *queue,
    struct timeout_task *timeout_task)
{

	ASSERT_SLEEPABLE();

	/*
	 * Set flag to prevent timer from re-starting during drain:
	 */
	TQ_LOCK(queue);
	KASSERTMSG((timeout_task->f & DT_DRAIN_IN_PROGRESS) == 0,
	    "Drain already in progress");
	timeout_task->f |= DT_DRAIN_IN_PROGRESS;
	TQ_UNLOCK(queue);

	callout_halt(&timeout_task->c, NULL);

	/*
	 * A timeout that had not fired was stopped and is no longer
	 * armed.
	 */
	TQ_LOCK(queue);
	if ((timeout_task->f & DT_CALLOUT_ARMED) != 0) {
		timeout_task->f &= ~DT_CALLOUT_ARMED;
		taskqueue_callout_done(queue);
	}
	TQ_UNLOCK(queue);

	taskqueue_drain(queue, &timeout_task->t);

	/*
	 * Clear flag to allow timer to re-start:
	 */
	TQ_LOCK(queue);
	timeout_task->f &= ~DT_DRAIN_IN_PROGRESS;
	TQ_UNLOCK(queue);
}

void
taskqueue_quiesce(struct taskqueue *queue)
{
	int ret;

	ASSERT_SLEEPABLE();

	TQ_LOCK(queue);
	do {
		ret = taskqueue_drain_tq_queue(queue);
		if (ret == 0)
			ret = taskqueue_drain_tq_active(queue);
	} while (ret != 0);
	TQ_UNLOCK(queue);
}

/*
 * A software interrupt runs on the CPU that schedules it.
 */
static void
taskqueue_swi_sched(void *ih)
{

	kpreempt_disable();
	softint_schedule(ih);
	kpreempt_enable();
}

static void
taskqueue_swi_enqueue(void *context)
{
	taskqueue_swi_sched(taskqueue_ih);
}

static void
taskqueue_swi_run(void *dummy)
{
	taskqueue_run(taskqueue_swi);
}

static void
taskqueue_swi_giant_enqueue(void *context)
{
	taskqueue_swi_sched(taskqueue_giant_ih);
}

static void
taskqueue_swi_giant_run(void *dummy)
{
	taskqueue_run(taskqueue_swi_giant);
}

static void
taskqueue_fast_enqueue(void *context)
{
	taskqueue_swi_sched(taskqueue_fast_ih);
}

static void
taskqueue_fast_run(void *dummy)
{
	taskqueue_run(taskqueue_fast);
}

static int
_taskqueue_start_threads(struct taskqueue **tqp, int count, pri_t pri,
    const kcpuset_t *mask, const char *name, va_list ap)
{
	char ktname[MAXCOMLEN + 1];
	struct taskqueue *tq;
	int i, error;

	if (count <= 0)
		return (EINVAL);

	vsnprintf(ktname, sizeof(ktname), name, ap);
	tq = *tqp;
	KASSERT(tq->tq_threads == NULL);

	/*
	 * Each thread restricts itself to the set before it looks at
	 * the queue, so the set is there before the first thread is.
	 */
	if (mask != NULL)
		kcpuset_clone(&tq->tq_cpuset, mask);

	tq->tq_threads = kmem_zalloc(sizeof(tq->tq_threads[0]) * count,
	    KM_SLEEP);
	tq->tq_nthreads = count;

	for (i = 0; i < count; i++) {
		/*
		 * Count the thread first: it may be at its end before
		 * kthread_create() returns.
		 */
		TQ_LOCK(tq);
		tq->tq_tcount++;
		TQ_UNLOCK(tq);
		if (count == 1)
			error = kthread_create(pri,
			    KTHREAD_MPSAFE | KTHREAD_MUSTJOIN, NULL,
			    taskqueue_thread_loop, tq, &tq->tq_threads[i],
			    "%s", ktname);
		else
			error = kthread_create(pri,
			    KTHREAD_MPSAFE | KTHREAD_MUSTJOIN, NULL,
			    taskqueue_thread_loop, tq, &tq->tq_threads[i],
			    "%s_%d", ktname, i);
		if (error) {
			/* should be ok to continue, taskqueue_free will dtrt */
			printf("%s: kthread_create(%s): error %d", __func__,
			    ktname, error);
			tq->tq_threads[i] = NULL;		/* paranoid */
			TQ_LOCK(tq);
			tq->tq_tcount--;
			TQ_UNLOCK(tq);
		}
	}
	TQ_LOCK(tq);
	i = tq->tq_tcount;
	TQ_UNLOCK(tq);
	if (i == 0) {
		kmem_free(tq->tq_threads, sizeof(tq->tq_threads[0]) * count);
		tq->tq_threads = NULL;
		tq->tq_nthreads = 0;
		if (tq->tq_cpuset != NULL) {
			kcpuset_destroy(tq->tq_cpuset);
			tq->tq_cpuset = NULL;
		}
		return (ENOMEM);
	}

	return (0);
}

int
taskqueue_start_threads(struct taskqueue **tqp, int count, pri_t pri,
    const char *name, ...)
{
	va_list ap;
	int error;

	va_start(ap, name);
	error = _taskqueue_start_threads(tqp, count, pri, NULL, name, ap);
	va_end(ap);
	return (error);
}

int
taskqueue_start_threads_cpuset(struct taskqueue **tqp, int count, pri_t pri,
    const kcpuset_t *mask, const char *name, ...)
{
	va_list ap;
	int error;

	va_start(ap, name);
	error = _taskqueue_start_threads(tqp, count, pri, mask, name, ap);
	va_end(ap);
	return (error);
}

static inline void
taskqueue_run_callback(struct taskqueue *tq,
    enum taskqueue_callback_type cb_type)
{
	taskqueue_callback_fn tq_callback;

	tq_callback = tq->tq_callbacks[cb_type];
	if (tq_callback != NULL)
		tq_callback(tq->tq_cb_contexts[cb_type]);
}

static void
taskqueue_thread_loop(void *arg)
{
	struct taskqueue *tq = arg;
	int error;

	/*
	 * Move to the CPUs of the queue before anything of the queue's
	 * runs: the switch takes this thread to one of them.
	 */
	if (tq->tq_cpuset != NULL) {
		error = lwp_setaffinity(curlwp, tq->tq_cpuset);
		if (error == 0)
			yield();
		else
			printf("%s: %s: cannot be kept to the CPU set: "
			    "error %d\n", __func__, tq->tq_name, error);
	}

	taskqueue_run_callback(tq, TASKQUEUE_CALLBACK_TYPE_INIT);
	TQ_LOCK(tq);
	while ((tq->tq_flags & TQ_FLAGS_ACTIVE) != 0) {
		taskqueue_run_locked(tq);
		/*
		 * Because taskqueue_run() can drop tq_lock, we need to
		 * check if the TQ_FLAGS_ACTIVE flag wasn't removed in the
		 * meantime, which means we missed a wakeup.
		 */
		if ((tq->tq_flags & TQ_FLAGS_ACTIVE) == 0)
			break;
		cv_wait(&tq->tq_work_cv, &tq->tq_lock);
	}
	taskqueue_run_locked(tq);
	/*
	 * This thread is on its way out, so just drop the lock temporarily
	 * in order to call the shutdown callback.  This allows the callback
	 * to look at the taskqueue, even just before it dies.
	 */
	TQ_UNLOCK(tq);
	taskqueue_run_callback(tq, TASKQUEUE_CALLBACK_TYPE_SHUTDOWN);
	TQ_LOCK(tq);

	/* rendezvous with thread that asked us to terminate */
	tq->tq_tcount--;
	cv_broadcast(&tq->tq_term_cv);
	TQ_UNLOCK(tq);
	kthread_exit(0);
}

void
taskqueue_thread_enqueue(void *context)
{
	struct taskqueue **tqp, *tq;

	tqp = context;
	tq = *tqp;
	TQ_ASSERT_LOCKED(tq);
	cv_signal(&tq->tq_work_cv);
}

int
taskqueue_member(struct taskqueue *queue, struct lwp *l)
{
	int i;

	for (i = 0; i < queue->tq_nthreads; i++) {
		if (queue->tq_threads[i] == l)
			return (1);
	}
	return (0);
}

TASKQUEUE_DEFINE(swi, taskqueue_swi_enqueue, NULL,
    taskqueue_ih = softint_establish(SOFTINT_CLOCK | SOFTINT_MPSAFE,
	taskqueue_swi_run, NULL));

TASKQUEUE_DEFINE(swi_giant, taskqueue_swi_giant_enqueue, NULL,
    taskqueue_giant_ih = softint_establish(SOFTINT_CLOCK,
	taskqueue_swi_giant_run, NULL));

TASKQUEUE_DEFINE_THREAD(thread);

TASKQUEUE_FAST_DEFINE(fast, taskqueue_fast_enqueue, NULL,
    taskqueue_fast_ih = softint_establish(SOFTINT_CLOCK | SOFTINT_MPSAFE,
	taskqueue_fast_run, NULL));

/*
 * Create the queues defined with TASKQUEUE_DEFINE() and its kin.
 */
void
taskqueue_init(void)
{
	__link_set_decl(taskqueue_defs, const struct taskqueue_def);
	const struct taskqueue_def * const *tdp, *td;

	__link_set_foreach(tdp, taskqueue_defs) {
		td = *tdp;
		if (td->td_fast)
			*td->td_queue = taskqueue_create_fast(td->td_name,
			    M_WAITOK, td->td_enqueue, td->td_context);
		else
			*td->td_queue = taskqueue_create(td->td_name,
			    M_WAITOK, td->td_enqueue, td->td_context);
		td->td_init();
	}
}
