/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * SchedKick.genmc.c: no thread waits for a CPU while another CPU sleeps
 * and has not been told, under weak memory, for GenMC (run-models).
 *
 * Mirrors sys/kern/kern_runq.c with kern.sched.kick_idle set:
 * sched_enqueue() and sched_resched_woken(), which queue an LWP on a busy
 * CPU and then look for an idle one in llc_idle; sched_kick() and
 * sched_resched_cpu(); sched_setidle(); sched_idle(); and nextlwp() of
 * kern_synch.c and idle_loop() of kern_idle.c.  The atomic_*(3) functions
 * imply no ordering, so they are relaxed read-modify-writes here;
 * membar_sync is a seq_cst fence, and spc_mutex a mutex.
 *
 * One CPU, B, is busy: two wakers queue an LWP each there.  Another, I, runs
 * out of work.  It looks at B's queue each time it goes round its idle loop
 * if B is in its cache group ("near").  If B is not it does so only when
 * it has been kicked, as if the rate limit always held.  I sleeps if it
 * finds ci_want_resched clear, and a later store there wakes it, by an
 * interrupt or as a monitored write; so it sleeps for good if the flag is
 * clear in the end.
 *
 * Properties:
 *  P1 (near): if an LWP still waits in the end, I does not sleep.
 *  P2 (far): the same if a waker found I idle.  If none did, the
 *     clock tick of B looks again, which is not modelled.
 *  P3: no LWP is taken twice.
 *
 * Variants: NO_WAKE_SYNC drops membar_sync between the queue and the map,
 * NO_IDLE_SYNC that between the map (and SPCF_KICKED) and the queues,
 * NO_KICK_FIRST sets SPCF_KICKED after ci_want_resched, NO_KICK_FLAG does
 * not set it, and NO_LOCKED_CLEAR clears ci_want_resched after spc_mutex
 * has been released.  Each fails under some model.
 */
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>

#define	WAKERS	2
#define	ROUNDS	4		/* of the idle loop */

#define	SPCF_IDLE	1
#define	SPCF_KICKED	2

#define	LOAD(p)		atomic_load_explicit((p), memory_order_relaxed)
#define	STORE(p, v)	atomic_store_explicit((p), (v), memory_order_relaxed)
#define	OR(p, v)	atomic_fetch_or_explicit((p), (v), memory_order_relaxed)
#define	AND(p, v)	atomic_fetch_and_explicit((p), (v), memory_order_relaxed)
#define	membar_sync()	atomic_thread_fence(memory_order_seq_cst)

static pthread_mutex_t mutex_b, mutex_i;	/* spc_mutex */
static atomic_int mcount_b;			/* spc_mcount */
static atomic_int flags_i;			/* spc_flags */
static atomic_int idle_i;			/* the bit in llc_idle */
static atomic_int want_i;			/* ci_want_resched */

static atomic_int is_near;	/* read once by I: both ways are tried */
static int near, asleep, taken;
static int kicked[WAKERS];

/* sched_kick(), sched_resched_cpu() */
static void
kick(int n)
{

	pthread_mutex_lock(&mutex_i);
	if ((LOAD(&flags_i) & SPCF_IDLE) == 0) {
		pthread_mutex_unlock(&mutex_i);
		return;
	}
#ifndef NO_KICK_FIRST
#ifndef NO_KICK_FLAG
	OR(&flags_i, SPCF_KICKED);
#endif
#endif
	pthread_mutex_unlock(&mutex_i);
	OR(&want_i, 1);
#ifdef NO_KICK_FIRST
	OR(&flags_i, SPCF_KICKED);
#endif
	kicked[n] = 1;
}

/* sched_enqueue() for B, sched_resched_woken() */
static void *
waker(void *arg)
{
	int idle, n = (int)(size_t)arg;

	pthread_mutex_lock(&mutex_b);
	STORE(&mcount_b, LOAD(&mcount_b) + 1);
#ifndef NO_WAKE_SYNC
	membar_sync();
#endif
	idle = LOAD(&idle_i);
	pthread_mutex_unlock(&mutex_b);
	if (idle)
		kick(n);
	return arg;
}

/* I: nextlwp() found nothing to run; idle_loop() */
static void *
idler(void *arg)
{
	int forced, r;

	near = LOAD(&is_near);
	for (r = 0; r < ROUNDS; r++) {
		/* nextlwp(), sched_setidle() */
		pthread_mutex_lock(&mutex_i);
		if ((LOAD(&flags_i) & SPCF_IDLE) == 0) {
			OR(&flags_i, SPCF_IDLE);
			OR(&idle_i, 1);
		}
#ifndef NO_LOCKED_CLEAR
		STORE(&want_i, 0);
#endif
		pthread_mutex_unlock(&mutex_i);
#ifdef NO_LOCKED_CLEAR
		STORE(&want_i, 0);
#endif

		/* sched_idle() */
		forced = 0;
		if (LOAD(&flags_i) & SPCF_KICKED) {
			AND(&flags_i, ~SPCF_KICKED);
			forced = 1;
		}
#ifndef NO_IDLE_SYNC
		membar_sync();
#endif
		if ((near || forced) && LOAD(&mcount_b) != 0) {
			/* sched_steal(), sched_catchlwp() */
			pthread_mutex_lock(&mutex_i);
			pthread_mutex_lock(&mutex_b);
			if (LOAD(&mcount_b) != 0) {
				STORE(&mcount_b, LOAD(&mcount_b) - 1);
				taken++;
				AND(&flags_i, ~SPCF_IDLE);
				AND(&idle_i, ~1);
			}
			pthread_mutex_unlock(&mutex_b);
			pthread_mutex_unlock(&mutex_i);
			if (taken)
				return arg;
		}

		/* cpu_idle() */
		if (LOAD(&want_i) == 0) {
			asleep = 1;
			return arg;
		}
	}
	return arg;
}

static void *
choose(void *arg)
{

	STORE(&is_near, 1);
	return arg;
}

int
main(void)
{
	pthread_t c, i, w[WAKERS];
	int n, any = 0;

	pthread_mutex_init(&mutex_b, NULL);
	pthread_mutex_init(&mutex_i, NULL);
	pthread_create(&c, NULL, choose, NULL);
	for (n = 0; n < WAKERS; n++)
		pthread_create(&w[n], NULL, waker, (void *)(size_t)n);
	pthread_create(&i, NULL, idler, NULL);
	pthread_join(c, NULL);
	for (n = 0; n < WAKERS; n++) {
		pthread_join(w[n], NULL);
		any |= kicked[n];
	}
	pthread_join(i, NULL);

	assert(taken + LOAD(&mcount_b) == WAKERS);		/* P3 */
	if (LOAD(&mcount_b) != 0 && asleep && LOAD(&want_i) == 0)
		assert(!near && !any);				/* P1, P2 */
	return 0;
}
