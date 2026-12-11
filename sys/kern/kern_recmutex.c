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
 * Recursive mutexes: a mutex its holder may enter again.
 *
 * They exist for imported code that was written for locks of this
 * kind (FreeBSD's MTX_RECURSE) and takes a lock in a function called
 * with the lock held.  New code does not need them: it knows which of
 * its functions run with the lock held.
 *
 * A recursive mutex is an adaptive mutex(9), the LWP that holds it and
 * the number of times that LWP entered.  Who holds the mutex is the
 * only one to write the owner, and sets it to itself or to nobody, so
 * any LWP may compare the owner with itself without the mutex.
 *
 * The holder is known by curlwp.  A hardware interrupt handler has
 * the curlwp of whatever it interrupted and would take that one's
 * recursive mutex for its own, so these mutexes are for threads and
 * soft interrupts: IPL_NONE and the IPL_SOFT* levels, where a mutex(9)
 * is adaptive.
 *
 * LOCKDEBUG sees the mutex inside: entered and left by the right LWP,
 * not held across a return to user space or by an LWP that exits, not
 * freed while held, initialised from where recmutex_init() was called.
 * The depth is checked here.
 *
 * Waiting on a condition variable gives the mutex up, which the outer
 * holders in the call chain do not expect, so it is allowed only when
 * the mutex was entered once, as FreeBSD's msleep() and cv_wait() have
 * it for a mutex that is recursed.  Imported code that sleeps on an
 * address with the mutex as interlock gets recmutex_sleep(), which is
 * mtsleep(9) on the mutex inside; wakeup(9) ends it.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/cpu.h>
#include <sys/intr.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/recmutex.h>

void
recmutex_init(recmutex_t *rm, int ipl)
{

	KASSERTMSG(ipl == IPL_NONE || ipl == IPL_SOFTCLOCK ||
	    ipl == IPL_SOFTBIO || ipl == IPL_SOFTNET || ipl == IPL_SOFTSERIAL,
	    "recursive mutex %p at ipl %d", rm, ipl);

	_mutex_init(&rm->rm_mutex, MUTEX_DEFAULT, ipl,
	    (uintptr_t)__builtin_return_address(0));
	rm->rm_owner = NULL;
	rm->rm_depth = 0;
}

void
recmutex_destroy(recmutex_t *rm)
{

	KASSERTMSG(rm->rm_owner == NULL && rm->rm_depth == 0,
	    "recursive mutex %p destroyed while held by %p, depth %u",
	    rm, rm->rm_owner, rm->rm_depth);
	mutex_destroy(&rm->rm_mutex);
}

/*
 * The mutex was just taken: note who has it.
 */
static inline void
recmutex_acquired(recmutex_t *rm, struct lwp *l)
{

	KASSERT(rm->rm_owner == NULL);
	KASSERT(rm->rm_depth == 0);
	atomic_store_relaxed(&rm->rm_owner, l);
	rm->rm_depth = 1;
}

/*
 * The mutex is about to be given up.
 */
static inline void
recmutex_release(recmutex_t *rm)
{

	rm->rm_depth = 0;
	atomic_store_relaxed(&rm->rm_owner, NULL);
}

void
recmutex_enter(recmutex_t *rm)
{
	struct lwp *l = curlwp;

	KASSERT(!cpu_intr_p());

	if (atomic_load_relaxed(&rm->rm_owner) == l) {
		KASSERT(mutex_owned(&rm->rm_mutex));
		KASSERT(rm->rm_depth >= 1);
		rm->rm_depth++;
		KASSERTMSG(rm->rm_depth != 0, "recursive mutex %p: depth", rm);
		return;
	}
	mutex_enter(&rm->rm_mutex);
	recmutex_acquired(rm, l);
}

bool
recmutex_tryenter(recmutex_t *rm)
{
	struct lwp *l = curlwp;

	KASSERT(!cpu_intr_p());

	if (atomic_load_relaxed(&rm->rm_owner) == l) {
		KASSERT(mutex_owned(&rm->rm_mutex));
		KASSERT(rm->rm_depth >= 1);
		rm->rm_depth++;
		KASSERTMSG(rm->rm_depth != 0, "recursive mutex %p: depth", rm);
		return true;
	}
	if (!mutex_tryenter(&rm->rm_mutex))
		return false;
	recmutex_acquired(rm, l);
	return true;
}

void
recmutex_exit(recmutex_t *rm)
{

	KASSERTMSG(rm->rm_owner == curlwp,
	    "recursive mutex %p left by %p, held by %p",
	    rm, curlwp, rm->rm_owner);
	KASSERT(mutex_owned(&rm->rm_mutex));
	KASSERT(rm->rm_depth >= 1);

	if (--rm->rm_depth != 0)
		return;
	atomic_store_relaxed(&rm->rm_owner, NULL);
	mutex_exit(&rm->rm_mutex);
}

/*
 * recmutex_owned:
 *
 *	True if the caller holds the mutex.
 */
bool
recmutex_owned(recmutex_t *rm)
{

	return atomic_load_relaxed(&rm->rm_owner) == curlwp;
}

/*
 * recmutex_recursed:
 *
 *	True if the caller, who holds the mutex, entered it more than
 *	once.
 */
bool
recmutex_recursed(recmutex_t *rm)
{

	KASSERT(recmutex_owned(rm));
	return rm->rm_depth > 1;
}

/*
 * Waits.  The mutex must have been entered once.
 */
#define	RECMUTEX_WAIT_ASSERT(rm)					      \
	KASSERTMSG((rm)->rm_owner == curlwp && (rm)->rm_depth == 1,	      \
	    "wait with recursive mutex %p held by %p, depth %u",	      \
	    (rm), (rm)->rm_owner, (rm)->rm_depth)

void
recmutex_cv_wait(kcondvar_t *cv, recmutex_t *rm)
{
	struct lwp *l = curlwp;

	RECMUTEX_WAIT_ASSERT(rm);
	recmutex_release(rm);
	cv_wait(cv, &rm->rm_mutex);
	recmutex_acquired(rm, l);
}

int
recmutex_cv_wait_sig(kcondvar_t *cv, recmutex_t *rm)
{
	struct lwp *l = curlwp;
	int error;

	RECMUTEX_WAIT_ASSERT(rm);
	recmutex_release(rm);
	error = cv_wait_sig(cv, &rm->rm_mutex);
	recmutex_acquired(rm, l);
	return error;
}

int
recmutex_cv_timedwait(kcondvar_t *cv, recmutex_t *rm, int timo)
{
	struct lwp *l = curlwp;
	int error;

	RECMUTEX_WAIT_ASSERT(rm);
	recmutex_release(rm);
	error = cv_timedwait(cv, &rm->rm_mutex, timo);
	recmutex_acquired(rm, l);
	return error;
}

int
recmutex_cv_timedwait_sig(kcondvar_t *cv, recmutex_t *rm, int timo)
{
	struct lwp *l = curlwp;
	int error;

	RECMUTEX_WAIT_ASSERT(rm);
	recmutex_release(rm);
	error = cv_timedwait_sig(cv, &rm->rm_mutex, timo);
	recmutex_acquired(rm, l);
	return error;
}

/*
 * recmutex_sleep:
 *
 *	Sleep on an address, as FreeBSD's msleep(ident, mtx, ...) does
 *	with a recursive mutex, until wakeup(ident), a signal if catch_p
 *	is set, or the timeout in ticks (0 for none).  The caller is on
 *	the sleep queue before the mutex is given up, so a wakeup by
 *	someone who holds the mutex is not lost; one by someone who
 *	does not may come before the sleep, as in FreeBSD.
 */
int
recmutex_sleep(recmutex_t *rm, wchan_t ident, bool catch_p, const char *wmesg,
    int timo)
{
	struct lwp *l = curlwp;
	int error;

	RECMUTEX_WAIT_ASSERT(rm);
	recmutex_release(rm);
	error = mtsleep(ident, catch_p ? PCATCH : 0, wmesg, timo,
	    &rm->rm_mutex);
	recmutex_acquired(rm, l);
	return error;
}
