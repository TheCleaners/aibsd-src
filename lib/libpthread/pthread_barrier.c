/*	$NetBSD: pthread_barrier.c,v 1.23 2022/02/12 14:59:32 riastradh Exp $	*/

/*-
 * Copyright (c) 2001, 2003, 2006, 2007, 2009, 2020 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Nathan J. Williams, by Jason R. Thorpe, and by Andrew Doran.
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
__RCSID("$NetBSD: pthread_barrier.c,v 1.23 2022/02/12 14:59:32 riastradh Exp $");

/* Need to use libc-private names for atomic operations. */
#include "../../common/lib/libc/atomic/atomic_op_namespace.h"

#include <sys/param.h>

#include <errno.h>
#include <limits.h>
#include <stdbool.h>

#include "pthread.h"
#include "pthread_int.h"
#include "futex_private.h"

/*
 * A process-shared barrier, marked by PTB_PSHARED in ptb_private, hands
 * out its arrivals' numbers from ptb_curcount.  The number alone says
 * which round a thread belongs to and whether it is that round's last,
 * so more threads than ptb_initcount may arrive at once.  The last of a
 * round advances ptb_generation, the number of rounds completed, on
 * which the others sleep.  Both start again from 0 after PTB_ROUNDS
 * rounds, so that the numbers divide evenly into rounds.
 *
 * The first word of the (then unused) sleep queue counts the threads
 * inside pthread_barrier_wait, so that pthread_barrier_destroy waits
 * until every waiter has stopped touching the barrier: the memory may
 * be unmapped right after.  It sets PTB_DESTROY there to be woken by
 * the last to leave.
 */
#define	PTB_PSHARED		((void *)(uintptr_t)0x1)
#define	PTB_SHARED(b)		((b)->ptb_private == PTB_PSHARED)
#define	PTB_ROUNDS(b)		(UINT_MAX / (b)->ptb_initcount)
#define	PTB_INSIDE(b)		((volatile pthread__word_t *)(void *)&(b)->ptb_waiters)
#define	PTB_DESTROY		0x80000000U
#define	PTB_UNDERWAY		0xfffffU	/* more than can be */

__CTASSERT(sizeof(pthread_queue_t) >= sizeof(unsigned int));

/* Stop touching the barrier: only its address is used from here on. */
static void
pthread__barrier_leave(pthread_barrier_t *barrier)
{

	membar_release();
	if (atomic_dec_uint_nv(PTB_INSIDE(barrier)) == PTB_DESTROY)
		(void)__futex((volatile int *)PTB_INSIDE(barrier), FUTEX_WAKE,
		    1, NULL, NULL, 0, 0);
}

/*
 * Has the round completed, with gen rounds completed so far?  A round
 * that has not is at most as far off as there are rounds under way, each
 * with its threads; the count may be far ahead of a thread that was
 * slow to look.
 */
static bool
pthread__barrier_passed(unsigned int gen, unsigned int round,
    unsigned int rounds)
{
	unsigned int left;

	left = round >= gen ? round - gen : round + (rounds - gen);
	return left > MIN(rounds / 2, PTB_UNDERWAY);
}

static int
pthread__barrier_shared_wait(pthread_barrier_t *barrier)
{
	volatile unsigned int *arrp = &barrier->ptb_curcount;
	volatile unsigned int *genp = &barrier->ptb_generation;
	const unsigned int count = barrier->ptb_initcount;
	const unsigned int rounds = PTB_ROUNDS(barrier);
	unsigned int gen, n, round;
	int serrno;

	atomic_inc_uint(PTB_INSIDE(barrier));
	membar_sync();
	do {
		n = *arrp;
	} while (atomic_cas_uint(arrp, n,
	    n + 1 == rounds * count ? 0 : n + 1) != n);
	membar_sync();
	round = n / count;
	if (n % count == count - 1) {
		/*
		 * The last of an earlier round may not have got here yet:
		 * then this counts for its round, and it for this one.
		 */
		do {
			gen = *genp;
		} while (atomic_cas_uint(genp, gen,
		    gen + 1 == rounds ? 0 : gen + 1) != gen);
		(void)__futex((volatile int *)genp, FUTEX_WAKE, INT_MAX,
		    NULL, NULL, 0, 0);
		pthread__barrier_leave(barrier);
		return PTHREAD_BARRIER_SERIAL_THREAD;
	}
	serrno = errno;
	while (!pthread__barrier_passed(gen = *genp, round, rounds)) {
		(void)__futex((volatile int *)genp, FUTEX_WAIT, (int)gen,
		    NULL, NULL, 0, 0);
	}
	errno = serrno;
	membar_acquire();
	pthread__barrier_leave(barrier);
	return 0;
}

int
pthread_barrier_init(pthread_barrier_t *barrier,
		     const pthread_barrierattr_t *attr, unsigned int count)
{

	pthread__error(EINVAL, "Invalid barrier attribute",
	    attr == NULL || attr->ptba_magic == _PT_BARRIERATTR_MAGIC);
	if (count == 0)
		return EINVAL;

	barrier->ptb_magic = _PT_BARRIER_MAGIC;
	PTQ_INIT(&barrier->ptb_waiters);
	barrier->ptb_initcount = count;
	barrier->ptb_curcount = 0;
	barrier->ptb_generation = 0;
	barrier->ptb_private = NULL;
	if (attr != NULL && attr->ptba_private == PTB_PSHARED) {
		*PTB_INSIDE(barrier) = 0;
		barrier->ptb_private = PTB_PSHARED;
	}
	return 0;
}

int
pthread_barrier_destroy(pthread_barrier_t *barrier)
{
	const struct timespec patience = { .tv_sec = 1, .tv_nsec = 0 };
	unsigned int n;
	int error, serrno;

	pthread__error(EINVAL, "Invalid barrier",
	    barrier->ptb_magic == _PT_BARRIER_MAGIC);
	if (PTB_SHARED(barrier)) {
		if (barrier->ptb_curcount % barrier->ptb_initcount != 0)
			return EBUSY;
		/*
		 * Woken waiters may still be on their way out.  One whose
		 * process died there never gets out: give up if nobody
		 * leaves for a while, as pthread_cond_destroy() does.
		 */
		serrno = errno;
		error = 0;
		atomic_or_uint(PTB_INSIDE(barrier), PTB_DESTROY);
		while ((n = *PTB_INSIDE(barrier)) != PTB_DESTROY)
			if (__futex((volatile int *)PTB_INSIDE(barrier),
			    FUTEX_WAIT, (int)n, &patience, NULL, 0, 0) == -1 &&
			    errno == ETIMEDOUT &&
			    atomic_cas_uint(PTB_INSIDE(barrier), n,
			    n & ~PTB_DESTROY) == n) {
				error = EBUSY;
				break;
			}
		errno = serrno;
		if (error != 0)
			return error;
		membar_acquire();
	} else if (barrier->ptb_curcount != 0)
		return EBUSY;

	barrier->ptb_magic = _PT_BARRIER_DEAD;

	return 0;
}

int
pthread_barrier_wait(pthread_barrier_t *barrier)
{
	pthread_mutex_t *interlock;
	pthread_t self;
	unsigned int gen;

	pthread__error(EINVAL, "Invalid barrier",
	    barrier->ptb_magic == _PT_BARRIER_MAGIC);

	if (PTB_SHARED(barrier))
		return pthread__barrier_shared_wait(barrier);

	/*
	 * A single arbitrary thread is supposed to return
	 * PTHREAD_BARRIER_SERIAL_THREAD, and everone else
	 * is supposed to return 0.  Since pthread_barrier_wait()
	 * is not a cancellation point, this is trivial; we
	 * simply elect that the thread that causes the barrier
	 * to be satisfied gets the special return value.  Note
	 * that this final thread does not actually need to block,
	 * but instead is responsible for waking everyone else up.
	 */
	self = pthread__self();
	interlock = pthread__hashlock(barrier);
	pthread_mutex_lock(interlock);
	if (barrier->ptb_curcount + 1 == barrier->ptb_initcount) {
		barrier->ptb_generation++;
		barrier->ptb_curcount = 0;
		pthread__unpark_all(&barrier->ptb_waiters, self,
		    interlock);
		pthread_mutex_unlock(interlock);
		return PTHREAD_BARRIER_SERIAL_THREAD;
	}
	barrier->ptb_curcount++;
	gen = barrier->ptb_generation;
	for (;;) {
		PTQ_INSERT_TAIL(&barrier->ptb_waiters, self, pt_sleep);
		self->pt_sleepobj = &barrier->ptb_waiters;
		(void)pthread__park(self, interlock, &barrier->ptb_waiters,
		    CLOCK_REALTIME, NULL, 0);
		if (__predict_true(gen != barrier->ptb_generation)) {
			break;
		}
		pthread_mutex_lock(interlock);
		if (gen != barrier->ptb_generation) {
			pthread_mutex_unlock(interlock);
			break;
		}
	}

	return 0;
}

int
pthread_barrierattr_getpshared(const pthread_barrierattr_t * __restrict attr,
    int * __restrict pshared)
{

	pthread__error(EINVAL, "Invalid barrier attribute",
	    attr->ptba_magic == _PT_BARRIERATTR_MAGIC);

	*pshared = attr->ptba_private == PTB_PSHARED ?
	    PTHREAD_PROCESS_SHARED : PTHREAD_PROCESS_PRIVATE;
	return 0;
}

int
pthread_barrierattr_setpshared(pthread_barrierattr_t *attr, int pshared)
{

	pthread__error(EINVAL, "Invalid barrier attribute",
	    attr->ptba_magic == _PT_BARRIERATTR_MAGIC);

	switch(pshared) {
	case PTHREAD_PROCESS_PRIVATE:
		attr->ptba_private = NULL;
		return 0;
	case PTHREAD_PROCESS_SHARED:
		attr->ptba_private = PTB_PSHARED;
		return 0;
	}
	return EINVAL;
}

int
pthread_barrierattr_init(pthread_barrierattr_t *attr)
{

	attr->ptba_magic = _PT_BARRIERATTR_MAGIC;
	attr->ptba_private = NULL;
	return 0;
}

int
pthread_barrierattr_destroy(pthread_barrierattr_t *attr)
{

	pthread__error(EINVAL, "Invalid barrier attribute",
	    attr->ptba_magic == _PT_BARRIERATTR_MAGIC);
	attr->ptba_magic = _PT_BARRIERATTR_DEAD;
	return 0;
}
