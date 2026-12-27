/*	$NetBSD: kern_runq.c,v 1.73 2026/03/15 04:19:11 yamt Exp $	*/

/*-
 * Copyright (c) 2019, 2020 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Andrew Doran.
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
 * Copyright (c) 2007, 2008 Mindaugas Rasiukevicius <rmind at NetBSD org>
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: kern_runq.c,v 1.73 2026/03/15 04:19:11 yamt Exp $");

#include "opt_dtrace.h"

#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/bitops.h>
#include <sys/cpu.h>
#include <sys/idle.h>
#include <sys/intr.h>
#include <sys/kmem.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/pset.h>
#include <sys/sched.h>
#include <sys/syscallargs.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/types.h>
#include <sys/evcnt.h>
#include <sys/atomic.h>

/*
 * Bits per map.
 */
#define	BITMAP_BITS	(32)
#define	BITMAP_SHIFT	(5)
#define	BITMAP_MSB	(0x80000000U)
#define	BITMAP_MASK	(BITMAP_BITS - 1)

const int	schedppq = 1;

static void	*sched_getrq(struct schedstate_percpu *, const pri_t);
static void	sched_sysctl_llc(void);
#ifdef MULTIPROCESSOR
static lwp_t *	sched_catchlwp(struct cpu_info *, int);

/* How far to go to catch an LWP. */
#define	CATCH_ALLPRI	0x1	/* look beyond the highest priority */
#define	CATCH_HOT	0x2	/* take one that ran just now, too */
#define	CATCH_LIMIT	32	/* and give up after so many */
#endif

static int	sched_sysctl_node;	/* number of kern.sched */

/*
 * Preemption control.
 */
#ifdef __HAVE_PREEMPTION
# ifdef DEBUG
int		sched_kpreempt_pri = 0;
# else
int		sched_kpreempt_pri = PRI_USER_RT;
# endif
#else
int		sched_kpreempt_pri = 1000;
#endif

/*
 * Migration and balancing.
 */
static u_int	cacheht_time;	/* Cache hotness time */
static u_int	min_catch;	/* Minimal LWP count for catching */
static u_int	skim_interval;	/* Rate limit for stealing LWPs */
#ifdef MULTIPROCESSOR
static u_int	wake_idle = 2;	/* Look for an idle CPU at wakeup */
static u_int	steal_near = 1;	/* Steal within the cache group at once */
static u_int	kick_idle = 1;	/* Tell an idle CPU if an LWP has to wait */
static u_int	spread_llc = 1;	/* Spread processes over cache groups */
static u_int	spread_mid = 1;	/* And over smaller caches inside of them */
#define	SPREAD_MS	20	/* For one that runs, see SchedSpread.tla */
static u_int	wake_pair = 1;	/* Two that wake each other share a cache */
#define	PAIR_WAKES	20	/* So many times per millisecond */
#define	PAIR_COUNT	10	/* Milliseconds at least to count them */
#define	PAIR_MS		50	/* They are a pair for so long after that */

static struct evcnt	sched_ev_placed = EVCNT_INITIALIZER(EVCNT_TYPE_MISC,
    NULL, "sched spread", "placed");
static struct evcnt	sched_ev_spread = EVCNT_INITIALIZER(EVCNT_TYPE_MISC,
    NULL, "sched spread", "moved while running");
EVCNT_ATTACH_STATIC(sched_ev_placed);
EVCNT_ATTACH_STATIC(sched_ev_spread);
static struct evcnt	sched_ev_pair = EVCNT_INITIALIZER(EVCNT_TYPE_MISC,
    NULL, "sched pair", "brought together");
EVCNT_ATTACH_STATIC(sched_ev_pair);
static u_int	fast_core;	/* Look for the fastest idle core */
static u_int	fast_llc = 1;	/* What fast cores are worth in cache */
#endif

#ifdef KDTRACE_HOOKS
struct lwp *curthread;
#endif

void
runq_init(void)
{

	/* Pulling from remote packages, LWP must not have run for 10ms. */
	cacheht_time = 10;

	/* Minimal count of LWPs for catching */
	min_catch = 1;

	/* Steal from other CPUs at most every 10ms. */
	skim_interval = 10;

	sched_sysctl_llc();
}

void
sched_cpuattach(struct cpu_info *ci)
{
	struct schedstate_percpu *spc;
	size_t size;
	void *p;
	u_int i;

	spc = &ci->ci_schedstate;
	spc->spc_nextpkg = ci;

	if (spc->spc_lwplock == NULL) {
		spc->spc_lwplock = mutex_obj_alloc(MUTEX_DEFAULT, IPL_SCHED);
	}
	if (ci == lwp0.l_cpu) {
		/* Initialize the scheduler structure of the primary LWP */
		lwp0.l_mutex = spc->spc_lwplock;
	}
	if (spc->spc_mutex != NULL) {
		/* Already initialized. */
		return;
	}

	/* Allocate the run queue */
	size = roundup2(sizeof(spc->spc_queue[0]) * PRI_COUNT, coherency_unit) +
	    coherency_unit;
	p = kmem_alloc(size, KM_SLEEP);
	spc->spc_queue = (void *)roundup2((uintptr_t)p, coherency_unit);

	/* Initialize run queues */
	spc->spc_mutex = mutex_obj_alloc(MUTEX_DEFAULT, IPL_SCHED);
	for (i = 0; i < PRI_COUNT; i++)
		TAILQ_INIT(&spc->spc_queue[i]);
}

/*
 * Control of the runqueue.
 */
static inline void *
sched_getrq(struct schedstate_percpu *spc, const pri_t prio)
{

	KASSERT(prio < PRI_COUNT);
	return &spc->spc_queue[prio];
}

/*
 * The CPU goes idle, or is about to stop being idle.  SPCF_IDLE says so to
 * who looks at one CPU, and the CPU's bit in its cache group's llc_idle to
 * who looks for an idle one.  The two are the same whenever spc_mutex is
 * free.  Reading them without the lock gives a hint.
 */
void
sched_setidle(struct cpu_info *ci)
{
	struct schedstate_percpu *spc = &ci->ci_schedstate;

	KASSERT(mutex_owned(spc->spc_mutex));

	if (SPC_FLAGS(spc) & SPCF_IDLE)
		return;
	atomic_or_uint(&spc->spc_flags, SPCF_IDLE);
#ifdef MULTIPROCESSOR
	/* NULL early on, when there is but one CPU. */
	if (__predict_true(ci->ci_llc != NULL)) {
		atomic_or_32(&ci->ci_llc->llc_idle[
		    CPU_LLC_WORD(ci->ci_llc_slot)],
		    CPU_LLC_BIT(ci->ci_llc_slot));
	}
#endif
}

/*
 * Other CPUs change other flags without spc_mutex, so SPCF_IDLE is cleared
 * atomically, or the store could undo one of them.  Only this lock's
 * holders set it, so a CPU found busy needs no locked instruction.
 */
void
sched_clearidle(struct cpu_info *ci)
{
	struct schedstate_percpu *spc = &ci->ci_schedstate;

	KASSERT(mutex_owned(spc->spc_mutex));

	if ((SPC_FLAGS(spc) & SPCF_IDLE) == 0)
		return;
	atomic_and_uint(&spc->spc_flags, ~SPCF_IDLE);
#ifdef MULTIPROCESSOR
	if (__predict_true(ci->ci_llc != NULL)) {
		atomic_and_32(&ci->ci_llc->llc_idle[
		    CPU_LLC_WORD(ci->ci_llc_slot)],
		    ~CPU_LLC_BIT(ci->ci_llc_slot));
	}
#endif
}

/*
 * Put an LWP onto a run queue.  The LWP must be locked by spc_mutex for
 * l_cpu.
 */
void
sched_enqueue(struct lwp *l)
{
	struct schedstate_percpu *spc;
	TAILQ_HEAD(, lwp) *q_head;
	const pri_t eprio = lwp_eprio(l);
	struct cpu_info *ci;

	ci = l->l_cpu;
	spc = &ci->ci_schedstate;
	KASSERT(lwp_locked(l, l->l_cpu->ci_schedstate.spc_mutex));

	/* Enqueue the thread */
	q_head = sched_getrq(spc, eprio);
	if (TAILQ_EMPTY(q_head)) {
		u_int i;
		uint32_t q;

		/* Mark bit */
		i = eprio >> BITMAP_SHIFT;
		q = BITMAP_MSB >> (eprio & BITMAP_MASK);
		KASSERT((spc->spc_bitmap[i] & q) == 0);
		spc->spc_bitmap[i] |= q;
	}

	/*
	 * Determine run queue position according to POSIX.  XXX Explicitly
	 * lowering a thread's priority with pthread_setschedparam() is not
	 * handled.
	 */
	if ((l->l_pflag & LP_PREEMPTING) != 0) {
		switch (l->l_class) {
		case SCHED_OTHER:
			TAILQ_INSERT_TAIL(q_head, l, l_runq);
			break;
		case SCHED_FIFO:
			TAILQ_INSERT_HEAD(q_head, l, l_runq);
			break;
		case SCHED_RR:
			if (getticks() - l->l_rticks >= sched_rrticks) {
				TAILQ_INSERT_TAIL(q_head, l, l_runq);
			} else {
				TAILQ_INSERT_HEAD(q_head, l, l_runq);
			}
			break;
		default:
			panic("sched_enqueue: LWP %p has class %d\n",
			    l, l->l_class);
		}
	} else {
		TAILQ_INSERT_TAIL(q_head, l, l_runq);
	}
	sched_clearidle(ci);
	spc->spc_count++;
	if ((l->l_pflag & LP_BOUND) == 0) {
		atomic_store_relaxed(&spc->spc_mcount,
		    atomic_load_relaxed(&spc->spc_mcount) + 1);
	}

	/*
	 * Update the value of highest priority in the runqueue,
	 * if priority of this thread is higher.
	 */
	if (eprio > spc->spc_maxpriority)
		spc->spc_maxpriority = eprio;

	sched_newts(l);
}

/*
 * Remove an LWP from the run queue it's on.  The LWP must be in state
 * LSRUN.  A migration that is under way (spc_migrating) stays so: after a
 * change of priority the LWP goes back on the same queue.
 */
void
sched_dequeue(struct lwp *l)
{
	TAILQ_HEAD(, lwp) *q_head;
	struct schedstate_percpu *spc;
	const pri_t eprio = lwp_eprio(l);

	spc = &l->l_cpu->ci_schedstate;

	KASSERT(lwp_locked(l, spc->spc_mutex));
	KASSERT(eprio <= spc->spc_maxpriority);
	KASSERT(spc->spc_bitmap[eprio >> BITMAP_SHIFT] != 0);
	KASSERT(spc->spc_count > 0);

	spc->spc_count--;
	if ((l->l_pflag & LP_BOUND) == 0) {
		atomic_store_relaxed(&spc->spc_mcount,
		    atomic_load_relaxed(&spc->spc_mcount) - 1);
	}

	q_head = sched_getrq(spc, eprio);
	TAILQ_REMOVE(q_head, l, l_runq);
	if (TAILQ_EMPTY(q_head)) {
		u_int i;
		uint32_t q;

		/* Unmark bit */
		i = eprio >> BITMAP_SHIFT;
		q = BITMAP_MSB >> (eprio & BITMAP_MASK);
		KASSERT((spc->spc_bitmap[i] & q) != 0);
		spc->spc_bitmap[i] &= ~q;

		/*
		 * Update the value of highest priority in the runqueue, in a
		 * case it was a last thread in the queue of highest priority.
		 */
		if (eprio != spc->spc_maxpriority)
			return;

		do {
			if (spc->spc_bitmap[i] != 0) {
				q = ffs(spc->spc_bitmap[i]);
				spc->spc_maxpriority =
				    (i << BITMAP_SHIFT) + (BITMAP_BITS - q);
				return;
			}
		} while (i--);

		/* If not found - set the lowest value */
		spc->spc_maxpriority = 0;
	}
}

/*
 * Cause a preemption on the given CPU, if the priority "pri" is higher
 * priority than the running LWP.  If "unlock" is specified, and ideally it
 * will be for concurrency reasons, spc_mutex will be dropped before return.
 */
void
sched_resched_cpu(struct cpu_info *ci, pri_t pri, bool unlock)
{
	struct schedstate_percpu *spc;
	u_int o, n, f;
	lwp_t *l;

	spc = &ci->ci_schedstate;

	KASSERT(mutex_owned(spc->spc_mutex));

	/*
	 * If the priority level we're evaluating wouldn't cause a new LWP
	 * to be run on the CPU, then we have nothing to do.
	 */
	if (pri <= spc->spc_curpriority || !mp_online) {
		if (__predict_true(unlock)) {
			spc_unlock(ci);
		}
		return;
	}

	/*
	 * Figure out what kind of preemption we should do.
	 */	
	l = ci->ci_onproc;
	if ((atomic_load_relaxed(&l->l_flag) & LW_IDLE) != 0) {
		f = RESCHED_IDLE | RESCHED_UPREEMPT;
	} else if (pri >= sched_kpreempt_pri && (l->l_pflag & LP_INTR) == 0) {
		/* We can't currently preempt softints - should be able to. */
#ifdef __HAVE_PREEMPTION
		f = RESCHED_KPREEMPT;
#else
		/* Leave door open for test: set kpreempt_pri with sysctl. */
		f = RESCHED_UPREEMPT;
#endif
		/*
		 * l_dopreempt must be set with the CPU locked to sync with
		 * mi_switch().  It must also be set with an atomic to sync
		 * with kpreempt().
		 */
		atomic_or_uint(&l->l_dopreempt, DOPREEMPT_ACTIVE);
	} else {
		f = RESCHED_UPREEMPT;
	}
	if (ci != curcpu()) {
		f |= RESCHED_REMOTE;
	}

	/*
	 * Things can start as soon as ci_want_resched is touched: x86 has
	 * an instruction that monitors the memory cell it's in.  Drop the
	 * schedstate lock in advance, otherwise the remote CPU can awaken
	 * and immediately block on the lock.
	 */
	if (__predict_true(unlock)) {
		spc_unlock(ci);
	}

	/*
	 * The caller almost always has a second scheduler lock held: either
	 * the running LWP lock (spc_lwplock), or a sleep queue lock.  That
	 * keeps preemption disabled, which among other things ensures all
	 * LWPs involved won't be freed while we're here (see lwp_dtor()).
	 */
 	KASSERT(kpreempt_disabled());

	for (o = 0;; o = n) {
		n = atomic_cas_uint(&ci->ci_want_resched, o, o | f);
		if (__predict_true(o == n)) {
			/*
			 * We're the first to set a resched on the CPU.  Try
			 * to avoid causing a needless trip through trap()
			 * to handle an AST fault, if it's known the LWP
			 * will either block or go through userret() soon.
			 */
			if (l != curlwp || cpu_intr_p()) {
				cpu_need_resched(ci, l, f);
			}
			break;
		}
		if (__predict_true(
		    (n & (RESCHED_KPREEMPT|RESCHED_UPREEMPT)) >=
		    (f & (RESCHED_KPREEMPT|RESCHED_UPREEMPT)))) {
			/* Already in progress, nothing to do. */
			break;
		}
	}
}

/*
 * Cause a preemption on the given CPU, if the priority of LWP "l" in state
 * LSRUN, is higher priority than the running LWP.  If "unlock" is
 * specified, and ideally it will be for concurrency reasons, spc_mutex will
 * be dropped before return.
 */
void
sched_resched_lwp(struct lwp *l, bool unlock)
{
	struct cpu_info *ci = l->l_cpu;

	KASSERT(lwp_locked(l, ci->ci_schedstate.spc_mutex));
	KASSERT(l->l_stat == LSRUN);

	sched_resched_cpu(ci, lwp_eprio(l), unlock);
}

/*
 * Migration and balancing.
 */

#ifdef MULTIPROCESSOR

/*
 * Estimate if LWP is cache-hot.
 */
static inline bool
lwp_cache_hot(const struct lwp *l)
{

	/* Leave new LWPs in peace, determination has already been made. */
	if (l->l_stat == LSIDL)
		return true;

	if (__predict_false(l->l_slptime != 0 || l->l_rticks == 0))
		return false;

	return (getticks() - l->l_rticks < mstohz(cacheht_time));
}

/*
 * Check if LWP can migrate to the chosen CPU.
 */
static inline bool
sched_migratable(const struct lwp *l, struct cpu_info *ci)
{
	const struct schedstate_percpu *spc = &ci->ci_schedstate;
	KASSERT(lwp_locked(__UNCONST(l), NULL));

	/* Is CPU offline? */
	if (__predict_false(SPC_FLAGS(spc) & SPCF_OFFLINE))
		return false;

	/* Is affinity set? */
	if (__predict_false(l->l_affinity))
		return kcpuset_isset(l->l_affinity, cpu_index(ci));

	/* Is there a processor-set? */
	return (spc->spc_psid == l->l_psid);
}

/*
 * May LWP "l", or if NULL one that is in no processor set, run on a CPU?
 */
static inline bool
sched_idle_usable(const struct lwp *l, struct cpu_info *ci)
{

	return l != NULL ? sched_migratable(l, ci) :
	    ci->ci_schedstate.spc_psid == PS_NONE &&
	    !cpu_is_type(ci, SPCF_OFFLINE);
}

/*
 * sched_llc_idlecpu() by the speed of the cores: the CPU and then the core
 * at "start", if that is a slot, and after it the others, the fastest first.
 */
static struct cpu_info *
sched_llc_fastcpu(const struct lwp *l, const struct cpu_llc *llc,
    const struct cpu_llc_order *lo, u_int start, bool core)
{
	struct cpu_info *ci;
	uint32_t idle;
	u_int i, slot;

	if (!core && start < llc->llc_nslot &&
	    (atomic_load_relaxed(&llc->llc_idle[CPU_LLC_WORD(start)]) &
	    CPU_LLC_BIT(start)) != 0 &&
	    sched_idle_usable(l, llc->llc_cpu[start]))
		return llc->llc_cpu[start];

	for (i = 0; i <= lo->lo_ncore; i++) {
		slot = i == 0 ? start : lo->lo_slot[i - 1];
		if (slot >= llc->llc_nslot)
			continue;
		idle = atomic_load_relaxed(&llc->llc_idle[
		    CPU_LLC_WORD(slot)]) & llc->llc_core[slot];
		if (core && idle != llc->llc_core[slot])
			continue;
		for (; idle != 0; idle &= idle - 1) {
			ci = llc->llc_cpu[rounddown2(slot, CPU_LLC_BITS) +
			    ffs32(idle) - 1];
			if ((!core || cpu_is_1stclass(ci)) &&
			    sched_idle_usable(l, ci))
				return ci;
		}
	}
	return NULL;
}

/*
 * Take the fastest idle core of a group from now on.
 */
void
sched_prefer_fast(void)
{

	atomic_store_relaxed(&fast_core, 1);
}

/*
 * Find an idle CPU in a cache group that LWP "l", or if NULL one that is
 * in no processor set, may run on: if "core" a first class CPU whose whole
 * core is idle, else any.  Start with "ci" if it is in the group, and go on
 * from there, so that not everybody takes the same one, or with the fastest
 * core if they differ.
 *
 * What the map says may be out of date when the caller gets there.  Then
 * the LWP waits behind another, as it would have if none had been idle.
 */
static struct cpu_info *
sched_llc_anycpu(const struct lwp *l, const struct cpu_llc *llc,
    const struct cpu_info *ci, bool core)
{
	const u_int nword = howmany(llc->llc_nslot, CPU_LLC_BITS);
	const struct cpu_llc_order *lo;
	struct cpu_info *tci;
	uint32_t idle, left;
	u_int i, slot, start, w;

	start = ci->ci_llc_slot;
	if (atomic_load_relaxed(&fast_core) != 0 &&
	    (lo = atomic_load_consume(&llc->llc_order)) != NULL) {
		return sched_llc_fastcpu(l, llc, lo,
		    ci->ci_llc == llc ? start : llc->llc_nslot, core);
	}

	if (ci->ci_llc == llc && core) {
		/* From the first CPU of the core on. */
		start = rounddown2(start, CPU_LLC_BITS) +
		    ffs32(llc->llc_core[start]) - 1;
	} else if (start >= llc->llc_nslot)
		start = 0;
	w = CPU_LLC_WORD(start);

	/* The first word comes twice: from "start" on, and up to there. */
	for (i = 0; i <= nword; i++) {
		idle = atomic_load_relaxed(&llc->llc_idle[w]);
		if (i == 0)
			left = idle & ~(CPU_LLC_BIT(start) - 1);
		else if (i == nword)
			left = idle & (CPU_LLC_BIT(start) - 1);
		else
			left = idle;
		for (; left != 0; left &= left - 1) {
			slot = w * CPU_LLC_BITS + ffs32(left) - 1;
			tci = llc->llc_cpu[slot];
			if (core && (!cpu_is_1stclass(tci) ||
			    (llc->llc_core[slot] & ~idle) != 0))
				continue;
			if (sched_idle_usable(l, tci))
				return tci;
		}
		if (++w == nword)
			w = 0;
	}
	return NULL;
}

/*
 * Was "l" one of two threads that wake each other often, a moment ago?
 */
static inline bool
sched_paired(const struct lwp *l)
{

	return (u_int)getticks() - atomic_load_relaxed(&l->l_pairtick) <=
	    (u_int)MAX(mstohz(PAIR_MS), 2);
}

/*
 * Some cores of a cache group share a smaller cache as well.  Two programs
 * that run on such cores slow each other down, while the next such cache may
 * be unused.  So if "ci" has more busy neighbours than another core that is
 * like it and idle, return that one, else "ci".  See SchedSpread.tla.
 */
static struct cpu_info *
sched_llc_spread(const struct lwp *l, const struct cpu_llc *llc,
    struct cpu_info *ci)
{
	const u_int nword = howmany(llc->llc_nslot, CPU_LLC_BITS);
	const u_int start = ci->ci_llc_slot;
	struct cpu_info *tci, *best = ci;
	uint32_t idle, left, map, mid;
	u_int i, w, n, least, slot, own;

	/* It leaves the CPU that it runs on. */
	own = l == curlwp && l->l_cpu->ci_llc == llc ?
	    l->l_cpu->ci_llc_slot : llc->llc_nslot;

	w = CPU_LLC_WORD(start);
	idle = atomic_load_relaxed(&llc->llc_idle[w]);
	if (own < llc->llc_nslot && w == CPU_LLC_WORD(own))
		idle |= CPU_LLC_BIT(own);
	least = popcount32(llc->llc_mid[start] & ~llc->llc_core[start] & ~idle);

	/* The first word comes twice: from "start" on, and up to there. */
	for (i = 0; i <= nword && least != 0; i++) {
		idle = atomic_load_relaxed(&llc->llc_idle[w]);
		if (i == 0)
			left = idle & ~(CPU_LLC_BIT(start) - 1);
		else if (i == nword)
			left = idle & (CPU_LLC_BIT(start) - 1);
		else
			left = idle;
		if (own < llc->llc_nslot && w == CPU_LLC_WORD(own))
			idle |= CPU_LLC_BIT(own);
		for (; left != 0; left &= ~mid) {
			slot = w * CPU_LLC_BITS + ffs32(left) - 1;
			mid = llc->llc_mid[slot];
			n = popcount32(mid & ~idle);
			if (n >= least)
				continue;
			for (map = left & mid; map != 0; map &= map - 1) {
				slot = w * CPU_LLC_BITS + ffs32(map) - 1;
				tci = llc->llc_cpu[slot];
				if (cpu_is_1stclass(tci) &&
				    (llc->llc_core[slot] & ~idle) == 0 &&
				    atomic_load_relaxed(&llc->llc_like[slot]) ==
				    atomic_load_relaxed(
				    &llc->llc_like[start]) &&
				    sched_idle_usable(l, tci)) {
					best = tci;
					least = n;
					break;
				}
			}
		}
		if (++w == nword)
			w = 0;
	}
	return best;
}

/*
 * The same as sched_llc_anycpu(), but of cores that are alike one with few
 * busy neighbours.  Its own core comes first all the same: that has its data.
 */
static struct cpu_info *
sched_llc_idlecpu(const struct lwp *l, const struct cpu_llc *llc,
    const struct cpu_info *ci, bool core)
{
	struct cpu_info *tci, *best;

	tci = sched_llc_anycpu(l, llc, ci, core);
	if (tci == NULL || !core || llc->llc_mid == NULL ||
	    atomic_load_relaxed(&spread_mid) == 0 ||
	    (ci->ci_llc == llc &&
	    CPU_LLC_WORD(ci->ci_llc_slot) == CPU_LLC_WORD(tci->ci_llc_slot) &&
	    (llc->llc_core[ci->ci_llc_slot] &
	    CPU_LLC_BIT(tci->ci_llc_slot)) != 0))
		return tci;
	best = sched_llc_spread(l, llc, tci);
	if (best != tci)
		sched_ev_placed.ev_count++;
	return best;
}

/*
 * Two threads that wake each other all the time, as the ends of a pipe do,
 * hand over data each time.  That is about twice as fast if they share a
 * cache, and matters more than a cache of their own if it happens often.
 *
 * Thread "lid" wakes "l".  Count who does that: the one that did it more often
 * than all others together is left at the end of the time.  Returns true if
 * the two are a pair.
 */
static bool
sched_pair_count(struct lwp *l, lwpid_t lid)
{
	const u_int now = (u_int)getticks();
	u_int n;

	KASSERT(lwp_locked(l, NULL));

	/* A tick may be so short that a few wakeups would do. */
	if ((n = now - l->l_waketick) >= (u_int)MAX(mstohz(PAIR_COUNT), 1)) {
		if (n <= (u_int)hz &&
		    l->l_wakes >= PAIR_WAKES * MAX(hztoms(n), 1))
			atomic_store_relaxed(&l->l_pairtick, now);
		l->l_waketick = now;
		l->l_wakes = 0;
	}
	if (l->l_wakes == 0)
		l->l_waker = lid;
	if (l->l_waker != lid) {
		l->l_wakes--;
		return false;
	}
	l->l_wakes++;
	return sched_paired(l);
}

/*
 * The same for "l" that curlwp is about to wake.  Wakeups by interrupts don't
 * count.
 */
static bool
sched_pair(struct lwp *l)
{
	struct lwp * const w = curlwp;
	const u_int now = (u_int)getticks();

	if (cpu_intr_p() || (w->l_pflag & LP_INTR) != 0 ||
	    (w->l_flag & LW_IDLE) != 0 || !sched_pair_count(l, w->l_lid))
		return false;
	/* The other one may never be woken itself, but is to stay, too. */
	if (atomic_load_relaxed(&w->l_pairtick) != now)
		atomic_store_relaxed(&w->l_pairtick, now);
	return true;
}

/*
 * An idle core for LWP "l", which last ran on "ci", that shares a smaller
 * cache with curlwp that wakes it, if they are a pair.  Its own comes first.
 * NULL if there is none, or if it is a matter of the usual rules.
 *
 * One thread may wake many, and there may be no room for all.  So each moves
 * only once in a while, else they would take each other's cores for ever.
 *
 * They stay in their last level cache: which one is right depends on more
 * than on who wakes whom.
 */
static struct cpu_info *
sched_paircpu(struct lwp *l, struct cpu_info *ci)
{
	struct cpu_info * const wci = curcpu();
	const struct cpu_llc * const llc = wci->ci_llc;
	struct cpu_info *tci;
	uint32_t idle, map;
	u_int slot, now;

	if (llc == NULL || llc->llc_mid == NULL || llc != ci->ci_llc ||
	    atomic_load_relaxed(&wake_pair) == 0 || !sched_pair(l) ||
	    (wci->ci_is_slow && !ci->ci_is_slow))
		return NULL;

	slot = wci->ci_llc_slot;
	idle = atomic_load_relaxed(&llc->llc_idle[CPU_LLC_WORD(slot)]);
	map = llc->llc_mid[slot] & idle;
	if (CPU_LLC_WORD(ci->ci_llc_slot) == CPU_LLC_WORD(slot) &&
	    (map & CPU_LLC_BIT(ci->ci_llc_slot)) != 0 &&
	    cpu_is_1stclass(ci) &&
	    (llc->llc_core[ci->ci_llc_slot] & ~idle) == 0 &&
	    sched_idle_usable(l, ci))
		return ci;

	now = (u_int)getticks();
	if (now - l->l_pairmove < (u_int)MAX(mstohz(PAIR_MS), 2))
		return NULL;
	for (; map != 0; map &= map - 1) {
		slot = CPU_LLC_WORD(slot) * CPU_LLC_BITS + ffs32(map) - 1;
		tci = llc->llc_cpu[slot];
		if (cpu_is_1stclass(tci) &&
		    (llc->llc_core[slot] & ~idle) == 0 &&
		    sched_idle_usable(l, tci)) {
			l->l_pairmove = now;
			sched_ev_pair.ev_count++;
			return tci;
		}
	}
	return NULL;
}

/*
 * Thread "lid" had something for curlwp, or the other way around, and the one
 * that needed it was waiting for that without going to sleep.  It counts like
 * a wakeup: else those that are close enough to do so would be no pair, and
 * be sent to different caches.  Each of the two calls this.
 */
void
sched_handover(lwpid_t lid)
{
	struct lwp * const l = curlwp;
	const struct cpu_llc * const llc = l->l_cpu->ci_llc;

	if (llc == NULL || llc->llc_mid == NULL ||
	    atomic_load_relaxed(&wake_pair) == 0)
		return;
	lwp_lock(l);
	(void)sched_pair_count(l, lid);
	lwp_unlock(l);
}

/*
 * May curlwp wait for a moment for something that is to come from a thread on
 * "ci", and not sleep?  Only while nothing else is to run here, and if they
 * share the smallest cache that cores share: a thread that sleeps can be
 * brought there when it is woken.
 */
bool
sched_worth_waiting(const struct cpu_info *ci)
{
	const struct cpu_info * const own = curlwp->l_cpu;
	const struct cpu_llc * const llc = own->ci_llc;

	if (ci == NULL || ci == own || llc == NULL || ci->ci_llc != llc ||
	    atomic_load_relaxed(&own->ci_schedstate.spc_count) != 0 ||
	    preempt_needed())
		return false;
	return llc->llc_mid == NULL ||
	    atomic_load_relaxed(&wake_pair) == 0 ||
	    (CPU_LLC_WORD(own->ci_llc_slot) == CPU_LLC_WORD(ci->ci_llc_slot) &&
	    (llc->llc_mid[own->ci_llc_slot] &
	    CPU_LLC_BIT(ci->ci_llc_slot)) != 0);
}

/*
 * The programs next to one that runs for long may come and go.  So at the end
 * of its time slice it goes to a core with fewer busy neighbours, if there is
 * one.  Of those with the same last level cache only one does it at a time:
 * all would see the same, and leave together.  The next one has to wait until
 * that one has surely arrived.  Returns NULL if it is to stay.
 */
static struct cpu_info *
sched_spread_running(const struct lwp *l, struct cpu_info *ci)
{
	struct cpu_llc * const llc = ci->ci_llc;
	struct cpu_info *tci;
	u_int now, last;

	if (llc == NULL || llc->llc_mid == NULL ||
	    (l->l_pflag & LP_BOUND) != 0 ||
	    atomic_load_relaxed(&spread_mid) == 0 ||
	    atomic_load_relaxed(&wake_idle) == 0 || sched_paired(l) ||
	    sched_llc_spread(l, llc, ci) == ci)
		return NULL;

	now = (u_int)getticks();
	last = atomic_load_relaxed(&llc->llc_moved);
	if (now - last < (u_int)MAX(mstohz(SPREAD_MS), 2) ||
	    atomic_cas_uint(&llc->llc_moved, last, now) != last)
		return NULL;

	/* What it saw may have been before the last one arrived. */
	tci = sched_llc_spread(l, llc, ci);
	if (tci == ci)
		return NULL;
	sched_ev_spread.ev_count++;
	return tci;
}

/*
 * The cache group where LWP "l" should run: that of its program, if it has
 * one (see sched_home.c), or the one of "ci", where it last ran.
 */
static inline const struct cpu_llc *
sched_home(const struct lwp *l, const struct cpu_info *ci)
{
	const struct cpu_llc *home;

	if (l != NULL &&
	    (home = atomic_load_consume(&l->l_proc->p_home)) != NULL)
		return home;
	return ci->ci_llc;
}

/*
 * The same as sched_llc_idlecpu() in all groups but "near", the closest
 * first.
 */
static struct cpu_info *
sched_far_idlecpu(const struct lwp *l, const struct cpu_llc *near,
    const struct cpu_info *ci, bool core)
{
	const struct cpu_llc *llc;
	struct cpu_info *tci;

	for (llc = near->llc_next; llc != near; llc = llc->llc_next) {
		tci = sched_llc_idlecpu(l, llc, ci, core);
		if (tci != NULL)
			return tci;
	}
	return NULL;
}

/*
 * Find an idle core for LWP "l", which last ran on "ci": that one, or one
 * with the same last level cache, or if "far" any.  If its program has a
 * home, that takes the place of the group it ran in.
 */
static struct cpu_info *
sched_idlecore(const struct lwp *l, const struct cpu_info *ci, bool far)
{
	const struct cpu_llc *near = sched_home(l, ci);
	struct cpu_info *tci;

	tci = sched_llc_idlecpu(l, near, ci, true);
	if (tci == NULL && far)
		tci = sched_far_idlecpu(l, near, ci, true);
	return tci;
}

/*
 * Find an idle CPU for LWP "l", which last ran on "ci".  NULL if there is
 * none.  A core of its own is worth more than anything but, perhaps, the
 * data in the last level cache: "nearfirst" prefers sharing a core there
 * to an idle core elsewhere.
 */
static struct cpu_info *
sched_idlecpu(const struct lwp *l, struct cpu_info *ci, bool nearfirst)
{
	const struct cpu_llc *near;
	struct cpu_info *tci;

	if (__predict_false(ci->ci_llc == NULL))
		return NULL;

	/* Slow CPUs keep what they have while they are idle, as ever. */
	if (ci->ci_is_slow && cpu_is_type(ci, SPCF_IDLE) &&
	    sched_migratable(l, ci))
		return ci;

	if ((tci = sched_idlecore(l, ci, !nearfirst)) != NULL)
		return tci;
	near = sched_home(l, ci);
	tci = sched_llc_idlecpu(l, near, ci, false);
	if (tci != NULL)
		return tci;
	if (nearfirst && (tci = sched_far_idlecpu(l, near, ci, true)) != NULL)
		return tci;
	return sched_far_idlecpu(l, near, ci, false);
}

/*
 * Find an idle CPU for an LWP that starts out: a new one, or one that has
 * just executed a new program.  Threads of a process stay together, as
 * they are likely to share data: an idle core in the cache group of the
 * CPU that made them comes first.  Processes go where each busy CPU has the
 * largest share of the cache, this one included.  Groups with caches of one
 * size, or of an unknown size, just compare how many CPUs are busy.  Where
 * the fastest cores are, a cache counts as "fast_llc" times as large: most
 * programs with one thread gain more from the clock than from the cache.
 */
static struct cpu_info *
sched_spreadcpu(const struct lwp *l)
{
	struct cpu_info *ci = curcpu(), *tci;
	const struct cpu_llc *llc, *best = NULL;
	u_int i, n, users, kb, fast, bestusers = 1, bestkb = 0;

	if (__predict_false(ci->ci_llc == NULL))
		return NULL;

	if (l != curlwp && l->l_proc == curproc &&
	    (tci = sched_idlecore(l, ci, false)) != NULL)
		return tci;

	/* It executes a program whose home is known. */
	if (l == curlwp &&
	    (llc = atomic_load_consume(&l->l_proc->p_home)) != NULL &&
	    (tci = sched_llc_idlecpu(l, llc, ci, true)) != NULL)
		return tci;

	fast = MAX(sched_home_weight(l->l_proc,
	    atomic_load_relaxed(&fast_llc)), 1);
	/* If in doubt the group we are in. */
	llc = ci->ci_llc;
	do {
		n = 0;
		for (i = 0; i < howmany(llc->llc_nslot, CPU_LLC_BITS); i++)
			n += popcount32(atomic_load_relaxed(&llc->llc_idle[i]));
		if (n == 0)
			continue;
		/* Idle CPUs that are offline or about to go make n too big. */
		users = llc->llc_ncpu - MIN(n, llc->llc_ncpu) + 1;
		/* It is one of the busy ones itself, if it runs here. */
		if (l == curlwp && llc == ci->ci_llc && users > 1)
			users--;
		kb = MAX(llc->llc_kb, 1);
		if (atomic_load_relaxed(&llc->llc_fast))
			kb *= fast;
		if (best == NULL ||
		    (uint64_t)kb * bestusers > (uint64_t)bestkb * users) {
			bestusers = users;
			bestkb = kb;
			best = llc;
		}
	} while ((llc = llc->llc_next) != ci->ci_llc);

	if (best != NULL &&
	    (tci = sched_llc_idlecpu(l, best, ci, true)) != NULL)
		return tci;
	return sched_idlecpu(l, ci, false);
}

/*
 * A small helper to do round robin through CPU packages.
 */
static struct cpu_info *
sched_nextpkg(void)
{
	struct schedstate_percpu *spc = &curcpu()->ci_schedstate;

	spc->spc_nextpkg = 
	    spc->spc_nextpkg->ci_sibling[CPUREL_PACKAGE1ST];

	return spc->spc_nextpkg;
}

/*
 * Find a CPU to run LWP "l".  Look for the CPU with the lowest priority
 * thread.  In case of equal priority, prefer first class CPUs, and amongst
 * the remainder choose the CPU with the fewest runqueue entries.
 *
 * Begin the search in the CPU package which "pivot" is a member of.
 */
static struct cpu_info * __noinline 
sched_bestcpu(struct lwp *l, struct cpu_info *pivot)
{
	struct cpu_info *bestci, *curci, *outer;
	struct schedstate_percpu *bestspc, *curspc;
	pri_t bestpri, curpri;

	/*
	 * If this fails (it shouldn't), run on the given CPU.  This also
	 * gives us a weak preference for "pivot" to begin with.
	 */
	bestci = pivot;
	bestspc = &bestci->ci_schedstate;
	if (sched_migratable(l, bestci)) {
		bestpri = MAX(atomic_load_relaxed(&bestspc->spc_curpriority),
		    atomic_load_relaxed(&bestspc->spc_maxpriority));
	} else {
		/* Invalidate the priority. */
		bestpri = PRI_COUNT;
	}

	/* In the outer loop scroll through all CPU packages. */
	pivot = pivot->ci_package1st;
	outer = pivot;
	do {
		/* In the inner loop scroll through all CPUs in package. */
		curci = outer;
		do {
			if (!sched_migratable(l, curci)) {
				continue;
			}

			curspc = &curci->ci_schedstate;

			/* If this CPU is idle and 1st class, we're done. */
			if (cpu_is_idle_1stclass(curci)) {
				return curci;
			}

			curpri = MAX(
			    atomic_load_relaxed(&curspc->spc_curpriority),
			    atomic_load_relaxed(&curspc->spc_maxpriority));

			if (curpri > bestpri) {
				continue;
			}
			if (curpri == bestpri) {
				/* Prefer first class CPUs over others. */
				if (cpu_is_better(bestci, curci)) {
				    	continue;
				}
				/*
				 * Pick the least busy CPU.  Make sure this is not
				 * <=, otherwise it defeats the above preference.
				 */
				if (atomic_load_relaxed(&bestspc->spc_count) <
				    atomic_load_relaxed(&curspc->spc_count)) {
					continue;
				}
			}

			bestpri = curpri;
			bestci = curci;
			bestspc = curspc;

		} while (curci = curci->ci_sibling[CPUREL_PACKAGE],
		    curci != outer);
	} while (outer = outer->ci_sibling[CPUREL_PACKAGE1ST],
	    outer != pivot);

	return bestci;
}

/*
 * True if curlwp, a child of vfork(), wakes its parent "l" in execve(): it
 * leaves this CPU at once, see sched_vforkexec(), so the parent goes on here.
 * If it went to an idle core instead, a shell would move on by a core with
 * each command, and start each on the one that was idle for the longest time.
 * Not if a real-time child may be unable to leave, nor if this isn't the CPU
 * of its core to go on with.
 */
static inline bool
sched_vforkback(const struct lwp *l)
{

	return l->l_vforkwaiting && l->l_cpu == curcpu() &&
	    cpu_is_1stclass(l->l_cpu) && (curlwp->l_pflag & LP_BOUND) == 0 &&
	    (curlwp->l_affinity == NULL || curlwp->l_class == SCHED_OTHER) &&
	    sched_migratable(l, l->l_cpu);
}

/*
 * Estimate the migration of LWP to the other CPU.
 * Take and return the CPU, if migration is needed.
 */
struct cpu_info *
sched_takecpu(struct lwp *l)
{
	struct schedstate_percpu *spc;
	struct cpu_info *ci, *curci, *tci;
	pri_t eprio;
	int flags;

	KASSERT(lwp_locked(l, NULL));

	/* If thread is strictly bound, do not estimate other CPUs */
	ci = l->l_cpu;
	if (l->l_pflag & LP_BOUND)
		return ci;

	spc = &ci->ci_schedstate;
	eprio = lwp_eprio(l);

	/*
	 * Handle new LWPs.  For vfork() with a timeshared child, make it
	 * run on the same CPU as the parent if no other LWPs in queue. 
	 * Otherwise scatter far and wide - try for an even distribution
	 * across all CPU packages and CPUs.
	 */
	if (l->l_stat == LSIDL) {
		if (curlwp->l_vforkwaiting && l->l_class == SCHED_OTHER) {
			if (sched_migratable(l, curlwp->l_cpu) && eprio >
			    atomic_load_relaxed(
			    &curlwp->l_cpu->ci_schedstate.spc_maxpriority)) {
				return curlwp->l_cpu;
			}
		} else {
			if (atomic_load_relaxed(&spread_llc) != 0 &&
			    (tci = sched_spreadcpu(l)) != NULL)
				return tci;
			return sched_bestcpu(l, sched_nextpkg());
		}
		flags = SPCF_IDLE;
	} else {
		const u_int how = atomic_load_relaxed(&wake_idle);

		if (sched_vforkback(l))
			return ci;
		if (how != 0 && (tci = sched_paircpu(l, ci)) != NULL)
			return tci;
		if (how != 0 &&
		    (tci = sched_idlecpu(l, ci, how == 1)) != NULL)
			return tci;
		flags = SPCF_IDLE | SPCF_1STCLASS;
	}

	/*
	 * Try to send the LWP back to the first CPU in the same core if
	 * idle.  This keeps LWPs clustered in the run queues of 1st class
	 * CPUs.  This implies stickiness.  If we didn't find a home for
	 * a vfork() child above, try to use any SMT sibling to help out.
	 */
	tci = ci;
	do {
		if (cpu_is_type(tci, flags) && sched_migratable(l, tci)) {
			return tci;
		}
		tci = tci->ci_sibling[CPUREL_CORE];
	} while (tci != ci);

	/*
	 * Otherwise the LWP is "sticky", i.e.  generally preferring to stay
	 * on the same CPU.
	 */
	if (sched_migratable(l, ci) &&
	    (eprio > atomic_load_relaxed(&spc->spc_curpriority) ||
	    (lwp_cache_hot(l) && l->l_class == SCHED_OTHER))) {
		return ci;
	}

	/*
	 * If the current CPU core is idle, run there and avoid the
	 * expensive scan of CPUs below.
	 */
	curci = curcpu();
	tci = curci;
	do {
		if (cpu_is_type(tci, flags) && sched_migratable(l, tci)) {
			return tci;
		}
		tci = tci->ci_sibling[CPUREL_CORE];
	} while (tci != curci);

	/*
	 * Didn't find a new home above - happens infrequently.  Start the
	 * search in last CPU package that the LWP ran in, but expand to
	 * include the whole system if needed.
	 */
	return sched_bestcpu(l, l->l_cpu);
}

/*
 * The highest priority below "pri" with LWPs in the queue, or -1.
 */
static int
sched_lowerpri(const struct schedstate_percpu *spc, pri_t pri)
{
	int i = pri >> BITMAP_SHIFT;
	const uint32_t q = BITMAP_MSB >> (pri & BITMAP_MASK);
	uint32_t map;

	/* The higher the priority, the lower the bit. */
	map = spc->spc_bitmap[i] & ~(q | (q - 1));
	for (;;) {
		if (map != 0)
			return (i << BITMAP_SHIFT) + BITMAP_BITS - ffs32(map);
		if (--i < 0)
			return -1;
		map = spc->spc_bitmap[i];
	}
}

/*
 * Is the only LWP in the CPU's queue one that it is about to run?
 */
static inline bool
sched_waking(const struct schedstate_percpu *spc)
{

	return atomic_load_relaxed(&spc->spc_curpriority) == PRI_IDLE &&
	    atomic_load_relaxed(&spc->spc_count) == 1;
}

/*
 * Tries to catch an LWP from the runqueue of other CPU.
 */
static struct lwp *
sched_catchlwp(struct cpu_info *ci, int how)
{
	struct cpu_info *curci = curcpu();
	struct schedstate_percpu *spc, *curspc;
	TAILQ_HEAD(, lwp) *q_head;
	struct lwp *l;
	u_int seen = 0;
	bool gentle;
	int pri;

	curspc = &curci->ci_schedstate;
	spc = &ci->ci_schedstate;

	/*
	 * Be more aggressive if this CPU is first class, and the other
	 * is not.
	 */
	gentle = (how & CATCH_HOT) == 0 && !cpu_is_better(curci, ci);

	if (atomic_load_relaxed(&spc->spc_mcount) < (gentle ? min_catch : 1) ||
	    curspc->spc_psid != spc->spc_psid) {
		spc_unlock(ci);
		return NULL;
	}
	if (how != 0 && sched_waking(spc)) {
		spc_unlock(ci);
		return NULL;
	}

	/* Take the highest priority thread */
	pri = spc->spc_maxpriority;
	q_head = sched_getrq(spc, pri);
	l = TAILQ_FIRST(q_head);

	for (;;) {
		/* Check the first and next result from the queue */
		if (l == NULL) {
			if ((how & CATCH_ALLPRI) == 0 ||
			    (pri = sched_lowerpri(spc, pri)) < 0)
				break;
			q_head = sched_getrq(spc, pri);
			l = TAILQ_FIRST(q_head);
			KASSERT(l != NULL);
		}
		if ((how & CATCH_ALLPRI) != 0 && ++seen > CATCH_LIMIT) {
			l = NULL;
			break;
		}
		KASSERTMSG(l->l_stat == LSRUN, "%s l %p (%s) l_stat %d",
		    ci->ci_data.cpu_name,
		    l, (l->l_name ? l->l_name : l->l_proc->p_comm), l->l_stat);

		/* Look for threads, whose are allowed to migrate */
		if ((l->l_pflag & LP_BOUND) ||
		    (gentle && lwp_cache_hot(l)) ||
		    !sched_migratable(l, curci)) {
			l = TAILQ_NEXT(l, l_runq);
			continue;
		}

		/*
		 * On its way to CPUs with another cache: the idle loop is
		 * about to send it there.
		 */
		if (spc->spc_migrating == l && l->l_target_cpu != NULL &&
		    l->l_target_cpu->ci_llc != curci->ci_llc) {
			l = TAILQ_NEXT(l, l_runq);
			continue;
		}

		/*
		 * A child of vfork() waits here for its parent to sleep,
		 * which it is about to.
		 */
		if (how != 0 && l->l_rticks == 0 &&
		    ci->ci_onproc->l_vforkwaiting) {
			l = TAILQ_NEXT(l, l_runq);
			continue;
		}

		/*
		 * Grab the thread, and move to the local run queue.  If it
		 * was to migrate, that is done with: this CPU will do.
		 */
		if (spc->spc_migrating == l)
			spc->spc_migrating = NULL;
		l->l_target_cpu = NULL;
		sched_dequeue(l);
		l->l_cpu = curci;
		lwp_unlock_to(l, curspc->spc_mutex);
		sched_enqueue(l);
		return l;
	}
	spc_unlock(ci);

	return l;
}

/*
 * Tell an idle CPU to look for an LWP to steal, wherever it finds one.
 * Nothing happens if it is idle no longer.
 *
 * SPCF_KICKED is set before the CPU can see ci_want_resched, for which it
 * takes one more turn of its idle loop.
 */
static void
sched_kick(struct cpu_info *ci)
{
	struct schedstate_percpu *spc = &ci->ci_schedstate;

	spc_lock(ci);
	if ((SPC_FLAGS(spc) & SPCF_IDLE) == 0) {
		spc_unlock(ci);
		return;
	}
	atomic_or_uint(&spc->spc_flags, SPCF_KICKED);
	sched_resched_cpu(ci, MAXPRI_KTHREAD, true);
	/* spc now unlocked */
}

/*
 * LWP "l" has just been set running and put on a run queue.  Preempt what
 * runs there if it has a lower priority; else "l" has to wait, so find an
 * idle CPU to come for it.  Unlocks the LWP.
 *
 * No idle CPU is missed: one that goes idle shows that in llc_idle first
 * and looks at the queues next, with membar_sync() in between, and here it
 * is the other way round.  See tests/models/kern/SchedKick.genmc.c.
 */
void
sched_resched_woken(struct lwp *l)
{
	struct cpu_info *ci = l->l_cpu, *tci = NULL;
	struct schedstate_percpu *spc = &ci->ci_schedstate;

	KASSERT(lwp_locked(l, spc->spc_mutex));
	KASSERT(l->l_stat == LSRUN);

	/*
	 * A new child of vfork() is to wait: until its parent, which is
	 * curlwp, sleeps.
	 */
	if (atomic_load_relaxed(&kick_idle) != 0 &&
	    (l->l_pflag & LP_BOUND) == 0 &&
	    (spc->spc_count > 1 || lwp_eprio(l) <= spc->spc_curpriority) &&
	    !(l->l_rticks == 0 && curlwp->l_vforkwaiting) &&
	    !sched_vforkback(l)) {
		membar_sync();
		tci = sched_idlecpu(l, ci,
		    atomic_load_relaxed(&wake_idle) == 1);
	}
	sched_resched_lwp(l, true);
	if (tci != NULL)
		sched_kick(tci);
}

/*
 * Called from hardclock() on a CPU that has LWPs waiting: idle CPUs may
 * have passed over one, because of its cached data, or because they are
 * far away and had looked just before.  It has waited long enough now.
 */
void
sched_kick_tick(struct cpu_info *ci)
{
	struct schedstate_percpu *spc = &ci->ci_schedstate;
	TAILQ_HEAD(, lwp) *q_head;
	struct cpu_info *tci;
	struct lwp *l;
	u_int seen = 0;
	pri_t pri;

	if (atomic_load_relaxed(&kick_idle) == 0 || ci->ci_llc == NULL ||
	    sched_waking(spc))
		return;

	/* Mostly there is none: see before taking the lock. */
	if (spc->spc_psid == PS_NONE &&
	    sched_llc_idlecpu(NULL, ci->ci_llc, ci, false) == NULL &&
	    sched_far_idlecpu(NULL, ci->ci_llc, ci, false) == NULL)
		return;

	tci = NULL;
	spc_lock(ci);
	for (pri = spc->spc_count != 0 ? spc->spc_maxpriority : -1;
	    pri >= 0; pri = sched_lowerpri(spc, pri)) {
		q_head = sched_getrq(spc, pri);
		TAILQ_FOREACH(l, q_head, l_runq) {
			if (++seen > CATCH_LIMIT)
				goto out;
			/* One that may not go must not hide the others. */
			if ((l->l_pflag & LP_BOUND) == 0 &&
			    (tci = sched_idlecpu(l, ci, false)) != NULL)
				goto out;
		}
	}
out:	spc_unlock(ci);
	if (tci != NULL)
		sched_kick(tci);
}

/*
 * The next idle core of a cache group, from number *next on, that an LWP
 * may run on.
 */
static struct cpu_info *
sched_llc_nextcore(const struct lwp *l, const struct cpu_llc *llc, u_int *next)
{
	const struct cpu_llc_order *lo;
	struct cpu_info *ci;
	uint32_t core, idle;
	u_int i, slot;

	/* It has nothing in the caches of any: begin with the fastest. */
	lo = atomic_load_consume(&llc->llc_order);
	while ((i = *next) < (lo != NULL ? lo->lo_ncore : llc->llc_nslot)) {
		(*next)++;
		slot = lo != NULL ? lo->lo_slot[i] : i;
		if (slot >= llc->llc_nslot || llc->llc_cpu[slot] == NULL)
			continue;
		core = llc->llc_core[slot];
		if (lo == NULL && (core & (CPU_LLC_BIT(slot) - 1)) != 0)
			continue;
		idle = core &
		    atomic_load_relaxed(&llc->llc_idle[CPU_LLC_WORD(slot)]);
		if (idle != core)
			continue;
		for (; idle != 0; idle &= idle - 1) {
			ci = llc->llc_cpu[rounddown2(slot, CPU_LLC_BITS) +
			    ffs32(idle) - 1];
			if (cpu_is_1stclass(ci) && sched_idle_usable(l, ci))
				return ci;
		}
	}
	return NULL;
}

/*
 * Move an LWP to a cache group, unless it is there, is on its way or may
 * not go: to an idle core if it wants to run.  One that sleeps will look
 * for a CPU there first when it wakes up.
 *
 * With *next from one call to the next, 0 in the first, several LWPs get a
 * core each: the CPU that one is sent to looks idle until it arrives.
 */
void
sched_fetch(struct lwp *l, const struct cpu_llc *llc, u_int *next)
{
	struct cpu_info *ci, *tci = NULL;
	u_int i;

	lwp_lock(l);
	/* It may still have the target of a move that it slept through. */
	ci = l->l_target_cpu != NULL ? l->l_target_cpu : l->l_cpu;
	if ((l->l_pflag & LP_BOUND) != 0 || ci->ci_llc == llc) {
		lwp_unlock(l);
		return;
	}
	if (l->l_stat == LSONPROC || l->l_stat == LSRUN)
		tci = sched_llc_nextcore(l, llc, next);
	else if (l->l_stat == LSSLEEP) {
		/* Not all to the same one. */
		for (i = 0; i < llc->llc_nslot && tci == NULL; i++) {
			tci = llc->llc_cpu[(ci->ci_llc_slot + i) %
			    llc->llc_nslot];
			if (tci != NULL && !sched_migratable(l, tci))
				tci = NULL;
		}
	}
	if (tci != NULL)
		lwp_migrate(l, tci);
	else
		lwp_unlock(l);
}

/*
 * Called from sched_idle() to handle migration.  Return the CPU that we
 * pushed the LWP to (may be NULL).
 */
static struct cpu_info *
sched_idle_migrate(void)
{
	struct cpu_info *ci = curcpu(), *tci = NULL;
	struct schedstate_percpu *spc, *tspc;
	bool dlock = false;

	spc = &ci->ci_schedstate;
	spc_lock(ci);
	for (;;) {
		struct lwp *l;

		l = spc->spc_migrating;
		if (l == NULL)
			break;

		/*
		 * If second attempt, and target CPU has changed,
		 * drop the old lock.
		 */
		if (dlock == true && tci != l->l_target_cpu) {
			KASSERT(tci != NULL);
			spc_unlock(tci);
			dlock = false;
		}

		/*
		 * Nothing to do if destination has changed to the
		 * local CPU, or migration was done by other CPU.
		 */
		tci = l->l_target_cpu;
		if (tci == NULL || tci == ci) {
			spc->spc_migrating = NULL;
			l->l_target_cpu = NULL;
			break;
		}
		tspc = &tci->ci_schedstate;

		/*
		 * Double-lock the runqueues.
		 * We do that only once.
		 */
		if (dlock == false) {
			dlock = true;
			if (ci < tci) {
				spc_lock(tci);
			} else if (!mutex_tryenter(tspc->spc_mutex)) {
				spc_unlock(ci);
				spc_lock(tci);
				spc_lock(ci);
				/* Check the situation again.. */
				continue;
			}
		}

		/* Migrate the thread */
		KASSERT(l->l_stat == LSRUN);
		spc->spc_migrating = NULL;
		l->l_target_cpu = NULL;
		sched_dequeue(l);
		l->l_cpu = tci;
		lwp_setlock(l, tspc->spc_mutex);
		sched_enqueue(l);
		sched_resched_lwp(l, true);
		/* tci now unlocked */
		spc_unlock(ci);
		return tci;
	}
	if (dlock == true) {
		KASSERT(tci != NULL);
		spc_unlock(tci);
	}
	spc_unlock(ci);
	return NULL;
}

/*
 * Try to steal an LWP from "tci".
 */
static bool
sched_steal(struct cpu_info *ci, struct cpu_info *tci, int how)
{
	struct schedstate_percpu *spc, *tspc;
	lwp_t *l;

	spc = &ci->ci_schedstate;
	tspc = &tci->ci_schedstate;
	if (atomic_load_relaxed(&tspc->spc_mcount) != 0 &&
	    spc->spc_psid == tspc->spc_psid &&
	    (how == 0 || !sched_waking(tspc))) {
		spc_dlock(ci, tci);
		l = sched_catchlwp(tci, how);
		spc_unlock(ci);
		if (l != NULL) {
			return true;
		}
	}
	return false;
}

/*
 * Try to steal an LWP from the CPUs of a cache group, but not from "mci".
 * Start at the slot given, so that idle CPUs do not all begin with the same.
 */
static bool
sched_steal_llc(struct cpu_info *ci, const struct cpu_llc *llc, u_int start,
    const struct cpu_info *mci, int how)
{
	struct cpu_info *tci;
	u_int i, slot;

	slot = start < llc->llc_nslot ? start : 0;
	for (i = 0; i < llc->llc_nslot; i++) {
		tci = llc->llc_cpu[slot];
		if (++slot == llc->llc_nslot)
			slot = 0;
		if (tci != NULL && tci != ci && tci != mci &&
		    sched_steal(ci, tci, how))
			return true;
	}
	return false;
}

/*
 * Called from each CPU's idle loop.
 */
void
sched_idle(void)
{
	const struct cpu_llc *llc;
	struct cpu_info *ci, *inner, *outer, *first, *tci, *mci;
	struct schedstate_percpu *spc, *tspc;
	struct lwp *l;
	bool kicked, near;

	ci = curcpu();
	spc = &ci->ci_schedstate;
	tci = NULL;
	mci = NULL;
	near = atomic_load_relaxed(&steal_near) != 0 && ci->ci_llc != NULL;

	/*
	 * Handle LWP migrations off this CPU to another.  If there a is
	 * migration to do then remember the CPU the LWP was sent to, and
	 * don't steal the LWP back from that CPU below.
	 */
	if (spc->spc_migrating != NULL) {
		mci = sched_idle_migrate();
	}

	/* If this CPU is offline, or we have an LWP to run, we're done. */
	if ((SPC_FLAGS(spc) & SPCF_OFFLINE) != 0 ||
	    atomic_load_relaxed(&spc->spc_count) != 0) {
		return;
	}

	/*
	 * If told to look for work, it is there, and nobody else will come.
	 * SPCF_KICKED is cleared before the queues are looked at, or a new
	 * kick could be lost.  See sched_resched_woken() for the barrier.
	 */
	kicked = false;
	if (__predict_false(SPC_FLAGS(spc) & SPCF_KICKED)) {
		atomic_and_uint(&spc->spc_flags, ~SPCF_KICKED);
		kicked = near = true;
	}
	if (near || atomic_load_relaxed(&kick_idle) != 0)
		membar_sync();

	/* Deal with SMT. */
	if (ci->ci_nsibling[CPUREL_CORE] > 1) {
		/* Try to help our siblings out. */
		tci = ci->ci_sibling[CPUREL_CORE];
		while (tci != ci) {
			if (tci != mci && sched_steal(ci, tci,
			    near ? CATCH_ALLPRI | CATCH_HOT : 0)) {
				return;
			}
			tci = tci->ci_sibling[CPUREL_CORE];
		}
		/*
		 * If not the first SMT in the core, and in the default
		 * processor set, the search ends here.  Unless no core is
		 * idle: then half of this one is the best there is.
		 */
		if ((SPC_FLAGS(spc) & SPCF_1STCLASS) == 0 &&
		    spc->spc_psid == PS_NONE && !kicked &&
		    (!near || sched_idlecore(NULL, ci, true) != NULL)) {
			return;
		}
	}

	/*
	 * CPUs with the same last level cache: there is little to lose, so
	 * look each time, and take what ran just now as well.
	 */
	if (near && sched_steal_llc(ci, ci->ci_llc, ci->ci_llc_slot + 1, mci,
	    CATCH_ALLPRI | CATCH_HOT)) {
		return;
	}

	/*
	 * Find something to run, unless this CPU exceeded the rate limit. 
	 * Start looking on the current package to maximise L2/L3 cache
	 * locality.  Then expand to looking at the rest of the system.
	 *
	 * XXX Should probably look at 2nd class CPUs first, but they will
	 * shed jobs via preempt() anyway.
	 */
	if ((int)(spc->spc_nextskim - (u_int)getticks()) > 0 && !kicked) {
		return;
	}
	spc->spc_nextskim = getticks() + mstohz(skim_interval);

	if (near) {
		for (llc = ci->ci_llc->llc_next; llc != ci->ci_llc;
		    llc = llc->llc_next) {
			if (sched_steal_llc(ci, llc, ci->ci_llc_slot, mci,
			    CATCH_ALLPRI | (kicked ? CATCH_HOT : 0)))
				return;
		}
		return;
	}

	/* In the outer loop scroll through all CPU packages, starting here. */
	first = ci->ci_package1st;
	outer = first;
	do {
		/* In the inner loop scroll through all CPUs in package. */
		inner = outer;
		do {
			/* Don't hit the locks unless needed. */
			tspc = &inner->ci_schedstate;
			if (ci == inner || ci == mci ||
			    spc->spc_psid != tspc->spc_psid ||
			    atomic_load_relaxed(&tspc->spc_mcount) < min_catch) {
				continue;
			}
			spc_dlock(ci, inner);
			l = sched_catchlwp(inner, 0);
			spc_unlock(ci);
			if (l != NULL) {
				/* Got it! */
				return;
			}
		} while (inner = inner->ci_sibling[CPUREL_PACKAGE],
		    inner != outer);
	} while (outer = outer->ci_sibling[CPUREL_PACKAGE1ST],
	    outer != first);
}

/*
 * Called from mi_switch() when an LWP has been preempted / has yielded. 
 * The LWP is presently in the CPU's run queue.  Here we look for a better
 * CPU to teleport the LWP to; there may not be one.
 */
void
sched_preempted(struct lwp *l)
{
	struct schedstate_percpu *tspc;
	struct cpu_info *ci, *tci;

	ci = l->l_cpu;
	tspc = &ci->ci_schedstate;

	KASSERT(tspc->spc_count >= 1);

	/*
	 * Try to select another CPU if:
	 *
	 * - there is no migration pending already
	 * - and this LWP is running on a 2nd class CPU
	 * - or this LWP is a child of vfork() that has just done execve()
	 * - or its core has more busy neighbours than another one
	 */
	if (l->l_target_cpu != NULL) {
		/* It is sent somewhere: don't do that again later. */
		l->l_pflag &= ~LP_TELEPORT;
		return;
	}
	if (cpu_is_1stclass(ci) && (l->l_pflag & LP_TELEPORT) == 0) {
		l->l_target_cpu = sched_spread_running(l, ci);
		return;
	}

	/*
	 * Fast path: if the first SMT in the core is idle, send it back
	 * there, because the cache is shared (cheap) and we want all LWPs
	 * to be clustered on 1st class CPUs (either running there or on
	 * their runqueues).
	 */
	tci = ci->ci_sibling[CPUREL_CORE];
	while (tci != ci) {
		tspc = &tci->ci_schedstate;
		if (cpu_is_idle_1stclass(tci) && sched_migratable(l, tci)) {
		    	l->l_target_cpu = tci;
			l->l_pflag &= ~LP_TELEPORT;
		    	return;
		}
		tci = tci->ci_sibling[CPUREL_CORE];
	}

	if ((l->l_pflag & LP_TELEPORT) != 0) {
		/*
		 * A child of vfork(): now that the parent is released,
		 * scatter far and wide, to match the LSIDL distribution
		 * done in sched_takecpu().
		 */
		l->l_pflag &= ~LP_TELEPORT;
		tci = atomic_load_relaxed(&spread_llc) != 0 ?
		    sched_spreadcpu(l) : NULL;
		if (tci == NULL)
			tci = sched_bestcpu(l, sched_nextpkg());
		if (tci != ci) {
			l->l_target_cpu = tci;
		}
	} else {
		/*
		 * Try to find a better CPU to take it, but don't move to
		 * another 2nd class CPU, and don't move to a non-idle CPU,
		 * because that would prevent SMT being used to maximise
		 * throughput.
		 *
		 * Search in the current CPU package in order to try and
		 * keep L2/L3 cache locality, but expand to include the
		 * whole system if needed.
		 */
		if (atomic_load_relaxed(&wake_idle) != 0 &&
		    ci->ci_llc != NULL) {
			/* Half a core is no better than what it has. */
			l->l_target_cpu = sched_idlecore(l, ci, true);
			return;
		}
		tci = sched_bestcpu(l, l->l_cpu);
		if (tci != ci && cpu_is_idle_1stclass(tci)) {
			l->l_target_cpu = tci;
		}
	}
}

/*
 * Called during execve() by a child of vfork().  Does two things:
 *
 * - If the parent has been awoken and put back on curcpu then give the
 *   CPU back to the parent.
 *
 * - If curlwp is not on a 1st class CPU then find somewhere else to run,
 *   since it dodged the distribution in sched_takecpu() when first set
 *   runnable.
 */
void
sched_vforkexec(struct lwp *l, bool samecpu)
{

	KASSERT(l == curlwp);
	if ((samecpu && ncpu > 1) || !cpu_is_1stclass(l->l_cpu)) {
		l->l_pflag |= LP_TELEPORT;
		preempt();
	}
}

#else

/*
 * stubs for !MULTIPROCESSOR
 */

void
sched_resched_woken(struct lwp *l)
{

	sched_resched_lwp(l, true);
}

void
sched_kick_tick(struct cpu_info *ci)
{

}

struct cpu_info *
sched_takecpu(struct lwp *l)
{

	return l->l_cpu;
}

void
sched_idle(void)
{

}

void
sched_preempted(struct lwp *l)
{

}

void
sched_vforkexec(struct lwp *l, bool samecpu)
{

	KASSERT(l == curlwp);
}

bool
sched_worth_waiting(const struct cpu_info *ci)
{

	return false;
}

void
sched_handover(lwpid_t lid)
{

}

#endif	/* MULTIPROCESSOR */

/*
 * Does the LWP belong on the CPU: is it there and may leave, or is it to
 * migrate there?  For who takes the CPU away: lwp_migrate() then sends the
 * LWP elsewhere.  One that is bound for now may still have a target, which
 * it goes to when it is no longer bound.
 */
bool
sched_goes_to(const struct lwp *l, const struct cpu_info *ci)
{

	KASSERT(lwp_locked(__UNCONST(l), NULL));

	if (l->l_target_cpu != NULL)
		return l->l_target_cpu == ci;
	return l->l_cpu == ci && (l->l_pflag & (LP_BOUND | LP_INTR)) == 0;
}

/*
 * Scheduling statistics and balancing.
 */
void
sched_lwp_stats(struct lwp *l)
{
	int batch;

	KASSERT(lwp_locked(l, NULL));

	/* Update sleep time */
	if (l->l_stat == LSSLEEP || l->l_stat == LSSTOP ||
	    l->l_stat == LSSUSPENDED)
		l->l_slptime++;

	/*
	 * Set that thread is more CPU-bound, if sum of run time exceeds the
	 * sum of sleep time.  Check if thread is CPU-bound a first time.
	 */
	batch = (l->l_rticksum > l->l_slpticksum);
	if (batch != 0) {
		if ((l->l_flag & LW_BATCH) == 0)
			batch = 0;
		l->l_flag |= LW_BATCH;
	} else
		l->l_flag &= ~LW_BATCH;

	/* Reset the time sums */
	l->l_slpticksum = 0;
	l->l_rticksum = 0;

	/* Scheduler-specific hook */
	sched_pstats_hook(l, batch);
#ifdef KDTRACE_HOOKS
	curthread = l;
#endif
}

/*
 * Scheduler mill.
 */
struct lwp *
sched_nextlwp(void)
{
	struct cpu_info *ci = curcpu();
	struct schedstate_percpu *spc;
	TAILQ_HEAD(, lwp) *q_head;
	struct lwp *l;

	/* Update the last run time on switch */
	l = curlwp;
	l->l_rticksum += (getticks() - l->l_rticks);

	/* Return to idle LWP if there is a migrating thread */
	spc = &ci->ci_schedstate;
	if (__predict_false(spc->spc_migrating != NULL))
		return NULL;

	/* Return to idle LWP if there is no runnable job */
	if (__predict_false(spc->spc_count == 0))
		return NULL;

	/* Take the highest priority thread */
	KASSERT(spc->spc_bitmap[spc->spc_maxpriority >> BITMAP_SHIFT]);
	q_head = sched_getrq(spc, spc->spc_maxpriority);
	l = TAILQ_FIRST(q_head);
	KASSERT(l != NULL);

	sched_oncpu(l);
	l->l_rticks = getticks();

	return l;
}

/*
 * sched_curcpu_runnable_p: return if curcpu() should exit the idle loop.
 */

bool
sched_curcpu_runnable_p(void)
{
	const struct cpu_info *ci;
	const struct schedstate_percpu *spc;
	bool rv;

	kpreempt_disable();
	ci = curcpu();
	spc = &ci->ci_schedstate;
	rv = (atomic_load_relaxed(&spc->spc_count) != 0);
#ifndef __HAVE_FAST_SOFTINTS
	rv |= (ci->ci_data.cpu_softints != 0);
#endif
	kpreempt_enable();

	return rv;
}

/*
 * Sysctl nodes and initialization.
 */

SYSCTL_SETUP(sysctl_sched_setup, "sysctl sched setup")
{
	const struct sysctlnode *node = NULL;

	sysctl_createv(clog, 0, NULL, &node,
		CTLFLAG_PERMANENT,
		CTLTYPE_NODE, "sched",
		SYSCTL_DESCR("Scheduler options"),
		NULL, 0, NULL, 0,
		CTL_KERN, CTL_CREATE, CTL_EOL);

	if (node == NULL)
		return;
	sched_sysctl_node = node->sysctl_num;

	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "cacheht_time",
		SYSCTL_DESCR("Cache hotness time (in ms)"),
		NULL, 0, &cacheht_time, 0,
		CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "skim_interval",
		SYSCTL_DESCR("Rate limit for stealing from other CPUs (in ms)"),
		NULL, 0, &skim_interval, 0,
		CTL_CREATE, CTL_EOL);
#ifdef MULTIPROCESSOR
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "wake_idle",
		SYSCTL_DESCR("Look for an idle CPU at wakeup: 0 no, "
		    "1 near ones first, 2 idle cores first"),
		NULL, 0, &wake_idle, 0,
		CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "steal_near",
		SYSCTL_DESCR("Idle CPUs take any waiting thread of a CPU "
		    "with the same last level cache"),
		NULL, 0, &steal_near, 0,
		CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "kick_idle",
		SYSCTL_DESCR("Wake an idle CPU to steal a thread that "
		    "has to wait"),
		NULL, 0, &kick_idle, 0,
		CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "spread_llc",
		SYSCTL_DESCR("New processes start where most CPUs that share "
		    "a last level cache are idle"),
		NULL, 0, &spread_llc, 0,
		CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "spread_mid",
		SYSCTL_DESCR("Start on the cores of a group that share a "
		    "smaller cache with the fewest busy ones"),
		NULL, 0, &spread_mid, 0,
		CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "wake_pair",
		SYSCTL_DESCR("Two threads that wake each other often "
		    "share a cache"),
		NULL, 0, &wake_pair, 0,
		CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "fast_llc",
		SYSCTL_DESCR("How many times larger a last level cache counts, "
		    "for a program that starts, if it has the fastest cores"),
		NULL, 0, &fast_llc, 0,
		CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "fast_core",
		SYSCTL_DESCR("Of the idle cores with one last level cache "
		    "take the fastest"),
		NULL, 0, &fast_core, 0,
		CTL_CREATE, CTL_EOL);
#endif
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "min_catch",
		SYSCTL_DESCR("Minimal count of threads for catching"),
		NULL, 0, &min_catch, 0,
		CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "timesoftints",
		SYSCTL_DESCR("Track CPU time for soft interrupts"),
		NULL, 0, &softint_timing, 0,
		CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
		CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
		CTLTYPE_INT, "kpreempt_pri",
		SYSCTL_DESCR("Minimum priority to trigger kernel preemption"),
		NULL, 0, &sched_kpreempt_pri, 0,
		CTL_CREATE, CTL_EOL);
}

/*
 * Append "3" or "0-5" to a list of CPUs.  Returns the length it has, or
 * would have, if there were room.
 */
static size_t
sched_llc_range(char *buf, size_t size, size_t len, u_int from, u_int to)
{
	char *p = len < size ? buf + len : NULL;
	size_t room = len < size ? size - len : 0;
	const char *comma = len != 0 ? "," : "";

	if (from == to)
		return len + snprintf(p, room, "%s%u", comma, from);
	return len + snprintf(p, room, "%s%u-%u", comma, from, to);
}

/*
 * The CPUs of a group as "0-5,12-17".
 */
static size_t
sched_llc_cpus(const struct cpu_llc *llc, char *buf, size_t size)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	u_int from = 0, to = 0;
	bool any = false;
	size_t len = 0;

	for (CPU_INFO_FOREACH(cii, ci)) {
		if (ci->ci_llc != llc)
			continue;
		if (any && cpu_index(ci) == to + 1) {
			to++;
			continue;
		}
		if (any)
			len = sched_llc_range(buf, size, len, from, to);
		from = to = cpu_index(ci);
		any = true;
	}
	return any ? sched_llc_range(buf, size, len, from, to) : len;
}

/*
 * The first CPU of each core of a group, the fastest core first; nothing if
 * no core is known to be faster than another.
 */
static int
sched_sysctl_llc_cores(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	const struct cpu_llc *llc = rnode->sysctl_data;
	const size_t size = llc->llc_ncpu * sizeof("4294967295") + 1;
	const struct cpu_llc_order *lo;
	size_t len = 0;
	char *buf;
	int error;
	u_int i;

	buf = kmem_zalloc(size, KM_SLEEP);
	mutex_enter(&cpu_lock);
	if ((lo = llc->llc_order) != NULL) {
		for (i = 0; i < lo->lo_ncore; i++) {
			len += snprintf(buf + len, size - len, "%s%u",
			    i == 0 ? "" : ",",
			    cpu_index(llc->llc_cpu[lo->lo_slot[i]]));
		}
	}
	mutex_exit(&cpu_lock);
	node.sysctl_data = buf;
	node.sysctl_size = len + 1;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	kmem_free(buf, size);
	return error;
}

/*
 * Show the groups of CPUs that share their last level cache.  Not in
 * sysctl_sched_setup(), which runs before the CPUs are known.
 */
static void
sched_sysctl_llc(void)
{
	const struct sysctlnode *node, *group;
	const struct cpu_llc *llc;
	char name[16], *cpus;
	size_t len;

	if ((llc = cpu_llcs) == NULL)
		return;

	if (sysctl_createv(NULL, 0, NULL, &node,
	    CTLFLAG_PERMANENT, CTLTYPE_NODE, "llc",
	    SYSCTL_DESCR("CPUs that share their last level cache"),
	    NULL, 0, NULL, 0,
	    CTL_KERN, sched_sysctl_node, CTL_CREATE, CTL_EOL) != 0)
		return;
	(void)sysctl_createv(NULL, 0, &node, NULL,
	    CTLFLAG_PERMANENT, CTLTYPE_INT, "count",
	    SYSCTL_DESCR("Number of groups"),
	    NULL, 0, &cpu_nllc, 0,
	    CTL_CREATE, CTL_EOL);
	do {
		snprintf(name, sizeof(name), "llc%u", llc->llc_index);
		if (sysctl_createv(NULL, 0, &node, &group,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, name,
		    SYSCTL_DESCR("One group of CPUs"),
		    NULL, 0, NULL, 0,
		    CTL_CREATE, CTL_EOL) != 0)
			return;
		len = sched_llc_cpus(llc, NULL, 0) + 1;
		cpus = kmem_alloc(len, KM_SLEEP);
		(void)sched_llc_cpus(llc, cpus, len);
		(void)sysctl_createv(NULL, 0, &group, NULL,
		    CTLFLAG_PERMANENT, CTLTYPE_STRING, "cpus",
		    SYSCTL_DESCR("The CPUs"),
		    NULL, 0, cpus, len,
		    CTL_CREATE, CTL_EOL);
		(void)sysctl_createv(NULL, 0, &group, NULL,
		    CTLFLAG_PERMANENT, CTLTYPE_INT, "size",
		    SYSCTL_DESCR("Size of the cache in KB, 0 if not known"),
		    NULL, 0, __UNCONST(&llc->llc_kb), 0,
		    CTL_CREATE, CTL_EOL);
		(void)sysctl_createv(NULL, 0, &group, NULL,
		    CTLFLAG_PERMANENT, CTLTYPE_STRING, "cores",
		    SYSCTL_DESCR("First CPU of each core, the fastest first, "
		    "if they differ"),
		    sched_sysctl_llc_cores, 0, __UNCONST(llc), 0,
		    CTL_CREATE, CTL_EOL);
		(void)sysctl_createv(NULL, 0, &group, NULL,
		    CTLFLAG_PERMANENT, CTLTYPE_INT, "speed",
		    SYSCTL_DESCR("Speed of the fastest CPU, to compare with "
		    "other groups, 0 if not known"),
		    NULL, 0, __UNCONST(&llc->llc_speed), 0,
		    CTL_CREATE, CTL_EOL);
	} while ((llc = llc->llc_next) != cpu_llcs);
}

/*
 * Debugging.
 */

#ifdef DDB

void
sched_print_runqueue(void (*pr)(const char *, ...))
{
	struct cpu_info *ci, *tci;
	struct schedstate_percpu *spc;
	struct lwp *l;
	struct proc *p;
	CPU_INFO_ITERATOR cii;

	for (CPU_INFO_FOREACH(cii, ci)) {
		int i;

		spc = &ci->ci_schedstate;

		(*pr)("Run-queue (CPU = %u):\n", ci->ci_index);
		(*pr)(" pid.lid = %d.%d, r_count = %u, "
		    "maxpri = %d, mlwp = %p\n",
#ifdef MULTIPROCESSOR
		    ci->ci_curlwp->l_proc->p_pid, ci->ci_curlwp->l_lid,
#else
		    curlwp->l_proc->p_pid, curlwp->l_lid,
#endif
		    spc->spc_count, spc->spc_maxpriority,
		    spc->spc_migrating);
		i = (PRI_COUNT >> BITMAP_SHIFT) - 1;
		do {
			uint32_t q;
			q = spc->spc_bitmap[i];
			(*pr)(" bitmap[%d] => [ %d (0x%x) ]\n", i, ffs(q), q);
		} while (i--);
	}

	(*pr)("   %5s %4s %4s %10s %3s %18s %4s %4s %s\n",
	    "LID", "PRI", "EPRI", "FL", "ST", "LWP", "CPU", "TCI", "LRTICKS");

	PROCLIST_FOREACH(p, &allproc) {
		(*pr)(" /- %d (%s)\n", (int)p->p_pid, p->p_comm);
		LIST_FOREACH(l, &p->p_lwps, l_sibling) {
			ci = l->l_cpu;
			tci = l->l_target_cpu;
			(*pr)(" | %5d %4u %4u 0x%8.8x %3s %18p %4u %4d %u\n",
			    (int)l->l_lid, l->l_priority, lwp_eprio(l),
			    l->l_flag, l->l_stat == LSRUN ? "RQ" :
			    (l->l_stat == LSSLEEP ? "SQ" : "-"),
			    l, ci->ci_index, (tci ? tci->ci_index : -1),
			    (u_int)(getticks() - l->l_rticks));
		}
	}
}

#endif
