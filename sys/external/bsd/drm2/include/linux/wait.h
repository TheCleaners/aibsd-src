/*	$NetBSD: wait.h,v 1.2 2014/03/18 18:20:43 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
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

#ifndef _LINUX_WAIT_H_
#define _LINUX_WAIT_H_

/*
 * Linux wait queues on NetBSD condition variables.
 *
 * A wait queue is a spin lock (wq->lock, which Linux code may take
 * directly, e.g. for the *_locked variants), a condvar, and a wakeup
 * generation counter wq->gen, which every wake_up increments under the
 * lock.
 *
 * wait_event*(wq, cond) loops: put an entry on the queue and snapshot
 * gen, evaluate cond *without* holding wq->lock, and if false, sleep
 * until gen changes.  (Before all that cond is evaluated once with
 * nothing queued: if it is true the queue is not touched.)  A wakeup
 * between the snapshot and the sleep changes gen, so it is never lost,
 * provided -- as Linux requires -- the waker makes cond true before
 * calling wake_up.  Not holding wq->lock while evaluating cond means
 * cond may take other locks without lock-order trouble against wakers
 * that call wake_up with those locks held.
 *
 * Every wake_up wakes all waiters (Linux may wake only one `exclusive'
 * waiter); waiters recheck cond, so this costs time, not correctness.
 *
 * Linux never destroys wait queues, so the lock is MUTEX_NODEBUG and
 * nothing needs tearing down when the containing object is freed.
 *
 * If wq->selinfo is set (by NetBSD glue for a file's poll queue),
 * every wakeup also does selnotify on it.
 *
 * Entries (wait_queue_entry_t) are Linux's callbacks on a queue: added
 * with __add_wait_queue/add_wait_queue, each wakeup calls every entry's
 * func with wq->lock held, before waking the sleepers.  A func may
 * remove its own entry (__remove_wait_queue).  Drivers use them to act
 * at wakeup time (radeon signals fences that way).  A sleeper in
 * wait_event* has an entry too, so a driver that walks the entries and
 * calls their func itself, without wake_up, wakes it (i915_sw_fence).
 */

#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/mutex.h>
#include <sys/select.h>

#include <linux/errno.h>
#include <linux/list.h>
#include <linux/sched.h>
#include <linux/spinlock.h>

typedef struct wait_queue_head {
	spinlock_t		lock;
	kcondvar_t		cv;
	uint64_t		gen;
	struct selinfo		*selinfo;
	struct list_head	head;		/* wait_queue_entry_t.entry */
} wait_queue_head_t;

struct wait_queue_entry;
typedef int (*wait_queue_func_t)(struct wait_queue_entry *, unsigned int,
    int, void *);

typedef struct wait_queue_entry {
	unsigned int		flags;
	void			*private;
	wait_queue_func_t	func;
	struct list_head	entry;
} wait_queue_entry_t;

#define	WQ_FLAG_EXCLUSIVE	0x01
#define	WQ_FLAG_WOKEN		0x02	/* woken_wake_function ran */

static inline void
init_waitqueue_func_entry(wait_queue_entry_t *e, wait_queue_func_t func)
{

	e->flags = 0;
	e->private = NULL;
	e->func = func;
	INIT_LIST_HEAD(&e->entry);
}

/* Caller holds wq->lock.  */
static inline void
__add_wait_queue(wait_queue_head_t *wq, wait_queue_entry_t *e)
{

	KASSERT(spin_is_locked(&wq->lock));
	list_add(&e->entry, &wq->head);
}

static inline void
__add_wait_queue_entry_tail(wait_queue_head_t *wq, wait_queue_entry_t *e)
{

	KASSERT(spin_is_locked(&wq->lock));
	list_add_tail(&e->entry, &wq->head);
}

static inline void
__remove_wait_queue(wait_queue_head_t *wq, wait_queue_entry_t *e)
{

	KASSERT(spin_is_locked(&wq->lock));
	list_del(&e->entry);
}

static inline void
add_wait_queue(wait_queue_head_t *wq, wait_queue_entry_t *e)
{
	unsigned long flags;

	e->flags &= ~WQ_FLAG_EXCLUSIVE;
	spin_lock_irqsave(&wq->lock, flags);
	__add_wait_queue(wq, e);
	spin_unlock_irqrestore(&wq->lock, flags);
}

static inline void
remove_wait_queue(wait_queue_head_t *wq, wait_queue_entry_t *e)
{
	unsigned long flags;

	spin_lock_irqsave(&wq->lock, flags);
	__remove_wait_queue(wq, e);
	spin_unlock_irqrestore(&wq->lock, flags);
}

/*
 * Waiting with an entry, Linux's open-coded way:
 *
 *	DEFINE_WAIT(wait);
 *	for (;;) {
 *		prepare_to_wait(&wq, &wait, TASK_INTERRUPTIBLE);
 *		if (condition)
 *			break;
 *		schedule();	(or schedule_timeout)
 *	}
 *	finish_wait(&wq, &wait);
 *
 * The entry, on the queue from prepare_to_wait, wakes the task
 * (wake_up_state; see linux_task.c) and leaves the queue on wakeup.  A
 * wakeup between prepare_to_wait and schedule makes the task running
 * again, so schedule does not sleep: none is lost.
 */
#define	autoremove_wake_function	linux_autoremove_wake_function
#define	prepare_to_wait			linux_prepare_to_wait
#define	prepare_to_wait_exclusive	linux_prepare_to_wait_exclusive
#define	finish_wait			linux_finish_wait

int	autoremove_wake_function(wait_queue_entry_t *, unsigned int, int,
	    void *);
void	prepare_to_wait(wait_queue_head_t *, wait_queue_entry_t *, int);
void	prepare_to_wait_exclusive(wait_queue_head_t *, wait_queue_entry_t *,
	    int);
void	finish_wait(wait_queue_head_t *, wait_queue_entry_t *);

#define	DEFINE_WAIT_FUNC(name, function)				      \
	wait_queue_entry_t name = {					      \
		.private = current,					      \
		.func = (function),					      \
		.entry = LIST_HEAD_INIT((name).entry),			      \
	}
#define	init_wait(e) do							      \
{									      \
	wait_queue_entry_t *const __iw_e = (e);				      \
	init_waitqueue_func_entry(__iw_e, autoremove_wake_function);	      \
	__iw_e->private = current;					      \
} while (0)
#define	DEFINE_WAIT(name)	DEFINE_WAIT_FUNC(name, autoremove_wake_function)

#define	init_waitqueue_head	linux_init_waitqueue_head
/* The name and lock class are lockdep's.  */
#define	__init_waitqueue_head(wq, name, key)				      \
	((void)(name), (void)(key), init_waitqueue_head(wq))
#define	__wake_up_all		linux___wake_up_all
#define	__wake_up_all_locked	linux___wake_up_all_locked
#define	__waitqueue_sleeper_init	linux___waitqueue_sleeper_init
#define	__waitqueue_enter	linux___waitqueue_enter
#define	__waitqueue_leave	linux___waitqueue_leave
#define	__waitqueue_sleep	linux___waitqueue_sleep

void	init_waitqueue_head(wait_queue_head_t *);
void	__wake_up_all(wait_queue_head_t *);
void	__wake_up_all_locked(wait_queue_head_t *);
void	__waitqueue_sleeper_init(wait_queue_head_t *, wait_queue_entry_t *);
uint64_t __waitqueue_enter(wait_queue_head_t *, wait_queue_entry_t *, bool);
void	__waitqueue_leave(wait_queue_head_t *, wait_queue_entry_t *, bool);
int	__waitqueue_sleep(wait_queue_head_t *, uint64_t, bool, long *,
	    spinlock_t *, bool);

#define	wake_up(wq)				__wake_up_all(wq)
#define	wake_up_all(wq)				__wake_up_all(wq)
#define	wake_up_nr(wq, n)			((void)(n), __wake_up_all(wq))
#define	wake_up_interruptible(wq)		__wake_up_all(wq)
#define	wake_up_interruptible_all(wq)		__wake_up_all(wq)
#define	wake_up_poll(wq, mask)			((void)(mask), __wake_up_all(wq))
#define	wake_up_interruptible_poll(wq, mask)	((void)(mask), __wake_up_all(wq))
#define	wake_up_locked(wq)			__wake_up_all_locked(wq)
#define	wake_up_all_locked(wq)			__wake_up_all_locked(wq)

/*
 * waitqueue_active(wq)
 *
 *	True if somebody waits: a queued entry (sleepers in wait_event*
 *	have one too), or a poller, which has no entry here but attached
 *	its file's selinfo.  Drivers do not only skip a needless wake_up
 *	with it: amdkfd keeps an event signalled if nobody waited for it,
 *	so `yes' is not a safe answer in doubt.
 *
 *	As in Linux, a caller without the lock under which waiters queue
 *	themselves needs a barrier between making the condition true and
 *	this; wq_has_sleeper includes it.
 */
static inline bool
waitqueue_active(wait_queue_head_t *wq)
{

	return !list_empty(&wq->head) ||
	    atomic_load_relaxed(&wq->selinfo) != NULL;
}

static inline bool
wq_has_sleeper(wait_queue_head_t *wq)
{

	membar_sync();
	return waitqueue_active(wq);
}

/*
 * __wait_event(wq, cond, intr, timeout, extlock, locked)
 *
 *	Common loop.  timeout < 0 means no timeout; otherwise it is in
 *	ticks (jiffies).  extlock, if non-NULL, is a spin lock the caller
 *	holds while evaluating cond, released while asleep.  locked means
 *	the caller holds wq->lock itself.
 *
 *	Value: with a timeout, 0 if it expired with cond still false,
 *	else the remaining ticks, at least 1; without one, 0.  If intr
 *	and a signal arrived, -ERESTARTSYS.
 */
#define	__wait_event(wq, cond, intr, timeout, extlock, locked)		      \
	({								      \
		long __we_timeout = (timeout);				      \
		const bool __we_timed = __we_timeout >= 0;		      \
		wait_queue_head_t *const __we_wq = (wq);		      \
		wait_queue_entry_t __we_entry;				      \
		bool __we_queued = false;				      \
		uint64_t __we_gen = 0;					      \
		long __we_ret;						      \
		for (;;) {						      \
			if (__we_queued)				      \
				__we_gen = __waitqueue_enter(__we_wq,	      \
				    &__we_entry, (locked));		      \
			if (cond) {					      \
				__we_ret = __we_timed ?			      \
				    MAX(__we_timeout, 1) : 0;		      \
				break;					      \
			}						      \
			if (__we_timed && __we_timeout == 0) {		      \
				__we_ret = 0;				      \
				break;					      \
			}						      \
			if (!__we_queued) {				      \
				__waitqueue_sleeper_init(__we_wq,	      \
				    &__we_entry);			      \
				__we_queued = true;			      \
				continue;				      \
			}						      \
			__we_ret = __waitqueue_sleep(__we_wq, __we_gen, (intr), \
			    __we_timed ? &__we_timeout : NULL, (extlock),     \
			    (locked));					      \
			if (__we_ret)					      \
				break;					      \
		}							      \
		if (__we_queued)					      \
			__waitqueue_leave(__we_wq, &__we_entry, (locked));    \
		__we_ret;						      \
	})

#define	wait_event(wq, cond)						      \
	((void)__wait_event(&(wq), cond, false, -1L, NULL, false))
#define	wait_event_timeout(wq, cond, timeout)				      \
	__wait_event(&(wq), cond, false, (long)(timeout), NULL, false)
#define	wait_event_interruptible(wq, cond)				      \
	({ int __wei_ret = __wait_event(&(wq), cond, true, -1L, NULL, false); \
	   __wei_ret; })
#define	wait_event_interruptible_timeout(wq, cond, timeout)		      \
	__wait_event(&(wq), cond, true, (long)(timeout), NULL, false)
/* No separate notion of fatal signals here: any signal interrupts.  */
#define	wait_event_killable(wq, cond)					      \
	wait_event_interruptible(wq, cond)
#define	wait_event_killable_timeout(wq, cond, timeout)			      \
	wait_event_interruptible_timeout(wq, cond, timeout)

/*
 * Caller holds LOCK while evaluating cond: a spinlock_t, or the spin
 * mutex that stands for one inside another structure (an xarray's
 * xa_lock).  A spinlock_t is nothing but its mutex.
 */
#define	__wait_event_lockp(lock)					      \
	_Generic(&(lock),						      \
	    spinlock_t *: (spinlock_t *)(void *)&(lock),		      \
	    kmutex_t *: container_of((kmutex_t *)(void *)&(lock),	      \
		spinlock_t, sl_lock))
#define	wait_event_lock_irq(wq, cond, lock)				      \
	((void)__wait_event(&(wq), cond, false, -1L,			      \
	    __wait_event_lockp(lock), false))
#define	wait_event_lock_irq_timeout(wq, cond, lock, timeout)		      \
	__wait_event(&(wq), cond, false, (long)(timeout),		      \
	    __wait_event_lockp(lock), false)
#define	wait_event_interruptible_lock_irq(wq, cond, lock)		      \
	({ int __wei_ret = __wait_event(&(wq), cond, true, -1L,	      \
	       __wait_event_lockp(lock), false); __wei_ret; })
#define	wait_event_interruptible_lock_irq_timeout(wq, cond, lock, timeout)  \
	__wait_event(&(wq), cond, true, (long)(timeout),		      \
	    __wait_event_lockp(lock), false)

/* Caller holds wq.lock while evaluating cond.  */
#define	wait_event_interruptible_locked(wq, cond)			      \
	({ int __wei_ret = __wait_event(&(wq), cond, true, -1L, NULL, true); __wei_ret; })
#define	wait_event_interruptible_locked_irq(wq, cond)			      \
	wait_event_interruptible_locked(wq, cond)

/*
 * Waiting on a variable; see linux_wait.c.  A state other than
 * TASK_UNINTERRUPTIBLE lets a signal end the wait (-ERESTARTSYS).
 */
#define	woken_wake_function		linux_woken_wake_function
#define	__var_waitqueue			linux___var_waitqueue
#define	wake_up_var			linux_wake_up_var

int	woken_wake_function(wait_queue_entry_t *, unsigned int, int, void *);
wait_queue_head_t *__var_waitqueue(void *);
void	wake_up_var(void *);
void	linux_wait_init(void);
void	linux_wait_fini(void);

#define	___wait_var_event(var, cond, state, exclusive, ret, cmd)	      \
	({ int __wve_ret = __wait_event(__var_waitqueue(var), cond,	      \
		(state) != TASK_UNINTERRUPTIBLE, -1L, NULL, false);	      \
	   __wve_ret; })
#define	wait_var_event(var, cond)					      \
	((void)___wait_var_event(var, cond, TASK_UNINTERRUPTIBLE, 0, 0,	      \
	    schedule()))
#define	wait_var_event_killable(var, cond)				      \
	___wait_var_event(var, cond, TASK_KILLABLE, 0, 0, schedule())
#define	wait_var_event_interruptible(var, cond)				      \
	___wait_var_event(var, cond, TASK_INTERRUPTIBLE, 0, 0, schedule())

/*
 * Notify the poll and kqueue waiters of the Linux file whose selinfo a
 * wait queue carries (see poll_wait); linux_kfile.c.
 */
struct selinfo;
#define	linux_file_selnotify	linux_linux_file_selnotify
void	linux_file_selnotify(struct selinfo *);

#endif  /* _LINUX_WAIT_H_ */
