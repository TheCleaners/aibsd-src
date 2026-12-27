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

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/kernel.h>
#include <sys/mutex.h>
#include <sys/poll.h>
#include <sys/select.h>

#include <linux/sched.h>
#include <linux/spinlock.h>
#include <linux/wait.h>

/*
 * Implementation of <linux/wait.h>; see the comment there.
 */

void
linux_init_waitqueue_head(wait_queue_head_t *wq)
{

	mutex_init(&wq->lock.sl_lock, MUTEX_NODEBUG, IPL_VM);
	cv_init(&wq->cv, "lnxwaitq");
	wq->gen = 0;
	wq->selinfo = NULL;
	INIT_LIST_HEAD(&wq->head);
}

static void
wake_locked(wait_queue_head_t *wq)
{
	wait_queue_entry_t *e, *next;

	KASSERT(mutex_owned(&wq->lock.sl_lock));
	/* Entries' callbacks first; each may remove its own entry.  */
	list_for_each_entry_safe(e, next, &wq->head, entry)
		(*e->func)(e, TASK_NORMAL, 0, NULL);
	wq->gen++;
	cv_broadcast(&wq->cv);
}

/*
 * The caller holds wq->lock, so selnotify -- which may run kqueue
 * filters taking other locks -- happens under it.  Only used by Linux
 * code that already holds the queue lock; poll queues normally see
 * linux___wake_up_all, which notifies after unlocking.
 */
void
linux___wake_up_all_locked(wait_queue_head_t *wq)
{

	wake_locked(wq);
	if (wq->selinfo != NULL)
		linux_file_selnotify(wq->selinfo);
}

void
linux___wake_up_all(wait_queue_head_t *wq)
{
	struct selinfo *sel;

	mutex_spin_enter(&wq->lock.sl_lock);
	wake_locked(wq);
	sel = wq->selinfo;
	mutex_spin_exit(&wq->lock.sl_lock);

	if (sel != NULL)
		linux_file_selnotify(sel);
}

/*
 * The function of a wait_event* sleeper's entry.  Called like any
 * entry's function, with wq->lock held: by wake_locked, or by Linux
 * code that walks a queue's entries itself instead of calling wake_up
 * (i915_sw_fence).  It leaves the queue, as Linux's sleepers do.
 */
static int
waitqueue_sleeper_wake(wait_queue_entry_t *e, unsigned int mode __unused,
    int sync __unused, void *key __unused)
{
	wait_queue_head_t *const wq = e->private;

	list_del_init(&e->entry);
	wq->gen++;
	cv_broadcast(&wq->cv);
	return 1;
}

void
linux___waitqueue_sleeper_init(wait_queue_head_t *wq, wait_queue_entry_t *e)
{

	init_waitqueue_func_entry(e, waitqueue_sleeper_wake);
	e->private = wq;
}

/*
 * Queue the sleeper's entry unless it is queued, before the caller
 * evaluates its condition: from here on, both a wake_up and a walk of
 * the entries change wq->gen, whose value now is returned.
 */
uint64_t
linux___waitqueue_enter(wait_queue_head_t *wq, wait_queue_entry_t *e,
    bool locked)
{
	uint64_t gen;

	if (!locked)
		mutex_spin_enter(&wq->lock.sl_lock);
	if (list_empty(&e->entry))
		__add_wait_queue(wq, e);
	gen = wq->gen;
	if (!locked)
		mutex_spin_exit(&wq->lock.sl_lock);

	return gen;
}

void
linux___waitqueue_leave(wait_queue_head_t *wq, wait_queue_entry_t *e,
    bool locked)
{

	if (!locked)
		mutex_spin_enter(&wq->lock.sl_lock);
	if (!list_empty(&e->entry))
		list_del_init(&e->entry);
	if (!locked)
		mutex_spin_exit(&wq->lock.sl_lock);
}

/*
 * linux___waitqueue_sleep(wq, gen, intr, timeoutp, extlock, locked)
 *
 *	Sleep until wq->gen differs from gen (a wakeup happened since the
 *	caller's snapshot), the timeout expires, or, if intr, a signal
 *	arrives.  Releases extlock, if any, while asleep.  If locked, the
 *	caller already holds wq->lock and keeps holding it on return.
 *
 *	timeoutp is NULL for no timeout; otherwise *timeoutp is the
 *	remaining time in ticks, updated on return.  Values of
 *	MAX_SCHEDULE_TIMEOUT or more mean `forever'.
 *
 *	Returns 0, or -ERESTARTSYS if interrupted by a signal.  An
 *	expired timeout returns 0 with *timeoutp == 0.
 */
int
linux___waitqueue_sleep(wait_queue_head_t *wq, uint64_t gen, bool intr,
    long *timeoutp, spinlock_t *extlock, bool locked)
{
	int error = 0;

	if (!locked)
		mutex_spin_enter(&wq->lock.sl_lock);
	if (extlock != NULL)
		spin_unlock(extlock);

	while (wq->gen == gen) {
		if (timeoutp == NULL || *timeoutp >= MAX_SCHEDULE_TIMEOUT) {
			error = intr ? cv_wait_sig(&wq->cv, &wq->lock.sl_lock) :
			    (cv_wait(&wq->cv, &wq->lock.sl_lock), 0);
		} else {
			const int start = getticks();
			const int ticks = MAX(1, MIN(*timeoutp, INT_MAX/2));
			int end;

			error = intr ?
			    cv_timedwait_sig(&wq->cv, &wq->lock.sl_lock, ticks) :
			    cv_timedwait(&wq->cv, &wq->lock.sl_lock, ticks);
			end = getticks();
			*timeoutp -= MIN(*timeoutp, (long)(unsigned)(end - start));
			if (error == EWOULDBLOCK) {
				*timeoutp = 0;
				error = 0;
				break;
			}
		}
		if (error)
			break;
	}

	if (!locked)
		mutex_spin_exit(&wq->lock.sl_lock);
	if (extlock != NULL)
		spin_lock(extlock);

	if (error == EINTR || error == ERESTART)
		return -ERESTARTSYS;
	KASSERTMSG(error == 0, "error=%d", error);
	return 0;
}

/* Entry waits; see <linux/wait.h>.  */

int
linux_autoremove_wake_function(wait_queue_entry_t *e, unsigned int mode,
    int sync __unused, void *key __unused)
{
	int woken = wake_up_state(e->private, mode);

	if (woken)
		list_del_init(&e->entry);
	return woken;
}

void
linux_prepare_to_wait(wait_queue_head_t *wq, wait_queue_entry_t *e, int state)
{
	unsigned long flags;

	e->flags &= ~WQ_FLAG_EXCLUSIVE;
	spin_lock_irqsave(&wq->lock, flags);
	if (list_empty(&e->entry))
		__add_wait_queue(wq, e);
	set_current_state(state);
	spin_unlock_irqrestore(&wq->lock, flags);
}

void
linux_prepare_to_wait_exclusive(wait_queue_head_t *wq, wait_queue_entry_t *e,
    int state)
{
	unsigned long flags;

	e->flags |= WQ_FLAG_EXCLUSIVE;
	spin_lock_irqsave(&wq->lock, flags);
	if (list_empty(&e->entry))
		__add_wait_queue_entry_tail(wq, e);
	set_current_state(state);
	spin_unlock_irqrestore(&wq->lock, flags);
}

void
linux_finish_wait(wait_queue_head_t *wq, wait_queue_entry_t *e)
{
	unsigned long flags;

	__set_current_state(TASK_RUNNING);
	spin_lock_irqsave(&wq->lock, flags);
	if (!list_empty(&e->entry))
		list_del_init(&e->entry);
	spin_unlock_irqrestore(&wq->lock, flags);
}

/*
 * Waking a waiter that checks a flag of its own entry (Linux's
 * wait_woken): the entry is marked before the task is woken, so a
 * wakeup that comes before the waiter sleeps is not lost.
 */
int
linux_woken_wake_function(wait_queue_entry_t *e, unsigned int mode,
    int sync __unused, void *key __unused)
{

	/* Pairs with the waiter's set_current_state, which is a barrier. */
	membar_producer();
	e->flags |= WQ_FLAG_WOKEN;
	membar_sync();
	return wake_up_state(e->private, mode);
}

/*
 * Waiting on a variable (wait_var_event, wake_up_var): the queue is
 * one of a table's, found by the variable's address, so that the
 * variable needs no queue of its own.  Unrelated variables may share a
 * queue; waiters test their own condition after every wakeup.
 */
#define	LINUX_VAR_WAITQ_BITS	8
static wait_queue_head_t linux_var_waitq[1 << LINUX_VAR_WAITQ_BITS];

void
linux_wait_init(void)
{
	unsigned i;

	for (i = 0; i < __arraycount(linux_var_waitq); i++)
		init_waitqueue_head(&linux_var_waitq[i]);
}

void
linux_wait_fini(void)
{
	unsigned i;

	for (i = 0; i < __arraycount(linux_var_waitq); i++) {
		KASSERT(list_empty(&linux_var_waitq[i].head));
		cv_destroy(&linux_var_waitq[i].cv);
		mutex_destroy(&linux_var_waitq[i].lock.sl_lock);
	}
}

wait_queue_head_t *
linux___var_waitqueue(void *var)
{
	const uintptr_t v = (uintptr_t)var / CACHE_LINE_SIZE;

	return &linux_var_waitq[(v ^ (v >> LINUX_VAR_WAITQ_BITS) ^
		(v >> (2 * LINUX_VAR_WAITQ_BITS))) &
	    (__arraycount(linux_var_waitq) - 1)];
}

void
linux_wake_up_var(void *var)
{

	wake_up_all(linux___var_waitqueue(var));
}
