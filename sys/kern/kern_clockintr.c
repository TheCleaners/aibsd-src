/*	$NetBSD$	*/

/*
 * Copyright (c) 2003 Dale Rahn <drahn@openbsd.org>
 * Copyright (c) 2020 Mark Kettenis <kettenis@openbsd.org>
 * Copyright (c) 2020-2024 Scott Cheloha <cheloha@openbsd.org>
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

/*
 * Clock interrupts as per-CPU queues of events, after OpenBSD's
 * kern_clockintr.c.
 *
 * Each CPU keeps a queue of events ordered by when they are due and
 * programs its one-shot timer (struct intrclock, from machine-dependent
 * code) for the earliest.  The timer's interrupt runs what is due, then
 * rearms for the earliest left.  hardclock(9) is one such event on each
 * CPU; others follow.  Ports without a one-shot timer keep calling
 * hardclock(9) from a periodic interrupt and never come here.
 *
 * Rules beyond OpenBSD's, each from a model of this design with a
 * variant that breaks it:
 *
 * - Only a CPU can program its own timer.  An event that becomes the
 *   earliest on another CPU's queue, earlier than that CPU's timer is
 *   set for, makes the scheduling CPU kick it (an IPI that triggers its
 *   timer), unless that CPU is dispatching and will rearm anyway.
 *   Without a tick nothing else would wake it in time.
 * - Dispatch compares the earliest event's time with the clock before
 *   running it: interrupts come late, early or spuriously.
 * - A cancel or schedule that comes while an event's callback runs
 *   overrides the callback's own request to run again.
 *
 * Locking: each queue has a spin mutex at IPL_SCHED.  The kick handler
 * runs at IPL_HIGH and takes no lock: it only triggers the local timer.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#ifdef _KERNEL_OPT
#include "opt_multiprocessor.h"
#endif

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/clockintr.h>
#include <sys/cpu.h>
#include <sys/intr.h>
#include <sys/ipi.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/timevar.h>

static void clockintr_cancel_locked(struct clockintr *);
static void clockintr_hardclock(struct clockrequest *, void *, void *);
#ifdef MULTIPROCESSOR
static void clockintr_kick(void *);
#endif
static void clockintr_schedule_locked(struct clockintr *, uint64_t);
static void clockqueue_intrclock_reprogram(struct clockqueue *);
static void clockqueue_pend_delete(struct clockqueue *, struct clockintr *);
static void clockqueue_pend_insert(struct clockqueue *, struct clockintr *,
    uint64_t);
static void clockqueue_rearm(struct clockqueue *, uint64_t);
static uint64_t nsec_advance(uint64_t *, uint64_t, uint64_t);

#ifdef MULTIPROCESSOR
static u_int clockintr_kick_ipi;
#endif
static uint64_t hardclock_period;	/* ns */

static inline struct clockqueue *
clockqueue_of(struct cpu_info *ci)
{

	return ci->ci_data.cpu_clockq;
}

static inline struct clockqueue *
clockqueue_cur(void)
{

	return clockqueue_of(curcpu());
}

/*
 * The time since boot in nanoseconds, from the timecounter.
 */
uint64_t
clockintr_nsecuptime(void)
{
	struct bintime bt;

	binuptime(&bt);
	return (uint64_t)bt.sec * 1000000000ULL +
	    (((uint64_t)1000000000 * (uint32_t)(bt.frac >> 32)) >> 32);
}

/*
 * Once, before cpu_initclocks() starts the first CPU's timer.
 */
void
clockintr_init(void)
{

#ifdef MULTIPROCESSOR
	clockintr_kick_ipi = ipi_register(clockintr_kick, NULL);
	if (clockintr_kick_ipi == 0)
		panic("%s: no IPI for clock interrupt kicks", __func__);
#endif
}

/*
 * For each CPU as it attaches.
 */
void
clockintr_init_cpu(struct cpu_info *ci)
{
	struct clockqueue *cq;

	cq = kmem_zalloc(sizeof(*cq), KM_SLEEP);
	cq->cq_request.cr_queue = cq;
	mutex_init(&cq->cq_mtx, MUTEX_DEFAULT, IPL_SCHED);
	cv_init(&cq->cq_cv, "clkbar");
	TAILQ_INIT(&cq->cq_all);
	TAILQ_INIT(&cq->cq_pend);
	cq->cq_cpu = ci;
	cq->cq_gen = 1;
	cq->cq_flags = CQ_INIT;
	ci->ci_data.cpu_clockq = cq;
}

/*
 * Whether the calling CPU's clock interrupts come through here.
 */
bool
clockintr_active(void)
{
	struct clockqueue *cq = clockqueue_cur();

	return cq != NULL && (cq->cq_flags & CQ_INTRCLOCK) != 0;
}

/*
 * Machine-dependent code, on each CPU, installs its one-shot timer
 * here and then calls clockintr_trigger() to start the cycle.
 */
void
clockintr_cpu_init(const struct intrclock *ic)
{
	struct cpu_info *ci = curcpu();
	struct clockqueue *cq = clockqueue_of(ci);
	uint64_t offset;

	KASSERT(cq != NULL && (cq->cq_flags & CQ_INIT));
#ifdef MULTIPROCESSOR
	KASSERT(clockintr_kick_ipi != 0);
#endif

	/* hz is final by now: cpu_initclocks() may have changed it. */
	KASSERT(hz > 0);
	if (hardclock_period == 0)
		hardclock_period = 1000000000ULL / hz;
	KASSERT(hardclock_period == 1000000000ULL / hz);

	if (cq->cq_hardclock.cl_queue == NULL) {
		clockintr_bind(&cq->cq_hardclock, ci, clockintr_hardclock,
		    NULL);
	}

	mutex_spin_enter(&cq->cq_mtx);
	if ((cq->cq_flags & CQ_INTRCLOCK) == 0) {
		cq->cq_intrclock = *ic;
		cq->cq_flags |= CQ_INTRCLOCK;
	}
	/*
	 * Keep the CPUs' hardclocks apart so they do not all contend
	 * for the same locks at once.
	 */
	offset = hardclock_period / MAXCPUS * (cpu_index(ci) % MAXCPUS);
	if ((cq->cq_hardclock.cl_flags & CLST_PENDING) == 0) {
		uint64_t now = clockintr_nsecuptime();
		uint64_t next = now - now % hardclock_period + offset;

		if (next <= now)
			next += hardclock_period;
		clockintr_schedule_locked(&cq->cq_hardclock, next);
	}
	mutex_spin_exit(&cq->cq_mtx);
}

/*
 * Start the dispatch cycle on the calling CPU.
 */
void
clockintr_trigger(void)
{
	struct clockqueue *cq = clockqueue_cur();

	KASSERT(cq->cq_flags & CQ_INIT);
	if (cq->cq_flags & CQ_INTRCLOCK)
		cq->cq_intrclock.ic_trigger(cq->cq_intrclock.ic_cookie);
}

#ifdef MULTIPROCESSOR
/*
 * IPI handler: another CPU put an event at the head of this CPU's
 * queue, earlier than its timer was set for.  Fire the timer now; the
 * dispatch it causes rearms for the head.
 */
static void
clockintr_kick(void *arg)
{
	struct clockqueue *cq = clockqueue_cur();

	if (cq != NULL && (cq->cq_flags & CQ_INTRCLOCK))
		cq->cq_intrclock.ic_trigger(cq->cq_intrclock.ic_cookie);
}
#endif

static void
clockqueue_late(struct clockqueue *cq, uint64_t lateness)
{
	u_int b = 0;

	lateness >>= 10;
	while (lateness != 0 && b < CLOCKINTR_NLATE - 1) {
		lateness >>= 1;
		b++;
	}
	cq->cq_stat.cs_late[b]++;
}

/*
 * Run all expired events queued on the calling CPU.  Called from the
 * timer interrupt at IPL_SCHED.
 */
int
clockintr_dispatch(void *frame)
{
	uint64_t lateness = 0, run = 0, start, next;
	struct clockqueue *cq = clockqueue_cur();
	struct clockrequest *request = &cq->cq_request;
	struct clockintr *cl;
	void *arg;
	void (*func)(struct clockrequest *, void *, void *);
	uint32_t ogen;

	if (cq->cq_dispatch != 0)
		panic("%s: recursive dispatch", __func__);
	cq->cq_dispatch = 1;

	KASSERT(cq->cq_flags & CQ_INIT);

	mutex_spin_enter(&cq->cq_mtx);
	cq->cq_flags |= CQ_DISPATCHING;
	cq->cq_armed = 0;		/* the timer has fired */

	start = clockintr_nsecuptime();
	cq->cq_uptime = start;
	if (TAILQ_EMPTY(&cq->cq_pend))
		goto rearm;
	next = TAILQ_FIRST(&cq->cq_pend)->cl_expiration;
	if (cq->cq_uptime < next)
		goto rearm;
	lateness = start - next;

	for (;;) {
		cl = TAILQ_FIRST(&cq->cq_pend);
		if (cl == NULL)
			break;
		if (cq->cq_uptime < cl->cl_expiration) {
			/* Look at the clock again before giving up. */
			cq->cq_uptime = clockintr_nsecuptime();
			if (cq->cq_uptime < cl->cl_expiration)
				break;
		}

		/* Due: run it, without the lock.  NoEarly (ClockIntr.tla). */
		KASSERT(cl->cl_expiration <= cq->cq_uptime);
		clockqueue_late(cq, cq->cq_uptime - cl->cl_expiration);
		clockqueue_pend_delete(cq, cl);
		request->cr_expiration = cl->cl_expiration;
		arg = cl->cl_arg;
		func = cl->cl_func;
		cq->cq_running = cl;
		mutex_spin_exit(&cq->cq_mtx);

		func(request, frame, arg);

		mutex_spin_enter(&cq->cq_mtx);
		cq->cq_running = NULL;
		if (cq->cq_flags & CQ_IGNORE_REQUEST) {
			cq->cq_flags &= ~CQ_IGNORE_REQUEST;
			request->cr_flags &= ~CR_RESCHEDULE;
		}
		if (request->cr_flags & CR_RESCHEDULE) {
			request->cr_flags &= ~CR_RESCHEDULE;
			clockqueue_pend_insert(cq, cl, request->cr_expiration);
		}
		if (cq->cq_flags & CQ_NEED_WAKEUP) {
			cq->cq_flags &= ~CQ_NEED_WAKEUP;
			cv_broadcast(&cq->cq_cv);
		}
		run++;
	}

rearm:
	/* Program the timer for the earliest event left, if any. */
	if ((cq->cq_flags & CQ_INTRCLOCK) && !TAILQ_EMPTY(&cq->cq_pend))
		clockqueue_rearm(cq, cq->cq_uptime);
	cq->cq_flags &= ~CQ_DISPATCHING;

	/* Statistics. */
	ogen = cq->cq_gen;
	cq->cq_gen = 0;
	membar_producer();
	cq->cq_stat.cs_dispatched += cq->cq_uptime - start;
	if (run > 0) {
		cq->cq_stat.cs_lateness += lateness;
		cq->cq_stat.cs_prompt++;
		cq->cq_stat.cs_run += run;
	} else if (!TAILQ_EMPTY(&cq->cq_pend)) {
		cq->cq_stat.cs_early++;
		cq->cq_stat.cs_earliness +=
		    TAILQ_FIRST(&cq->cq_pend)->cl_expiration - cq->cq_uptime;
	} else
		cq->cq_stat.cs_spurious++;
	membar_producer();
	cq->cq_gen = MAX(1, ogen + 1);

	/*
	 * ArmedCovers (tests/models/kern/ClockIntr.tla): a queue left with
	 * events has its timer armed no later than the earliest.
	 */
	KASSERT(TAILQ_EMPTY(&cq->cq_pend) ||
	    (cq->cq_flags & CQ_INTRCLOCK) == 0 ||
	    (cq->cq_armed != 0 &&
	     cq->cq_armed <= TAILQ_FIRST(&cq->cq_pend)->cl_expiration));

	mutex_spin_exit(&cq->cq_mtx);

	if (cq->cq_dispatch != 1)
		panic("%s: unexpected value: %u", __func__, cq->cq_dispatch);
	cq->cq_dispatch = 0;

	return run > 0;
}

/*
 * Schedule cl at the first multiple of period after its last
 * expiration that is still in the future.  Returns the periods passed.
 */
uint64_t
clockintr_advance(struct clockintr *cl, uint64_t period)
{
	uint64_t count, expiration;
	struct clockqueue *cq = cl->cl_queue;

	mutex_spin_enter(&cq->cq_mtx);
	expiration = cl->cl_expiration;
	count = nsec_advance(&expiration, period, clockintr_nsecuptime());
	clockintr_schedule_locked(cl, expiration);
	mutex_spin_exit(&cq->cq_mtx);

	return count;
}

/*
 * From a callback: run again period after the expiration it ran for,
 * skipping periods already past.  Returns the periods passed.
 */
uint64_t
clockrequest_advance(struct clockrequest *cr, uint64_t period)
{
	struct clockqueue *cq = cr->cr_queue;

	KASSERT(cr == &cq->cq_request);

	cr->cr_flags |= CR_RESCHEDULE;
	return nsec_advance(&cr->cr_expiration, period, cq->cq_uptime);
}

void
clockintr_cancel(struct clockintr *cl)
{
	struct clockqueue *cq = cl->cl_queue;

	mutex_spin_enter(&cq->cq_mtx);
	clockintr_cancel_locked(cl);
	mutex_spin_exit(&cq->cq_mtx);
}

static void
clockintr_cancel_locked(struct clockintr *cl)
{
	struct clockqueue *cq = cl->cl_queue;

	KASSERT(mutex_owned(&cq->cq_mtx));

	/*
	 * A cancelled head leaves the timer set early: the dispatch it
	 * causes finds nothing due and rearms.  Not worth an IPI.
	 */
	if (cl->cl_flags & CLST_PENDING)
		clockqueue_pend_delete(cq, cl);
	if (cl == cq->cq_running)
		cq->cq_flags |= CQ_IGNORE_REQUEST;
}

/*
 * Bind cl to ci's queue.  Events stay on the queue they are bound to;
 * a queue belongs to one CPU for the life of the system.
 */
void
clockintr_bind(struct clockintr *cl, struct cpu_info *ci,
    void (*func)(struct clockrequest *, void *, void *), void *arg)
{
	struct clockqueue *cq = clockqueue_of(ci);

	KASSERT(cl->cl_queue == NULL);
	KASSERT(cq != NULL);

	mutex_spin_enter(&cq->cq_mtx);
	cl->cl_arg = arg;
	cl->cl_func = func;
	cl->cl_queue = cq;
	TAILQ_INSERT_TAIL(&cq->cq_all, cl, cl_alink);
	mutex_spin_exit(&cq->cq_mtx);
}

void
clockintr_unbind(struct clockintr *cl, uint32_t flags)
{
	struct clockqueue *cq = cl->cl_queue;

	KASSERT((flags & ~CL_FLAG_MASK) == 0);

	mutex_spin_enter(&cq->cq_mtx);
	clockintr_cancel_locked(cl);
	TAILQ_REMOVE(&cq->cq_all, cl, cl_alink);
	if ((flags & CL_BARRIER) != 0) {
		KASSERT(cq->cq_cpu != curcpu() || cl != cq->cq_running);
		while (cl == cq->cq_running) {
			cq->cq_flags |= CQ_NEED_WAKEUP;
			cv_wait(&cq->cq_cv, &cq->cq_mtx);
		}
	}
	cl->cl_arg = NULL;
	cl->cl_func = NULL;
	cl->cl_queue = NULL;
	mutex_spin_exit(&cq->cq_mtx);
}

void
clockintr_schedule(struct clockintr *cl, uint64_t expiration)
{
	struct clockqueue *cq = cl->cl_queue;

	mutex_spin_enter(&cq->cq_mtx);
	clockintr_schedule_locked(cl, expiration);
	mutex_spin_exit(&cq->cq_mtx);
}

static void
clockintr_schedule_locked(struct clockintr *cl, uint64_t expiration)
{
	struct clockqueue *cq = cl->cl_queue;

	KASSERT(mutex_owned(&cq->cq_mtx));

	if (cl->cl_flags & CLST_PENDING)
		clockqueue_pend_delete(cq, cl);
	clockqueue_pend_insert(cq, cl, expiration);
	if (cl == cq->cq_running)
		cq->cq_flags |= CQ_IGNORE_REQUEST;

	/*
	 * A new earliest event must be covered by the timer.  A
	 * dispatching queue rearms for its head at the end; otherwise the
	 * owner reprograms, and anyone else kicks the owner if the timer
	 * is not already set early enough.
	 */
	if ((cq->cq_flags & (CQ_INTRCLOCK | CQ_DISPATCHING)) != CQ_INTRCLOCK)
		return;
	if (cl != TAILQ_FIRST(&cq->cq_pend))
		return;
	if (cq->cq_cpu == curcpu()) {
		clockqueue_intrclock_reprogram(cq);
	}
#ifdef MULTIPROCESSOR
	else if (cq->cq_armed == 0 || expiration < cq->cq_armed) {
		/* Taken as armed: the kick makes the owner dispatch soon. */
		cq->cq_armed = expiration;
		cq->cq_stat.cs_kicks++;
		ipi_trigger(clockintr_kick_ipi, cq->cq_cpu);
	}
#endif
}

/*
 * Stagger cl's first expiration: numer/denom of the way into period.
 */
void
clockintr_stagger(struct clockintr *cl, uint64_t period, uint32_t numer,
    uint32_t denom)
{
	struct clockqueue *cq = cl->cl_queue;

	KASSERT(numer < denom);

	mutex_spin_enter(&cq->cq_mtx);
	if (cl->cl_flags & CLST_PENDING)
		panic("%s: clock interrupt pending", __func__);
	cl->cl_expiration = period / denom * numer;
	mutex_spin_exit(&cq->cq_mtx);
}

/*
 * hardclock(9), once for every period that passed.
 */
static void
clockintr_hardclock(struct clockrequest *cr, void *frame, void *arg)
{
	uint64_t count, i;

	count = clockrequest_advance(cr, hardclock_period);
	for (i = 0; i < count; i++)
		hardclock(frame);
}

static void
clockqueue_pend_delete(struct clockqueue *cq, struct clockintr *cl)
{

	KASSERT(mutex_owned(&cq->cq_mtx));
	KASSERT(cl->cl_flags & CLST_PENDING);

	TAILQ_REMOVE(&cq->cq_pend, cl, cl_plink);
	cl->cl_flags &= ~CLST_PENDING;
}

static void
clockqueue_pend_insert(struct clockqueue *cq, struct clockintr *cl,
    uint64_t expiration)
{
	struct clockintr *elm;

	KASSERT(mutex_owned(&cq->cq_mtx));
	KASSERT((cl->cl_flags & CLST_PENDING) == 0);

	cl->cl_expiration = expiration;
	TAILQ_FOREACH(elm, &cq->cq_pend, cl_plink) {
		if (cl->cl_expiration < elm->cl_expiration)
			break;
	}
	if (elm == NULL)
		TAILQ_INSERT_TAIL(&cq->cq_pend, cl, cl_plink);
	else
		TAILQ_INSERT_BEFORE(elm, cl, cl_plink);
	cl->cl_flags |= CLST_PENDING;
}

/*
 * Program the owner's timer for the head, now being now.
 */
static void
clockqueue_rearm(struct clockqueue *cq, uint64_t now)
{
	uint64_t exp;

	KASSERT(mutex_owned(&cq->cq_mtx));
	KASSERT(cq->cq_cpu == curcpu());
	KASSERT(!TAILQ_EMPTY(&cq->cq_pend));

	exp = TAILQ_FIRST(&cq->cq_pend)->cl_expiration;
	cq->cq_armed = exp;
	if (now < exp)
		cq->cq_intrclock.ic_rearm(cq->cq_intrclock.ic_cookie,
		    exp - now);
	else
		cq->cq_intrclock.ic_trigger(cq->cq_intrclock.ic_cookie);
}

static void
clockqueue_intrclock_reprogram(struct clockqueue *cq)
{

	KASSERT(cq->cq_flags & CQ_INTRCLOCK);
	if (cq->cq_armed != 0 &&
	    cq->cq_armed <= TAILQ_FIRST(&cq->cq_pend)->cl_expiration)
		return;		/* already set early enough */
	clockqueue_rearm(cq, clockintr_nsecuptime());
}

/*
 * kern.clockintr: statistics summed over all CPUs, and the timer in use.
 */
static void
clockintr_stat_sum(struct clockintr_stat *sum)
{
	struct clockintr_stat one;
	struct cpu_info *ci;
	CPU_INFO_ITERATOR cii;
	struct clockqueue *cq;
	uint64_t *s, *o;
	uint32_t gen;
	u_int i;

	memset(sum, 0, sizeof(*sum));
	for (CPU_INFO_FOREACH(cii, ci)) {
		cq = clockqueue_of(ci);
		if (cq == NULL)
			continue;
		do {
			while ((gen = atomic_load_acquire(&cq->cq_gen)) == 0)
				SPINLOCK_BACKOFF_HOOK;
			memcpy(&one, &cq->cq_stat, sizeof(one));
			membar_consumer();
		} while (gen != atomic_load_relaxed(&cq->cq_gen));
		s = (uint64_t *)sum;
		o = (uint64_t *)&one;
		for (i = 0; i < sizeof(one) / sizeof(uint64_t); i++)
			s[i] += o[i];
	}
}

static int
sysctl_clockintr_stat(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct clockintr_stat sum;

	clockintr_stat_sum(&sum);
	node.sysctl_data = &sum;
	node.sysctl_size = sizeof(sum);
	return sysctl_lookup(SYSCTLFN_CALL(&node));
}

static int
sysctl_clockintr_field(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct clockintr_stat sum;
	uint64_t v;

	clockintr_stat_sum(&sum);
	memcpy(&v, (const char *)&sum + (uintptr_t)rnode->sysctl_data,
	    sizeof(v));
	node.sysctl_data = &v;
	return sysctl_lookup(SYSCTLFN_CALL(&node));
}

static int
sysctl_clockintr_intrclock(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct cpu_info *ci;
	CPU_INFO_ITERATOR cii;
	struct clockqueue *cq;
	char ic[32] = "none";

	for (CPU_INFO_FOREACH(cii, ci)) {
		cq = clockqueue_of(ci);
		if (cq != NULL && (cq->cq_flags & CQ_INTRCLOCK) &&
		    cq->cq_intrclock.ic_name != NULL) {
			strlcpy(ic, cq->cq_intrclock.ic_name, sizeof(ic));
			break;
		}
	}
	node.sysctl_data = ic;
	node.sysctl_size = strlen(ic) + 1;
	return sysctl_lookup(SYSCTLFN_CALL(&node));
}

SYSCTL_SETUP(sysctl_kern_clockintr_setup, "kern.clockintr")
{
	static const struct {
		const char *name, *descr;
		size_t off;
	} fields[] = {
#define F(n, d)	{ #n, d, offsetof(struct clockintr_stat, cs_##n) }
		F(dispatched, "Time spent dispatching (ns)"),
		F(early, "Timer interrupts that found nothing due"),
		F(earliness, "Total earliness of those (ns)"),
		F(lateness, "Total lateness of dispatches that ran events (ns)"),
		F(prompt, "Timer interrupts that ran events"),
		F(run, "Events run"),
		F(spurious, "Timer interrupts with nothing queued"),
		F(kicks, "Kicks sent to other CPUs"),
#undef F
	};
	const struct sysctlnode *node;
	u_int i;

	if (sysctl_createv(clog, 0, NULL, &node, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "clockintr",
	    SYSCTL_DESCR("Clock interrupt queues"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL) != 0)
		return;
	sysctl_createv(clog, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "intrclock",
	    SYSCTL_DESCR("Timer driving the queues"),
	    sysctl_clockintr_intrclock, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRUCT, "stats",
	    SYSCTL_DESCR("struct clockintr_stat summed over CPUs"),
	    sysctl_clockintr_stat, 0, NULL, sizeof(struct clockintr_stat),
	    CTL_CREATE, CTL_EOL);
	for (i = 0; i < __arraycount(fields); i++) {
		sysctl_createv(clog, 0, &node, NULL, CTLFLAG_PERMANENT,
		    CTLTYPE_QUAD, fields[i].name,
		    SYSCTL_DESCR(fields[i].descr),
		    sysctl_clockintr_field, 0, (void *)fields[i].off, 0,
		    CTL_CREATE, CTL_EOL);
	}
}

/*
 * Advance *next in steps of period until it is past now; return the
 * number of steps.
 */
static uint64_t
nsec_advance(uint64_t *next, uint64_t period, uint64_t now)
{
	uint64_t elapsed;

	if (now < *next)
		return 0;

	if (now < *next + period) {
		*next += period;
		return 1;
	}

	elapsed = (now - *next) / period + 1;
	*next += period * elapsed;
	return elapsed;
}
