/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The two stores and two loads on which VconsDraw.tla rests, with
 * stores that reach other CPUs late (a store buffer, as on x86): a
 * writer counts its change and then looks at the drawing token
 * (vcons_dirty); the soft interrupt, having drawn, gives the token
 * back and then looks at the count again (vcons_softintr);
 * sys/dev/wscons/wsdisplay_vcons.c.
 *
 * Checked with CBMC: a change is not left with nobody to draw it --
 * either the writer sees the token given back and takes it, or the
 * soft interrupt sees the count -- given membar_sync() between each
 * store and the load that follows it.  Without it (-DNO_BARRIER) the
 * writer can see the token still taken and the soft interrupt the old
 * count, and the check is to fail: run-models runs it both ways.
 *
 * This is the pattern, not the kernel's code, and one memory model.
 * That membar_sync() orders a store before a later load on every port
 * is its definition and is not checked here.
 */

unsigned scr_dirty;		/* scr->scr_dirty, taken (0) by the drawing */
unsigned intr_state = 1;	/* vdp->intr_state: armed (1) while it draws */

_Bool writer_saw_armed, softint_saw_clean, wdone, sdone;

#ifdef NO_BARRIER
#define	membar_sync()	((void)0)
#else
#define	membar_sync()	__asm__ __volatile__("mfence")
#endif

static void
writer(void)
{

	scr_dirty = 1;			/* atomic_inc_uint */
	membar_sync();
	writer_saw_armed = (intr_state != 0);
	wdone = 1;
}

static void
softint(void)
{

	intr_state = 0;			/* the token given back */
	membar_sync();
	softint_saw_clean = (scr_dirty == 0);
	sdone = 1;
}

int
main(void)
{

__CPROVER_ASYNC_1:
	writer();
__CPROVER_ASYNC_2:
	softint();
	__CPROVER_assume(wdone && sdone);
	__CPROVER_assert(!(writer_saw_armed && softint_saw_clean),
	    "one of the two sees the other");
	return 0;
}
