/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * KuserClock.genmc.c: programs that read the clock from the page of
 * sys/kuserpage.h, under weak memory, for GenMC (run-models).
 *
 * Mirrors tc_share_begin() and tc_share_end() of sys/kern/kern_tc.c as
 * tc_windup() and tc_setclock() call them, and __kuserclock() of
 * lib/libc/sys/kuserpage.c.  The writer holds timecounter_lock, so there
 * is one.  It changes the clock twice.  "kernel" stands for what system
 * calls compute the time from (timehands, timebase): the writer changes it
 * between begin and end, and a system call reads it with acquire
 * semantics.  Two fields stand for those of struct kup_clock.  Time only
 * grows here: version N of the clock is later than N - 1.
 *
 * A reader gives up after some tries; the library makes a system call then.
 *
 * Properties:
 *  P1: what a reader accepts belongs to one version.
 *  P2: after a system call has returned version N, the page does not
 *      give an older one.
 *  P3: after the page has given version N, a system call does not give an
 *      older one, and neither does the page.
 *
 * Variants: NO_BEGIN_FENCE and NO_END_FENCE drop the writer's
 * membar_producer(), NO_FIRST_ACQUIRE and NO_SECOND_ACQUIRE the reader's
 * membar_acquire(), NO_ODD_CHECK lets the reader use the page while it is
 * being changed, and NO_EARLY_BEGIN changes the kernel's clock before
 * tc_share_begin().  Each fails under some model.
 */
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

#define	UPDATES	2
#define	TRIES	2

#define	LOAD(p)		atomic_load_explicit((p), memory_order_relaxed)
#define	STORE(p, v)	atomic_store_explicit((p), (v), memory_order_relaxed)
#define	membar_producer() atomic_thread_fence(memory_order_release)
#define	membar_acquire() atomic_thread_fence(memory_order_acquire)

static atomic_int kc_gen;
static atomic_int kc_count, kc_uptime;	/* two fields of the page */
static atomic_int kernel;

static void
tc_share_begin(void)
{

	STORE(&kc_gen, LOAD(&kc_gen) + 1);
#ifndef NO_BEGIN_FENCE
	membar_producer();
#endif
}

static void
tc_share_end(int version)
{

	STORE(&kc_count, version);
	STORE(&kc_uptime, version);
#ifndef NO_END_FENCE
	membar_producer();
#endif
	STORE(&kc_gen, LOAD(&kc_gen) + 1);
}

static void *
writer(void *arg)
{

	for (int v = 1; v <= UPDATES; v++) {
#ifndef NO_EARLY_BEGIN
		tc_share_begin();
#endif
		atomic_store_explicit(&kernel, v, memory_order_release);
#ifdef NO_EARLY_BEGIN
		tc_share_begin();
#endif
		tc_share_end(v);
	}
	return NULL;
}

/* A system call. */
static int
kernel_clock(void)
{

	return atomic_load_explicit(&kernel, memory_order_acquire);
}

/* __kuserclock(); -1 if it gave up. */
static int
page_clock(void)
{
	int gen, count, uptime;

	for (int tries = 0; tries < TRIES; tries++) {
		gen = LOAD(&kc_gen);
#ifndef NO_FIRST_ACQUIRE
		membar_acquire();
#endif
#ifndef NO_ODD_CHECK
		if ((gen & 1) != 0)
			continue;
#endif
		count = LOAD(&kc_count);
		uptime = LOAD(&kc_uptime);
#ifndef NO_SECOND_ACQUIRE
		membar_acquire();
#endif
		if (gen != LOAD(&kc_gen))
			continue;
		assert(count == uptime);			/* P1 */
		return count;
	}
	return -1;
}

static void *
reader(void *arg)
{
	int before, page, again, after;

	before = kernel_clock();
	page = page_clock();
	if (page == -1)
		return NULL;
	assert(page >= before);					/* P2 */
	again = page_clock();
	assert(again == -1 || again >= page);			/* P3 */
	after = kernel_clock();
	assert(after >= page);					/* P3 */
	return NULL;
}

int
main(void)
{
	pthread_t w, r;

	pthread_create(&w, NULL, writer, NULL);
	pthread_create(&r, NULL, reader, NULL);
	pthread_join(w, NULL);
	pthread_join(r, NULL);
	return 0;
}
