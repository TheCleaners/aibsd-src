/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * PszDeferKick.genmc.c: pserialize_defer's push, kick and take under
 * weak memory, for GenMC (run-models).
 *
 * Mirrors sys/kern/subr_pserialize.c: pserialize_defer() (push),
 * psz_defer_kick(), and the reclaimer's clear-then-take in
 * psz_defer_thread().  NetBSD's atomic_cas_ptr and atomic_swap_* imply
 * no ordering (atomic_ops(3)), so they are relaxed RMWs here;
 * membar_sync, membar_release and membar_acquire are seq_cst, release
 * and acquire fences.  The grace period and the wakeup are not
 * modelled (PszDefer.tla and PszDeferKick.tla cover them under a
 * global order).
 *
 * Properties:
 *  P1 (no lost kick): after everyone is done, a queue that still holds a
 *     callback has the kick flag set, so the reclaimer will run again.
 *  P2 (publication): a callback the reclaimer takes has its fields as
 *     the pusher wrote them.
 *
 * Variants: NO_PUSH_SYNC drops membar_sync in the kick, NO_TAKE_SYNC
 * drops it in the reclaimer, NO_RELEASE drops the release fence in the
 * push, NO_ACQUIRE drops the acquire fence after the take.  Each fails
 * under some model.  NO_ACQUIRE holds on ARMv8 alone: the reclaimer
 * reads each callback through the pointer it took, an address
 * dependency ARMv8 keeps and IMM and C11 do not.
 */
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>

#define	NCPU	2	/* one queue per pushing CPU */
#define	ROUNDS	2	/* reclaimer passes */

struct cb {
	struct cb	*next;
	/*
	 * psc_fn, a plain field in the kernel.  A relaxed atomic here: the
	 * hardware models (IMM, ARMv8) check ordering only between atomic
	 * accesses, and a plain store compiles to the same instruction.
	 */
	atomic_int	 fn;
#define	FN_SET(cb, v)	atomic_store_explicit(&(cb)->fn, (v), memory_order_relaxed)
#define	FN_GET(cb)	atomic_load_explicit(&(cb)->fn, memory_order_relaxed)
};

static struct cb cbs[NCPU];
static _Atomic(struct cb *) head[NCPU];
static atomic_uint kicked;
static int ran[NCPU];		/* reclaimer-private */

static void
fence_sync(void)
{
	atomic_thread_fence(memory_order_seq_cst);
}

/* psz_defer_kick() */
static void
kick(void)
{
#ifndef NO_PUSH_SYNC
	fence_sync();
#endif
	(void)atomic_exchange_explicit(&kicked, 1, memory_order_relaxed);
	/* old == 0: softint_schedule(); the wakeup itself is not modelled */
}

/* pserialize_defer() on CPU c */
static void *
pusher(void *arg)
{
	int c = (int)(size_t)arg;
	struct cb *cb = &cbs[c], *h;

	FN_SET(cb, 42);
	h = atomic_load_explicit(&head[c], memory_order_relaxed);
	do {
		cb->next = h;
#ifndef NO_RELEASE
		atomic_thread_fence(memory_order_release);
#endif
	} while (!atomic_compare_exchange_strong_explicit(&head[c], &h, cb,
	    memory_order_relaxed, memory_order_relaxed));
	if (h == NULL)
		kick();
	return NULL;
}

/* psz_defer_thread(): clear the kick, then take every queue */
static void *
reclaimer(void *arg)
{
	struct cb *cb;
	int r, c;

	for (r = 0; r < ROUNDS; r++) {
		atomic_store_explicit(&kicked, 0, memory_order_relaxed);
#ifndef NO_TAKE_SYNC
		fence_sync();
#endif
		struct cb *taken[NCPU];
		for (c = 0; c < NCPU; c++)
			taken[c] = atomic_exchange_explicit(&head[c], NULL,
			    memory_order_relaxed);
#ifndef NO_ACQUIRE
		atomic_thread_fence(memory_order_acquire);
#endif
		/* (grace period here) then run the callbacks */
		for (c = 0; c < NCPU; c++)
			for (cb = taken[c]; cb != NULL; cb = cb->next) {
				assert(FN_GET(cb) == 42);	/* P2 */
				ran[cb - cbs]++;
			}
	}
	return NULL;
}

int
main(void)
{
	pthread_t p[NCPU], r;
	int c;

	pthread_create(&r, NULL, reclaimer, NULL);
	for (c = 0; c < NCPU; c++)
		pthread_create(&p[c], NULL, pusher, (void *)(size_t)c);
	for (c = 0; c < NCPU; c++)
		pthread_join(p[c], NULL);
	pthread_join(r, NULL);

	for (c = 0; c < NCPU; c++) {
		assert(ran[c] <= 1);
		/* P1: still queued => a kick is pending */
		if (atomic_load_explicit(&head[c], memory_order_relaxed) != NULL)
			assert(atomic_load_explicit(&kicked,
			    memory_order_relaxed) == 1);
	}
	return 0;
}
