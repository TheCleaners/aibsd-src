/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The two stores and two loads on which WorkDisable.tla rests, with
 * stores that reach other CPUs late (a store buffer, as on x86): a
 * queuer claims the work item and then reads the disable count
 * (queue_work: acquire_work, work_disabled_p); a disabler raises the
 * count and then reads the claim (work_disable_raise, then work_queue
 * in cancel_work_sync); sys/external/bsd/common/linux/linux_work.c.
 *
 * Checked with CBMC: one of the two sees the other, given
 * membar_sync() between each store and the load that follows it.
 * Without it (-DNO_BARRIER) each can read the old value, and the
 * check is to fail: run-models runs it both ways.
 *
 * This is the pattern, not the kernel's code, and one memory model.
 * That membar_sync() orders a store before a later load on every port
 * is its definition and is not checked here.
 */

unsigned long work_owner;	/* work->work_owner: claimed or not */
unsigned work_disable;		/* work->work_disable */

_Bool queuer_saw_enabled, disabler_saw_unclaimed, qdone, ddone;

#ifdef NO_BARRIER
#define	membar_sync()	((void)0)
#else
#define	membar_sync()	__asm__ __volatile__("mfence")
#endif

static void
queuer(void)
{

	work_owner = 1;			/* acquire_work */
	membar_sync();			/* work_disabled_p */
	queuer_saw_enabled = (work_disable == 0);
	qdone = 1;
}

static void
disabler(void)
{

	work_disable = 1;		/* work_disable_raise */
	membar_sync();
	disabler_saw_unclaimed = (work_owner == 0);	/* work_queue */
	ddone = 1;
}

int
main(void)
{

__CPROVER_ASYNC_1:
	queuer();
__CPROVER_ASYNC_2:
	disabler();
	__CPROVER_assume(qdone && ddone);
	__CPROVER_assert(!(queuer_saw_enabled && disabler_saw_unclaimed),
	    "one of the two sees the other");
	return 0;
}
