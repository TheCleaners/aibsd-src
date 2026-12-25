/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * SharedBarrier.genmc.c: the process-shared barrier under weak memory,
 * for GenMC (run-models).  SharedBarrier.tla has the protocol, with
 * more threads than the barrier waits for.
 *
 * Mirrors pthread__barrier_shared_wait(), pthread__barrier_leave() and
 * pthread_barrier_destroy() in lib/libpthread/pthread_barrier.c.
 * NetBSD's atomic operations imply no ordering, so they are relaxed
 * here; membar_sync, membar_release and membar_acquire are seq_cst,
 * release and acquire fences.  The sleeps are waits for the value.
 *
 * Properties, for two threads at a barrier of two:
 *  P1 (publication): what a thread stored before its wait is seen by the
 *     other after its own, the serial thread or not.
 *  P2 (destroy): the first to return, the serial thread or not, destroys
 *     the barrier and frees it at once; the other thread's accesses all
 *     come before (GenMC reports one that does not).  C11 orders what is
 *     before a release fence, but not the store after it, so the store
 *     that leaves, membar_release and atomic_dec_uint_nv in the code, is
 *     a release store here.
 *
 * Variants: NO_BEFORE drops membar_sync before the arrival, NO_AFTER the
 * one after it, NO_ACQUIRE the fence after the sleep (all P1);
 * NO_LEAVE makes that store relaxed, NO_DRAIN the
 * acquire fence in destroy (P2).
 */
#include <assert.h>
#include <genmc.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#define	COUNT		2U
#define	ROUNDS		(0xffffffffU / COUNT)
#define	PTB_DESTROY	0x80000000U

static struct barrier {
	atomic_uint	arr, gen, inside;
} *b;
static atomic_int data[2], first;

#define	LOAD(p)		atomic_load_explicit((p), memory_order_relaxed)
#define	STORE(p, v)	atomic_store_explicit((p), (v), memory_order_relaxed)

static bool
cas(atomic_uint *p, unsigned int o, unsigned int n)
{
	return atomic_compare_exchange_strong_explicit(p, &o, n,
	    memory_order_relaxed, memory_order_relaxed);
}

static bool
passed(unsigned int g, unsigned int round)
{
	unsigned int left = round >= g ? round - g : round + (ROUNDS - g);

	return left > ROUNDS / 2;
}

static void
leave(void)
{
#ifndef NO_LEAVE
	(void)atomic_fetch_sub_explicit(&b->inside, 1, memory_order_release);
#else
	(void)atomic_fetch_sub_explicit(&b->inside, 1, memory_order_relaxed);
#endif
}

static bool
barrier_wait(void)
{
	unsigned int g, n;

	(void)atomic_fetch_add_explicit(&b->inside, 1, memory_order_relaxed);
#ifndef NO_BEFORE
	atomic_thread_fence(memory_order_seq_cst);
#endif
	do {
		n = LOAD(&b->arr);
	} while (!cas(&b->arr, n, n + 1 == ROUNDS * COUNT ? 0 : n + 1));
#ifndef NO_AFTER
	atomic_thread_fence(memory_order_seq_cst);
#endif
	if (n % COUNT == COUNT - 1) {
		do {
			g = LOAD(&b->gen);
		} while (!cas(&b->gen, g, g + 1 == ROUNDS ? 0 : g + 1));
		leave();
		return true;
	}
	g = LOAD(&b->gen);
	__VERIFIER_assume(passed(g, n / COUNT));
#ifndef NO_ACQUIRE
	atomic_thread_fence(memory_order_acquire);
#endif
	leave();
	return false;
}

static void
destroy(void)
{
	(void)atomic_fetch_or_explicit(&b->inside, PTB_DESTROY,
	    memory_order_relaxed);
	__VERIFIER_assume(LOAD(&b->inside) == PTB_DESTROY);
#ifndef NO_DRAIN
	atomic_thread_fence(memory_order_acquire);
#endif
	free(b);
}

static void *
thread(void *arg)
{
	int me = (int)(size_t)arg;

	STORE(&data[me], 1);
	(void)barrier_wait();
	assert(LOAD(&data[1 - me]) == 1);		/* P1 */
	if (atomic_exchange_explicit(&first, 1, memory_order_relaxed) == 0)
		destroy();
	return NULL;
}

int
main(void)
{
	pthread_t t[2];

	b = malloc(sizeof(*b));
	atomic_init(&b->arr, 0);
	atomic_init(&b->gen, 0);
	atomic_init(&b->inside, 0);
	pthread_create(&t[0], NULL, thread, (void *)0);
	pthread_create(&t[1], NULL, thread, (void *)1);
	pthread_join(t[0], NULL);
	pthread_join(t[1], NULL);
	return 0;
}
