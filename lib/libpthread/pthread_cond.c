/*	$NetBSD: pthread_cond.c,v 1.81 2026/09/25 23:43:03 christos Exp $	*/

/*-
 * Copyright (c) 2001, 2006, 2007, 2008, 2020 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Nathan J. Williams and Andrew Doran.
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
__RCSID("$NetBSD: pthread_cond.c,v 1.81 2026/09/25 23:43:03 christos Exp $");

/* Need to use libc-private names for atomic operations. */
#include "../../common/lib/libc/atomic/atomic_op_namespace.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <errno.h>
#include <limits.h>
#include <sys/time.h>
#include <sys/types.h>

#include "pthread.h"
#include "pthread_int.h"
#include "reentrant.h"
#include "futex_private.h"

#define	atomic_load_relaxed(p)						      \
	atomic_load_explicit(p, memory_order_relaxed)

int	_sys___nanosleep50(const struct timespec *, struct timespec *);

int	_pthread_cond_has_waiters_np(pthread_cond_t *);

__weak_alias(pthread_cond_has_waiters_np,_pthread_cond_has_waiters_np)

__strong_alias(__libc_condattr_init,pthread_condattr_init)
__strong_alias(__libc_condattr_destroy,pthread_condattr_destroy)
__strong_alias(__libc_condattr_setclock,pthread_condattr_setclock)

__strong_alias(__libc_cond_init,pthread_cond_init)
__strong_alias(__libc_cond_signal,pthread_cond_signal)
__strong_alias(__libc_cond_broadcast,pthread_cond_broadcast)
__strong_alias(__libc_cond_wait,pthread_cond_wait)
__strong_alias(__libc_cond_timedwait,pthread_cond_timedwait)
__strong_alias(__libc_cond_clockwait,pthread_cond_clockwait)
__strong_alias(__libc_cond_destroy,pthread_cond_destroy)

/*
 * A dummy waiter that's used to flag that pthread_cond_signal() is in
 * progress and nobody else should try to modify the waiter list until
 * it completes.
 */
#define pthread__cond_dummy_ptr ((struct pthread__waiter *)1)

/*
 * A process-shared condition variable is a second representation inside
 * the same structure, chosen by pthread_cond_init with a process-shared
 * attribute: a 32-bit sequence word (ptc_seq, in the former spare field)
 * and a 32-bit count of waiters (ptc_nwaiters, in the waiter list's
 * field), both in the shared memory, and no pointers.  A waiter reads
 * the sequence and counts itself while holding the mutex, unlocks it and
 * sleeps on the word while it still holds that value; signal and
 * broadcast advance the word and wake one or all.  The flag marking the
 * representation is kept with the clock in ptc_private, as it is in the
 * attribute's ptca_private.
 */
#define	PTC_PSHARED		0x40000000
#define	PTC_DESTROY		0x80000000U	/* in ptc_nwaiters */
#define	PTC_CLOCK(priv)		((clockid_t)((intptr_t)(priv) & ~PTC_PSHARED))
#define	PTC_SHARED(cond)	(((intptr_t)(cond)->ptc_private & PTC_PSHARED) != 0)

static clockid_t
pthread_cond_getclock(const pthread_cond_t *cond)
{

	pthread__error(EINVAL, "Invalid condition variable",
	    cond->ptc_magic == _PT_COND_MAGIC);

	return PTC_CLOCK(cond->ptc_private);
}

int
pthread_cond_init(pthread_cond_t *cond, const pthread_condattr_t *attr)
{
	if (__predict_false(__uselibcstub))
		return __libc_cond_init_stub(cond, attr);

	pthread__error(EINVAL, "Invalid condition variable attribute",
	    (attr == NULL) || (attr->ptca_magic == _PT_CONDATTR_MAGIC));

	cond->ptc_magic = _PT_COND_MAGIC;
	cond->ptc_waiters = NULL;
	cond->ptc_spare = NULL;
	cond->ptc_mutex = NULL;
	if (attr)
		cond->ptc_private = attr->ptca_private;
	else
		cond->ptc_private = (void *)CLOCK_REALTIME;

	return 0;
}


int
pthread_cond_destroy(pthread_cond_t *cond)
{
	/* See below: how long to wait for the next waiter to leave. */
	const struct timespec patience = { .tv_sec = 1, .tv_nsec = 0 };
	unsigned int n;
	int error, serrno;

	if (__predict_false(__uselibcstub))
		return __libc_cond_destroy_stub(cond);

	pthread__error(EINVAL, "Invalid condition variable",
	    cond->ptc_magic == _PT_COND_MAGIC);
	if (PTC_SHARED(cond)) {
		/*
		 * A condition variable may be destroyed as soon as its
		 * waiters are awakened (POSIX), but they still have to
		 * count themselves out: wait until they have.  Waking
		 * them again keeps this from waiting for a sleeper, and
		 * PTC_DESTROY has the last to leave wake this thread.
		 *
		 * A thread whose process died while it waited stays counted
		 * for ever.  So if nobody leaves for a while, give up, and
		 * leave the condition variable as it was: a waiter that is
		 * only stopped may still come back to it.
		 */
		serrno = errno;
		error = 0;
		if (atomic_or_uint_nv(&cond->ptc_nwaiters, PTC_DESTROY) !=
		    PTC_DESTROY) {
			atomic_inc_uint(&cond->ptc_seq);
			(void)__futex((volatile int *)&cond->ptc_seq,
			    FUTEX_WAKE, INT_MAX, NULL, NULL, 0, 0);
			while ((n = atomic_load_relaxed(&cond->ptc_nwaiters))
			    != PTC_DESTROY) {
				if (__futex(
				    (volatile int *)&cond->ptc_nwaiters,
				    FUTEX_WAIT, (int)n, &patience, NULL, 0,
				    0) == -1 && errno == ETIMEDOUT &&
				    atomic_cas_uint(&cond->ptc_nwaiters, n,
				    n & ~PTC_DESTROY) == n) {
					error = EBUSY;
					break;
				}
			}
		}
		errno = serrno;
		if (error != 0)
			return error;
		membar_acquire();
	} else {
		pthread__error(EBUSY, "Destroying condition variable in use",
		    cond->ptc_waiters == NULL);
	}

	cond->ptc_magic = _PT_COND_DEAD;

	return 0;
}

/*
 * The process-shared wait.  POSIX allows spurious wakeups, so one
 * sleep is enough: an interrupted sleep returns 0.  A waiter that leaves
 * by timeout or cancellation after the word moved may have absorbed a
 * signal meant for another, so it passes one wakeup on.
 */
static int
pthread__cond_shared_wait(pthread_cond_t *cond, pthread_mutex_t *mutex,
    clockid_t clkid, const struct timespec *abstime)
{
	volatile unsigned int *seqp = &cond->ptc_seq;
	pthread_t self = pthread__self();
	unsigned int seq;
	int error, lerror, cancel, serrno;

	pthread__error(EPERM, "Mutex not owned in condition wait",
	    pthread_mutex_held_np(mutex));

	if (__predict_false(atomic_load_relaxed(&self->pt_cancel) &
		PT_CANCEL_CANCELLED)) {
		membar_acquire();
		pthread__cancelled();
	}

	serrno = errno;
	seq = atomic_load_relaxed(seqp);
	atomic_inc_uint(&cond->ptc_nwaiters);
	pthread_mutex_unlock(mutex);

	error = 0;
	if (__futex((volatile int *)seqp, FUTEX_WAIT_BITSET |
	    (clkid == CLOCK_REALTIME ? FUTEX_CLOCK_REALTIME : 0),
	    (int)seq, abstime, NULL, 0, FUTEX_BITSET_MATCH_ANY) == -1 &&
	    errno != EAGAIN && errno != EINTR)
		error = errno;

	cancel = atomic_load_relaxed(&self->pt_cancel) & PT_CANCEL_CANCELLED;
	if (__predict_false(cancel | error) &&
	    atomic_load_relaxed(seqp) != seq &&
	    atomic_load_relaxed(&cond->ptc_nwaiters) > 1)
		(void)__futex((volatile int *)seqp, FUTEX_WAKE, 1, NULL, NULL,
		    0, 0);
	/* The last touch: the condition variable may be destroyed now. */
	membar_release();
	if (atomic_dec_uint_nv(&cond->ptc_nwaiters) == PTC_DESTROY)
		(void)__futex((volatile int *)&cond->ptc_nwaiters, FUTEX_WAKE,
		    1, NULL, NULL, 0, 0);

	lerror = pthread_mutex_lock(mutex);
	if (cancel) {
		membar_acquire();
		pthread__cancelled();
	}
	errno = serrno;
	/* EOWNERDEAD or ENOTRECOVERABLE from a robust mutex wins. */
	return lerror != 0 ? lerror : error;
}

int
pthread_cond_timedwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
		       const struct timespec *abstime)
{

	if (__predict_false(__uselibcstub))
		return __libc_cond_timedwait_stub(cond, mutex, abstime);

	return pthread_cond_clockwait(cond, mutex,
	    pthread_cond_getclock(cond), abstime);
}

int
pthread_cond_clockwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
    clockid_t clkid, const struct timespec *abstime)
{
	struct pthread__waiter waiter, *next, *head;
	pthread_t self;
	int error, lerror, cancel;

	if (__predict_false(__uselibcstub))
		return __libc_cond_clockwait_stub(cond, mutex, clkid, abstime);

	pthread__error(EINVAL, "Invalid condition variable",
	    cond->ptc_magic == _PT_COND_MAGIC);
	pthread__error(EINVAL, "Invalid mutex",
	    mutex->ptm_magic == _PT_MUTEX_MAGIC);
	if (clkid != CLOCK_REALTIME && clkid != CLOCK_MONOTONIC)
		return EINVAL;

	if (PTC_SHARED(cond))
		return pthread__cond_shared_wait(cond, mutex, clkid, abstime);

	/* a futex mutex keeps its owner elsewhere: only its bits show */
	pthread__error(EPERM, "Mutex not locked in condition wait",
	    MUTEX_FUTEX(mutex->ptm_owner) ||
	    MUTEX_OWNER(mutex->ptm_owner) != 0);

	self = pthread__self();
	pthread__assert(self->pt_lid != 0);

	if (__predict_false(atomic_load_relaxed(&self->pt_cancel) &
		PT_CANCEL_CANCELLED)) {
		membar_acquire();
		pthread__cancelled();
	}

	/* Note this thread as waiting on the CV. */
	cond->ptc_mutex = mutex;
	for (head = cond->ptc_waiters;; head = next) {
		/* Wait while pthread_cond_signal() in progress. */
		if (__predict_false(head == pthread__cond_dummy_ptr)) {
			sched_yield();
			next = cond->ptc_waiters;
			continue;
		}
		waiter.lid = self->pt_lid;
		waiter.next = head;
#ifndef PTHREAD__ATOMIC_IS_MEMBAR
		membar_producer();
#endif
		next = atomic_cas_ptr(&cond->ptc_waiters, head, &waiter);
		if (__predict_true(next == head)) {
			break;
		}
	}

	/* Drop the interlock and wait. */
	error = 0;
	pthread_mutex_unlock(mutex);
	while (waiter.lid &&
	    !(cancel = atomic_load_relaxed(&self->pt_cancel) &
		PT_CANCEL_CANCELLED)) {
		int rv = _lwp_park(clkid, TIMER_ABSTIME, __UNCONST(abstime),
		    0, NULL, NULL);
		if (rv == 0) {
			continue;
		}
		if (errno != EINTR && errno != EALREADY) {
			error = errno;
			break;
		}
	}
	lerror = pthread_mutex_lock(mutex);

	/*
	 * If this thread absorbed a wakeup from pthread_cond_signal() and
	 * cannot take the wakeup, we should ensure that another thread does.
	 *
	 * And if awoken early, we may still be on the waiter list and must
	 * remove self.
	 */
	if (__predict_false(cancel | error)) {
		pthread_cond_broadcast(cond);

		/*
		 * Might have raced with another thread to do the wakeup.
		 * Wait until released, otherwise "waiter" is still globally
		 * visible.
		 */
		pthread_mutex_unlock(mutex);
		while (__predict_false(waiter.lid)) {
			(void)_lwp_park(CLOCK_MONOTONIC, 0, NULL, 0, NULL,
			    NULL);
		}
		lerror = pthread_mutex_lock(mutex);
	} else {
		pthread__assert(!waiter.lid);
	}

	/*
	 * If cancelled then exit.  POSIX dictates that the mutex must be
	 * held if this happens.
	 */
	if (cancel) {
		membar_acquire();
		pthread__cancelled();
	}

	/* EOWNERDEAD or ENOTRECOVERABLE from a robust mutex wins. */
	return lerror != 0 ? lerror : error;
}

int
pthread_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex)
{
	if (__predict_false(__uselibcstub))
		return __libc_cond_wait_stub(cond, mutex);

	return pthread_cond_timedwait(cond, mutex, NULL);
}

int
pthread_cond_signal(pthread_cond_t *cond)
{
	struct pthread__waiter *head, *next;
	pthread_mutex_t *mutex;
	pthread_t self;

	if (__predict_false(__uselibcstub))
		return __libc_cond_signal_stub(cond);

	pthread__error(EINVAL, "Invalid condition variable",
	    cond->ptc_magic == _PT_COND_MAGIC);

	if (PTC_SHARED(cond)) {
		if (atomic_load_relaxed(&cond->ptc_nwaiters) == 0)
			return 0;
		atomic_inc_uint(&cond->ptc_seq);
		(void)__futex((volatile int *)&cond->ptc_seq, FUTEX_WAKE, 1,
		    NULL, NULL, 0, 0);
		return 0;
	}

	/* Take ownership of one waiter. */
	self = pthread_self();
	mutex = cond->ptc_mutex;
	for (head = cond->ptc_waiters;; head = next) {
		/* Wait while pthread_cond_signal() in progress. */
		if (__predict_false(head == pthread__cond_dummy_ptr)) {
			sched_yield();
			next = cond->ptc_waiters;
			continue;
		}
		if (head == NULL) {
			return 0;
		}
		/* Block concurrent access to the waiter list. */
		next = atomic_cas_ptr(&cond->ptc_waiters, head,
		    pthread__cond_dummy_ptr);
		if (__predict_true(next == head)) {
			break;
		}
	}

	/* Now that list is locked, read pointer to next and then unlock. */
	membar_enter();
	cond->ptc_waiters = head->next;
	membar_producer();
	head->next = NULL;

	/* Now transfer waiter to the mutex. */
	pthread__mutex_deferwake(self, mutex, head);
	return 0;
}

int
pthread_cond_broadcast(pthread_cond_t *cond)
{
	struct pthread__waiter *head, *next;
	pthread_mutex_t *mutex;
	pthread_t self;

	if (__predict_false(__uselibcstub))
		return __libc_cond_broadcast_stub(cond);

	pthread__error(EINVAL, "Invalid condition variable",
	    cond->ptc_magic == _PT_COND_MAGIC);

	if (PTC_SHARED(cond)) {
		if (atomic_load_relaxed(&cond->ptc_nwaiters) == 0)
			return 0;
		atomic_inc_uint(&cond->ptc_seq);
		(void)__futex((volatile int *)&cond->ptc_seq, FUTEX_WAKE,
		    INT_MAX, NULL, NULL, 0, 0);
		return 0;
	}

	if (cond->ptc_waiters == NULL)
		return 0;

	/* Take ownership of current set of waiters. */
	self = pthread_self();
	mutex = cond->ptc_mutex;
	for (head = cond->ptc_waiters;; head = next) {
		/* Wait while pthread_cond_signal() in progress. */
		if (__predict_false(head == pthread__cond_dummy_ptr)) {
			sched_yield();
			next = cond->ptc_waiters;
			continue;
		}
		if (head == NULL) {
			return 0;
		}
		next = atomic_cas_ptr(&cond->ptc_waiters, head, NULL);
		if (__predict_true(next == head)) {
			break;
		}
	}
	membar_enter();

	/* Now transfer waiters to the mutex. */
	pthread__mutex_deferwake(self, mutex, head);
	return 0;
}

int
_pthread_cond_has_waiters_np(pthread_cond_t *cond)
{

	if (PTC_SHARED(cond))
		return atomic_load_relaxed(&cond->ptc_nwaiters) != 0;
	return cond->ptc_waiters != NULL;
}

int
pthread_condattr_init(pthread_condattr_t *attr)
{

	attr->ptca_magic = _PT_CONDATTR_MAGIC;
	attr->ptca_private = (void *)CLOCK_REALTIME;

	return 0;
}

int
pthread_condattr_setclock(pthread_condattr_t *attr, clockid_t clck)
{

	pthread__error(EINVAL, "Invalid condition variable attribute",
	    attr->ptca_magic == _PT_CONDATTR_MAGIC);

	switch (clck) {
	case CLOCK_MONOTONIC:
	case CLOCK_REALTIME:
		attr->ptca_private = (void *)((intptr_t)clck |
		    ((intptr_t)attr->ptca_private & PTC_PSHARED));
		return 0;
	default:
		return EINVAL;
	}
}

int
pthread_condattr_getclock(const pthread_condattr_t *__restrict attr,
    clockid_t *__restrict clock_id)
{

	pthread__error(EINVAL, "Invalid condition variable attribute",
	    attr->ptca_magic == _PT_CONDATTR_MAGIC);

	if (attr == NULL)
		return EINVAL;
	*clock_id = PTC_CLOCK(attr->ptca_private);
	return 0;
}

int
pthread_condattr_destroy(pthread_condattr_t *attr)
{

	pthread__error(EINVAL, "Invalid condition variable attribute",
	    attr->ptca_magic == _PT_CONDATTR_MAGIC);

	attr->ptca_magic = _PT_CONDATTR_DEAD;

	return 0;
}

int
pthread_condattr_getpshared(const pthread_condattr_t * __restrict attr,
    int * __restrict pshared)
{

	pthread__error(EINVAL, "Invalid condition variable attribute",
	    attr->ptca_magic == _PT_CONDATTR_MAGIC);

	*pshared = ((intptr_t)attr->ptca_private & PTC_PSHARED) ?
	    PTHREAD_PROCESS_SHARED : PTHREAD_PROCESS_PRIVATE;
	return 0;
}

int
pthread_condattr_setpshared(pthread_condattr_t *attr, int pshared)
{

	pthread__error(EINVAL, "Invalid condition variable attribute",
	    attr->ptca_magic == _PT_CONDATTR_MAGIC);

	switch (pshared) {
	case PTHREAD_PROCESS_PRIVATE:
		attr->ptca_private = (void *)((intptr_t)attr->ptca_private &
		    ~PTC_PSHARED);
		return 0;
	case PTHREAD_PROCESS_SHARED:
		attr->ptca_private = (void *)((intptr_t)attr->ptca_private |
		    PTC_PSHARED);
		return 0;
	}
	return EINVAL;
}
