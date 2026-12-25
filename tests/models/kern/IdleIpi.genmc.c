/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * IdleIpi.genmc.c: waking a CPU out of an idle state that only an
 * interrupt ends, for GenMC (run-models).
 *
 * Mirrors sys/arch/x86/acpi/acpi_cpu_md.c, acpicpu_md_cstate_io(),
 * against the CAS in sys/kern/kern_runq.c, sched_resched_cpu(), and the
 * look at ci_idle_ipi in sys/arch/x86/x86/x86_machdep.c,
 * cpu_need_resched().  A CPU in C1 is woken by the store to
 * ci_want_resched itself; in the deeper states it is not, and sets
 * ci_idle_ipi so that it is sent an interrupt.  The CAS is a locked
 * instruction and thus a full barrier on x86: a relaxed RMW and a
 * seq_cst fence here.
 *
 * Property: the CPU does not sleep without an interrupt on its way
 * while a waker has set ci_want_resched.
 *
 * Variants: NO_IDLE_SYNC drops membar_sync on the idle side, NO_WAKE_SYNC
 * the barrier that is part of the CAS, NO_EARLY_FLAG sets ci_idle_ipi after
 * the look at ci_want_resched.  Each fails.
 */
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>

static atomic_int want_resched, idle_ipi, ipi;
static int slept;

static void *
waker(void *arg)
{
	int o = 0;

	atomic_compare_exchange_strong_explicit(&want_resched, &o, 1,
	    memory_order_relaxed, memory_order_relaxed);
#ifndef NO_WAKE_SYNC
	atomic_thread_fence(memory_order_seq_cst);
#endif
	if (atomic_load_explicit(&idle_ipi, memory_order_relaxed) != 0)
		atomic_store_explicit(&ipi, 1, memory_order_relaxed);
	return NULL;
}

static void *
idle(void *arg)
{
#ifndef NO_EARLY_FLAG
	atomic_store_explicit(&idle_ipi, 1, memory_order_relaxed);
#endif
#ifndef NO_IDLE_SYNC
	atomic_thread_fence(memory_order_seq_cst);
#endif
	if (atomic_load_explicit(&want_resched, memory_order_relaxed) == 0)
		slept = 1;
#ifdef NO_EARLY_FLAG
	atomic_store_explicit(&idle_ipi, 1, memory_order_relaxed);
#endif
	return NULL;
}

int
main(void)
{
	pthread_t w, i;

	pthread_create(&w, NULL, waker, NULL);
	pthread_create(&i, NULL, idle, NULL);
	pthread_join(w, NULL);
	pthread_join(i, NULL);

	/* All stores are visible now: asleep for good, or woken? */
	assert(!slept ||
	    atomic_load_explicit(&ipi, memory_order_relaxed) == 1);
	return 0;
}
