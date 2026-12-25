/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * SharedRwlock.genmc.c: the process-shared rwlock under weak memory,
 * for GenMC (run-models).  SharedRwlock.tla has the protocol, with
 * timeouts and more threads.
 *
 * Mirrors pthread__rws_rdlock(), pthread__rws_wrlock() and
 * pthread__rws_unlock() in lib/libpthread/pthread_rwlock.c.  NetBSD's
 * atomic operations imply no ordering, so they are relaxed here;
 * membar_release and membar_acquire are release and acquire fences.
 * The futex is a queue under a lock, as in the kernel: a wait compares
 * the word and queues itself with the lock held.  A reader that slept
 * is not followed further; a writer's wait times out at once, and it
 * gives up.
 *
 * Properties:
 *  P1 (exclusion and publication): a holder sees both halves of what
 *     the last writer stored.
 *  P2 (no lost wakeup): when all is quiet, no reader sleeps.
 *
 * Variants: NO_RELEASE drops the fence in unlock, NO_ACQUIRE the one
 * after the lock is taken (both P1), NO_WAITERS sleeps without setting
 * RWS_WAITERS, NO_GIVEUP_WAKE leaves out the wakeup of a writer that
 * gives up (both P2).
 */
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

#define	RWS_WRLOCKED	0x80000000U
#define	RWS_WAITERS	0x40000000U
#define	RWS_WWAIT	0x3ff00000U
#define	RWS_WWAIT1	0x00100000U
#define	RWS_READERS	0x000fffffU

#define	NTHREADS	3

static atomic_uint state;
static atomic_int half[2];

static pthread_mutex_t q = PTHREAD_MUTEX_INITIALIZER;
static bool asleep[NTHREADS];		/* q */

#define	LOAD(p)		atomic_load_explicit((p), memory_order_relaxed)
#define	STORE(p, v)	atomic_store_explicit((p), (v), memory_order_relaxed)

static bool
cas(atomic_uint *p, unsigned int o, unsigned int n)
{
	return atomic_compare_exchange_strong_explicit(p, &o, n,
	    memory_order_relaxed, memory_order_relaxed);
}

/* true if the thread slept */
static bool
futex_wait(int me, unsigned int v)
{
	bool slept = false;

	pthread_mutex_lock(&q);
	if (LOAD(&state) == v)
		slept = asleep[me] = true;
	pthread_mutex_unlock(&q);
	return slept;
}

static void
futex_wake(void)
{
	int i;

	pthread_mutex_lock(&q);
	for (i = 0; i < NTHREADS; i++)
		asleep[i] = false;
	pthread_mutex_unlock(&q);
}

static bool
rdlock(int me)
{
	unsigned int v;

	for (;;) {
		v = LOAD(&state);
		if ((v & (RWS_WRLOCKED | RWS_WWAIT)) == 0) {
			if (cas(&state, v, v + 1))
				break;
			continue;
		}
#ifndef NO_WAITERS
		if ((v & RWS_WAITERS) == 0) {
			if (!cas(&state, v, v | RWS_WAITERS))
				continue;
			v |= RWS_WAITERS;
		}
#endif
		if (futex_wait(me, v))
			return false;
	}
#ifndef NO_ACQUIRE
	atomic_thread_fence(memory_order_acquire);
#endif
	return true;
}

static bool
wrlock(int me)
{
	unsigned int counted = 0, v, nv;

	for (;;) {
		v = LOAD(&state);
		if ((v & (RWS_WRLOCKED | RWS_READERS)) == 0) {
			if (cas(&state, v, (v - counted) | RWS_WRLOCKED))
				break;
			continue;
		}
		nv = v | RWS_WAITERS;
		if (counted == 0 && (v & RWS_WWAIT) != RWS_WWAIT)
			nv += RWS_WWAIT1;
		if (nv != v) {
			if (!cas(&state, v, nv))
				continue;
			if ((nv ^ v) & RWS_WWAIT)
				counted = RWS_WWAIT1;
		}
		if (futex_wait(me, nv))
			goto giveup;
	}
#ifndef NO_ACQUIRE
	atomic_thread_fence(memory_order_acquire);
#endif
	return true;

 giveup:
	pthread_mutex_lock(&q);
	asleep[me] = false;
	pthread_mutex_unlock(&q);
	while (counted != 0) {
		v = LOAD(&state);
		nv = v - counted;
		if ((nv & RWS_WWAIT) == 0)
			nv &= ~RWS_WAITERS;
		if (cas(&state, v, nv)) {
#ifndef NO_GIVEUP_WAKE
			if ((v & ~nv) & RWS_WAITERS)
				futex_wake();
#endif
			break;
		}
	}
	return false;
}

static void
unlock(void)
{
	unsigned int v, nv;

#ifndef NO_RELEASE
	atomic_thread_fence(memory_order_release);
#endif
	do {
		v = LOAD(&state);
		nv = (v & RWS_WRLOCKED) ? v & ~RWS_WRLOCKED : v - 1;
		if ((nv & RWS_READERS) == 0)
			nv &= ~RWS_WAITERS;
	} while (!cas(&state, v, nv));
	if ((v & ~nv) & RWS_WAITERS)
		futex_wake();
}

static void *
writer(void *arg)
{
	int me = (int)(size_t)arg, a;

	if (wrlock(me)) {
		a = LOAD(&half[0]);
		assert(LOAD(&half[1]) == a);		/* P1 */
		STORE(&half[0], a + 1);
		STORE(&half[1], a + 1);
		unlock();
	}
	return NULL;
}

static void *
reader(void *arg)
{
	int me = (int)(size_t)arg, a;

	if (rdlock(me)) {
		a = LOAD(&half[0]);
		assert(LOAD(&half[1]) == a);		/* P1 */
		unlock();
	}
	return NULL;
}

int
main(void)
{
	pthread_t t[NTHREADS];
	int i;

	pthread_create(&t[0], NULL, writer, (void *)0);
	pthread_create(&t[1], NULL, reader, (void *)1);
	pthread_create(&t[2], NULL, writer, (void *)2);
	for (i = 0; i < NTHREADS; i++)
		pthread_join(t[i], NULL);
	for (i = 0; i < NTHREADS; i++)
		assert(!asleep[i]);			/* P2 */
	return 0;
}
