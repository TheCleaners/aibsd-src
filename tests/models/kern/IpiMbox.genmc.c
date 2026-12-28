/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * IpiMbox.genmc.c: messages to another CPU and the interrupt that
 * announces them, for GenMC (run-models).
 *
 * Mirrors sys/kern/subr_ipi.c, ipi_mark_pending(), put_msg() and
 * ipi_cpu_handler() with ipi_msg_cpu_handler(), and intr_ipi_send() in
 * sys/arch/arm/pic/pic.c.  Two CPUs each leave a message in the mailbox
 * of a third, which may be handling the first interrupt while the second
 * message arrives.  A CPU that finds the bit in ci_ipipend set sends no
 * interrupt.  The interrupt is a flag: sending it again while it is
 * pending changes nothing.  dsb(ishst) before the write that raises it is
 * a release fence here, taking the interrupt an acquire.
 *
 * Property: once no interrupt is pending, no message is left, so that no
 * sender waits for ever in ipi_wait().
 *
 * Variants: NO_SEND_SYNC drops membar_sync before the look at ci_ipipend,
 * NO_HANDLER_SYNC the one after the swap in the handler, NO_DSB the
 * barrier before the interrupt is raised.  Each fails.
 */
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>

static atomic_int msg[2], pend, irq;
static int done[2];

static void
send(int i)
{

	/* put_msg() */
	atomic_store_explicit(&msg[i], 1, memory_order_relaxed);

	/* ipi_mark_pending() */
#ifndef NO_SEND_SYNC
	atomic_thread_fence(memory_order_seq_cst);
#endif
	if (atomic_load_explicit(&pend, memory_order_acquire) != 0)
		return;
	atomic_thread_fence(memory_order_release);
	atomic_fetch_or_explicit(&pend, 1, memory_order_relaxed);

	/* intr_ipi_send() */
#ifndef NO_DSB
	atomic_thread_fence(memory_order_release);
#endif
	atomic_store_explicit(&irq, 1, memory_order_relaxed);
}

static void
handler(void)
{

	/* The interrupt is taken, ipi_cpu_handler(). */
	if (atomic_exchange_explicit(&irq, 0, memory_order_acquire) == 0)
		return;
	if (atomic_load_explicit(&pend, memory_order_relaxed) == 0)
		return;
	if (atomic_exchange_explicit(&pend, 0, memory_order_relaxed) == 0)
		return;
#ifndef NO_HANDLER_SYNC
	atomic_thread_fence(memory_order_seq_cst);
#else
	atomic_thread_fence(memory_order_acquire);
#endif

	/* ipi_msg_cpu_handler() */
	for (int i = 0; i < 2; i++) {
		if (atomic_load_explicit(&msg[i], memory_order_acquire) == 0)
			continue;
		atomic_store_explicit(&msg[i], 0, memory_order_relaxed);
		done[i] = 1;
	}
}

static void *
sender(void *arg)
{

	send(arg != NULL);
	return NULL;
}

static void *
receiver(void *arg)
{

	handler();
	handler();
	return NULL;
}

int
main(void)
{
	static int one;
	pthread_t a, b, r;

	pthread_create(&a, NULL, sender, NULL);
	pthread_create(&b, NULL, sender, &one);
	pthread_create(&r, NULL, receiver, NULL);
	pthread_join(a, NULL);
	pthread_join(b, NULL);
	pthread_join(r, NULL);

	/* What is still pending is handled now; then all must be done. */
	handler();
	assert(done[0] == 1);
	assert(done[1] == 1);
	return 0;
}
