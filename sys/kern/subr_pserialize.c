/*	$NetBSD: subr_pserialize.c,v 1.24 2023/10/04 20:28:06 ad Exp $	*/

/*-
 * Copyright (c) 2010, 2011, 2023 The NetBSD Foundation, Inc.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * Passive serialization.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: subr_pserialize.c,v 1.24 2023/10/04 20:28:06 ad Exp $");

#include <sys/param.h>

#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/cpu.h>
#include <sys/evcnt.h>
#include <sys/intr.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/percpu.h>
#include <sys/pserialize.h>
#include <sys/sdt.h>
#include <sys/xcall.h>

struct pserialize {
	char			psz_dummy;
};

static kmutex_t			psz_lock	__cacheline_aligned;
static struct evcnt		psz_ev_excl	__cacheline_aligned =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "pserialize", "exclusive access");
EVCNT_ATTACH_STATIC(psz_ev_excl);

/*
 * pserialize_init:
 *
 *	Initialize passive serialization structures.
 */
static void	psz_defer_init(void);

void
pserialize_init(void)
{

	mutex_init(&psz_lock, MUTEX_DEFAULT, IPL_NONE);
	psz_defer_init();
}

/*
 * pserialize_create:
 *
 *	Create and initialize a passive serialization object.
 */
pserialize_t
pserialize_create(void)
{
	pserialize_t psz;

	psz = kmem_zalloc(sizeof(*psz), KM_SLEEP);
	return psz;
}

/*
 * pserialize_destroy:
 *
 *	Destroy a passive serialization object.
 */
void
pserialize_destroy(pserialize_t psz)
{

	kmem_free(psz, sizeof(*psz));
}

/*
 * pserialize_perform:
 *
 *	Perform the write side of passive serialization.
 */
void
pserialize_perform(pserialize_t psz)
{

	KASSERT(!cpu_intr_p());
	KASSERT(!cpu_softintr_p());

	if (__predict_false(panicstr != NULL)) {
		return;
	}

	if (__predict_false(mp_online == false)) {
		psz_ev_excl.ev_count++;
		return;
	}

	/*
	 * Broadcast a NOP to all CPUs and wait until all of them complete.
	 */
	xc_barrier(XC_HIGHPRI);

	mutex_enter(&psz_lock);
	psz_ev_excl.ev_count++;
	mutex_exit(&psz_lock);
}

int
pserialize_read_enter(void)
{
	int s;

	s = splsoftserial();
	curcpu()->ci_psz_read_depth++;
	__insn_barrier();
	return s;
}

void
pserialize_read_exit(int s)
{

	KASSERT(__predict_false(cold) || kpreempt_disabled());

	__insn_barrier();
	if (__predict_false(curcpu()->ci_psz_read_depth-- == 0))
		panic("mismatching pserialize_read_exit()");
	splx(s);
}

/*
 * pserialize_in_read_section:
 *
 *	True if the caller is in a pserialize read section.  To be used
 *	only for diagnostic assertions where we want to guarantee the
 *	condition like:
 *
 *		KASSERT(pserialize_in_read_section());
 */
bool
pserialize_in_read_section(void)
{

	return kpreempt_disabled() && curcpu()->ci_psz_read_depth > 0;
}

/*
 * pserialize_not_in_read_section:
 *
 *	True if the caller is not in a pserialize read section.  To be
 *	used only for diagnostic assertions where we want to guarantee
 *	the condition like:
 *
 *		KASSERT(pserialize_not_in_read_section());
 */
bool
pserialize_not_in_read_section(void)
{
	bool notin;
	long pctr;

	pctr = lwp_pctr();
	notin = __predict_true(curcpu()->ci_psz_read_depth == 0);

	/*
	 * If we had a context switch, we're definitely not in a
	 * pserialize read section because pserialize read sections
	 * block preemption.
	 */
	if (__predict_false(pctr != lwp_pctr()))
		notin = true;

	return notin;
}

/*
 * Deferred work after a grace period.
 *
 * pserialize_defer() pushes a callback on the current CPU's queue.  A
 * reclaimer thread takes every CPU's queue at once, then waits for one
 * grace period that starts after the take, then runs the whole batch:
 * one grace period per batch, not one per object.  Callbacks queued
 * while a grace period runs wait for the next batch: a CPU may already
 * have passed its quiescent point by the time they were queued.  The
 * protocol is modelled in tests/models/kern/PszDefer.tla.
 *
 * A queue is only pushed onto (by its CPU) and taken whole (by the
 * reclaimer), so the lock-free stack has no ABA problem.
 *
 * The first push onto an empty queue kicks the reclaimer: it sets
 * psz_defer_kicked and schedules a softint that wakes the thread, since
 * the pusher may be inside a read section.  The reclaimer clears the
 * flag before the take, so a push that the take misses kicks again.
 */

struct psz_defer_queue {
	struct pserialize_cb	*volatile pdq_head;
};

static percpu_t			*psz_defer_pc;
static void			*psz_defer_si;
static volatile unsigned	psz_defer_kicked;
static kmutex_t			psz_defer_lock	__cacheline_aligned;
static kcondvar_t		psz_defer_cv;
static uint64_t			psz_defer_gen;		/* batches finished */
static uint64_t			psz_defer_want;		/* batches wanted */
static bool			psz_defer_running;	/* batch taken */
static lwp_t			*psz_defer_lwp;		/* the reclaimer */

#ifdef DIAGNOSTIC
/*
 * Test hook (tests/modules/psz_tester): run batches without the grace
 * period, which the test must then catch.  Never set otherwise.
 */
volatile bool pserialize_defer_skip_grace;
#endif

static struct evcnt psz_ev_batch = EVCNT_INITIALIZER(EVCNT_TYPE_MISC,
    NULL, "pserialize", "deferred batches");
static struct evcnt psz_ev_cb = EVCNT_INITIALIZER(EVCNT_TYPE_MISC,
    NULL, "pserialize", "deferred callbacks");
EVCNT_ATTACH_STATIC(psz_ev_batch);
EVCNT_ATTACH_STATIC(psz_ev_cb);

/* Each batch's size, for its distribution: dtrace quantize(arg0). */
SDT_PROBE_DEFINE1(sdt, kernel, pserialize, defer__batch,
    "uint64_t"/*callbacks*/);

static void
psz_defer_init(void)
{

	mutex_init(&psz_defer_lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&psz_defer_cv, "pszdefer");
	psz_defer_pc = percpu_alloc(sizeof(struct psz_defer_queue));
}

/*
 * psz_defer_wake:
 *
 *	Softint: wake the reclaimer.  pserialize_defer() may run inside a
 *	read section or a softint, where taking the adaptive lock could
 *	block, so the wakeup is passed on from here.
 */
static void
psz_defer_wake(void *cookie)
{

	mutex_enter(&psz_defer_lock);
	cv_broadcast(&psz_defer_cv);
	mutex_exit(&psz_defer_lock);
}

static void
psz_defer_kick(void)
{

	KASSERT(kpreempt_disabled());
	/*
	 * The push before the kick: a reclaimer that clears the flag
	 * after the swap below reads it must also see the push.
	 */
	membar_sync();
	if (atomic_swap_uint(&psz_defer_kicked, 1) == 0 &&
	    psz_defer_si != NULL)
		softint_schedule(psz_defer_si);
}

/*
 * pserialize_defer:
 *
 *	Run fn(cb) in thread context once every read section that might
 *	have seen the object holding cb has ended.  The object must
 *	already be unreachable for new readers.  Does not sleep; may be
 *	called from thread or softint context, inside a read section
 *	too, but not from a hardware interrupt.
 */
void
pserialize_defer(struct pserialize_cb *cb, void (*fn)(struct pserialize_cb *))
{
	struct psz_defer_queue *pdq;
	struct pserialize_cb *head;

	KASSERT(!cpu_intr_p());

	cb->psc_fn = fn;
	pdq = percpu_getref(psz_defer_pc);
	do {
		head = pdq->pdq_head;
		cb->psc_next = head;
		membar_release();	/* cb before it is published */
	} while (atomic_cas_ptr(&pdq->pdq_head, head, cb) != head);
	/* softint_schedule() wants preemption off: kick before putref. */
	if (head == NULL)
		psz_defer_kick();
	percpu_putref(psz_defer_pc);
}

static void
psz_defer_take(void *p, void *arg, struct cpu_info *ci)
{
	struct psz_defer_queue *pdq = p;
	struct pserialize_cb **heads = arg;

	KASSERT(cpu_index(ci) < (u_int)ncpu);
	heads[cpu_index(ci)] = atomic_swap_ptr(&pdq->pdq_head, NULL);
}

static void
psz_defer_thread(void *cookie)
{
	struct pserialize_cb **heads, *cb, *next;
	uint64_t n;
	u_int i, nheads = ncpu;	/* final once threads run */
	bool any;

	heads = kmem_zalloc(nheads * sizeof(*heads), KM_SLEEP);
	mutex_enter(&psz_defer_lock);
	for (;;) {
		while (psz_defer_kicked == 0 &&
		    psz_defer_want <= psz_defer_gen)
			cv_wait(&psz_defer_cv, &psz_defer_lock);
		psz_defer_running = true;
		mutex_exit(&psz_defer_lock);

		/*
		 * Clear the kick before the take: a callback queued after
		 * the take finds its queue empty and kicks again.
		 */
		atomic_store_relaxed(&psz_defer_kicked, 0);
		membar_sync();
		percpu_foreach(psz_defer_pc, psz_defer_take, heads);
		membar_acquire();	/* the callbacks as published */
		for (any = false, i = 0; i < nheads; i++)
			any |= heads[i] != NULL;

		if (any) {
			/* A grace period that starts after the take. */
#ifdef DIAGNOSTIC
			if (!pserialize_defer_skip_grace)
#endif
			if (mp_online)
				xc_barrier(XC_HIGHPRI);
			n = 0;
			for (i = 0; i < nheads; i++) {
				for (cb = heads[i]; cb != NULL; cb = next) {
					next = cb->psc_next;
					(*cb->psc_fn)(cb);
					n++;
					preempt_point();
				}
				heads[i] = NULL;
			}
			psz_ev_batch.ev_count++;
			psz_ev_cb.ev_count += n;
			SDT_PROBE1(sdt, kernel, pserialize, defer__batch, n);
		}

		mutex_enter(&psz_defer_lock);
		psz_defer_running = false;
		psz_defer_gen++;
		cv_broadcast(&psz_defer_cv);
	}
}

/*
 * pserialize_defer_barrier:
 *
 *	Wait until every callback queued before the call has run: before
 *	a module that queued callbacks goes away, or a pool whose objects
 *	they free is destroyed.  Thread context, not from a callback
 *	(the reclaimer would wait for itself), and not before the
 *	reclaimer has started.  Callbacks queued by callbacks may still
 *	be pending when it returns.
 */
void
pserialize_defer_barrier(void)
{
	uint64_t target;

	ASSERT_SLEEPABLE();

	if (__predict_false(panicstr != NULL))
		return;
	if (psz_defer_lwp == NULL)
		panic("%s: before the reclaimer has started", __func__);
	KASSERTMSG(curlwp != psz_defer_lwp, "%s: from a callback", __func__);

	mutex_enter(&psz_defer_lock);
	/*
	 * A batch already taken may not hold our callbacks: they run in
	 * the batch after it.
	 */
	target = psz_defer_gen + (psz_defer_running ? 2 : 1);
	if (psz_defer_want < target)
		psz_defer_want = target;
	cv_broadcast(&psz_defer_cv);
	while (psz_defer_gen < target)
		cv_wait(&psz_defer_cv, &psz_defer_lock);
	mutex_exit(&psz_defer_lock);
}

/*
 * pserialize_defer_start:
 *
 *	Start the reclaimer once threads and softints can be created.
 *	Callbacks queued before then wait for it.  A rump kernel without
 *	threads has no grace periods at all (pserialize_perform cannot
 *	wait either) and never starts it.
 */
void
pserialize_defer_start(void)
{
	lwp_t *l;

	psz_defer_si = softint_establish(SOFTINT_CLOCK | SOFTINT_MPSAFE,
	    psz_defer_wake, NULL);
	if (psz_defer_si == NULL)
		panic("%s: softint", __func__);
	psz_defer_kicked = 1;
	if (kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL, psz_defer_thread,
	    NULL, &l, "pszdefer"))
		panic("%s: kthread", __func__);
	psz_defer_lwp = l;
}
