/*	$NetBSD: kern_timeout.c,v 1.79 2023/10/08 13:23:05 ad Exp $	*/

/*-
 * Copyright (c) 2003, 2006, 2007, 2008, 2009, 2019, 2023
 *     The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Jason R. Thorpe, and by Andrew Doran.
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
 * Copyright (c) 2001 Thomas Nordin <nordin@openbsd.org>
 * Copyright (c) 2000-2001 Artur Grabowski <art@openbsd.org>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES,
 * INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY
 * AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL
 * THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL  DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
 * ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: kern_timeout.c,v 1.79 2023/10/08 13:23:05 ad Exp $");

/*
 * Timeouts are kept in a hierarchical timing wheel.  The c_time is the
 * value of c_cpu->cc_ticks when the timeout should be called.  There are
 * four levels with 256 buckets each. See 'Scheme 7' in "Hashed and
 * Hierarchical Timing Wheels: Efficient Data Structures for Implementing
 * a Timer Facility" by George Varghese and Tony Lauck.
 *
 * Some of the "math" in here is a bit tricky.  We have to beware of
 * wrapping ints.
 *
 * We use the fact that any element added to the queue must be added with
 * a positive time.  That means that any element `to' on the queue cannot
 * be scheduled to timeout further in time than INT_MAX, but c->c_time can
 * be positive or negative so comparing it with anything is dangerous.
 * The only way we can use the c->c_time value in any predictable way is
 * when we calculate how far in the future `to' will timeout - "c->c_time
 * - c->c_cpu->cc_ticks".  The result will always be positive for future
 * timeouts and 0 or negative for due timeouts.
 */

/*
 * Callouts with a lock (callout_init_mtx, callout_init_recmutex).
 *
 * The function of such a callout is called with the lock held, and
 * whoever schedules or stops the callout holds the lock too.  The
 * soft interrupt takes the lock after it has taken the callout off
 * the wheel and given up the callout lock, and may have to wait for
 * it -- for someone who then stops the callout or gives it a new
 * time, and must be sure the function is not called for the old one.
 *
 * So the CPU that has taken such a callout says in cc_exec how far it
 * is: CC_EXEC_WAIT until it has the callout's lock, then
 * CC_EXEC_RUNNING, from where the call can no longer be prevented.  A
 * holder of the lock that finds CC_EXEC_WAIT makes it
 * CC_EXEC_CANCELLED, and the soft interrupt, once it has the lock,
 * gives it back without calling.  cc_exec is written under the lock
 * of the callout that is the CPU's cc_active: by the soft interrupt
 * holding nothing else, by the others holding the callout lock too.
 * A cancelled callout is no longer the CPU's cc_active: it may be
 * destroyed or freed by its owner as soon as the lock is released, and
 * the soft interrupt does not look at it again.  The soft interrupt
 * has still to take the lock once, and the lock must stay until it
 * has.  The CPU keeps the callout's address in cc_leaving for that
 * time, which callout_halt() waits out: the lock may go when it has
 * returned.  A soft interrupt that called the function likewise stops
 * being cc_active, and becomes cc_leaving, before it gives up the
 * lock.
 *
 * Callouts without a lock take none of this: callout_softclock()
 * tells the two kinds apart in the test it makes for callouts that
 * need the kernel lock.  tests/models/kern/CalloutLock.tla is the
 * model.
 */

/*
 * Callouts scheduled by time (callout_schedule_ns).
 *
 * The wheel keeps time in ticks, so a callout on it runs at a tick,
 * up to a tick late plus however long the soft interrupt takes to
 * come.  A callout given a deadline in nanoseconds of uptime instead
 * goes on its CPU's time tree, ordered by deadline plus slack
 * (c_key), and the CPU's clockintr(9) event (cc_event) is scheduled
 * for the tree's first c_key.  cc_armed is what the event was last
 * asked for, under cc_lock; a schedule whose c_key is earlier moves
 * the event, from another CPU too (clockintr kicks that CPU then).
 *
 * The event's callback only schedules the soft interrupt.  That takes
 * callouts off the head of the tree onto the todo list while their
 * deadline has passed, runs the todo list as for the wheel, puts back
 * on the tree whatever it finds is not due after all (a callout moved
 * to a later time while it was on the todo list stays there, as on
 * the wheel), and at the end, under cc_lock, schedules the event for
 * the tree's first c_key, or cancels it.  A callout so never runs
 * before its deadline, and the event is due by every deadline plus
 * slack on the tree whenever no soft interrupt is pending or running
 * (NoEarly and Covered in tests/models/kern/CalloutTime.tla).
 *
 * The rest -- running, stopping, halting, lock-bound callouts, moving
 * between CPUs -- is the same for both kinds.  Where clockintr does
 * not run (rump kernels, a CPU before its timer is handed over, ports
 * without a one-shot timer) callout_hardclock() takes due callouts
 * off the tree as well, at tick granularity.
 */

#define	_CALLOUT_PRIVATE

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bitops.h>
#include <sys/kernel.h>
#include <sys/lockdebug.h>
#include <sys/callout.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/recmutex.h>
#include <sys/sleepq.h>
#include <sys/syncobj.h>
#include <sys/evcnt.h>
#include <sys/intr.h>
#include <sys/cpu.h>
#include <sys/kmem.h>
#include <sys/sdt.h>
#include <sys/rbtree.h>
#include <sys/time.h>
#include <sys/timetc.h>
#ifndef _RUMPKERNEL
#include <sys/clockintr.h>
#endif

#ifdef DDB
#include <machine/db_machdep.h>
#include <ddb/db_interface.h>
#include <ddb/db_access.h>
#include <ddb/db_cpu.h>
#include <ddb/db_sym.h>
#include <ddb/db_output.h>
#endif

#define BUCKETS		1024
#define WHEELSIZE	256
#define WHEELMASK	255
#define WHEELBITS	8

#define MASKWHEEL(wheel, time) (((time) >> ((wheel)*WHEELBITS)) & WHEELMASK)

#define BUCKET(cc, rel, abs)						\
    (((rel) <= (1 << (2*WHEELBITS)))					\
    	? ((rel) <= (1 << WHEELBITS))					\
            ? &(cc)->cc_wheel[MASKWHEEL(0, (abs))]			\
            : &(cc)->cc_wheel[MASKWHEEL(1, (abs)) + WHEELSIZE]		\
        : ((rel) <= (1 << (3*WHEELBITS)))				\
            ? &(cc)->cc_wheel[MASKWHEEL(2, (abs)) + 2*WHEELSIZE]	\
            : &(cc)->cc_wheel[MASKWHEEL(3, (abs)) + 3*WHEELSIZE])

#ifndef _RUMPKERNEL
#define MOVEBUCKET(cc, wheel, time)	callout_bucket_move((cc), (wheel), (time))
#else
#define MOVEBUCKET(cc, wheel, time)					\
    CIRCQ_APPEND(&(cc)->cc_todo,					\
        &(cc)->cc_wheel[MASKWHEEL((wheel), (time)) + (wheel)*WHEELSIZE])
#endif

#ifndef _RUMPKERNEL
#define CALLOUT_CPU_CURRENT(cc)		callout_cpu_current(cc)
#define CALLOUT_TODO_WAKE(cc, t)	callout_todo_wake((cc), (t))
#else
#define CALLOUT_CPU_CURRENT(cc)		__nothing
#define CALLOUT_TODO_WAKE(cc, t)	__nothing
#endif

/*
 * Circular queue definitions.
 */

#define CIRCQ_INIT(list)						\
do {									\
        (list)->cq_next_l = (list);					\
        (list)->cq_prev_l = (list);					\
} while (/*CONSTCOND*/0)

#define CIRCQ_INSERT(elem, list)					\
do {									\
        (elem)->cq_prev_e = (list)->cq_prev_e;				\
        (elem)->cq_next_l = (list);					\
        (list)->cq_prev_l->cq_next_l = (elem);				\
        (list)->cq_prev_l = (elem);					\
} while (/*CONSTCOND*/0)

#define CIRCQ_APPEND(fst, snd)						\
do {									\
        if (!CIRCQ_EMPTY(snd)) {					\
                (fst)->cq_prev_l->cq_next_l = (snd)->cq_next_l;		\
                (snd)->cq_next_l->cq_prev_l = (fst)->cq_prev_l;		\
                (snd)->cq_prev_l->cq_next_l = (fst);			\
                (fst)->cq_prev_l = (snd)->cq_prev_l;			\
                CIRCQ_INIT(snd);					\
        }								\
} while (/*CONSTCOND*/0)

#define CIRCQ_REMOVE(elem)						\
do {									\
        (elem)->cq_next_l->cq_prev_e = (elem)->cq_prev_e;		\
        (elem)->cq_prev_l->cq_next_e = (elem)->cq_next_e;		\
} while (/*CONSTCOND*/0)

#define CIRCQ_FIRST(list)	((list)->cq_next_e)
#define CIRCQ_NEXT(elem)	((elem)->cq_next_e)
#define CIRCQ_LAST(elem,list)	((elem)->cq_next_l == (list))
#define CIRCQ_EMPTY(list)	((list)->cq_next_l == (list))

struct callout_cpu {
	kmutex_t	*cc_lock;
	sleepq_t	cc_sleepq;
	u_int		cc_nwait;
	u_int		cc_ticks;
	lwp_t		*cc_lwp;
	callout_impl_t	*cc_active;
	u_int		cc_exec;	/* cc_active has a lock: how far */
	callout_impl_t	*cc_leaving;	/* done with it but for its lock */
	void		*cc_exec_lock;	/* the lock of the callout taken */
	bool		cc_exec_recmtx;	/* ... is a recursive mutex */
	struct evcnt	cc_ev_late;
	struct evcnt	cc_ev_block;
	struct callout_circq cc_todo;		/* Worklist */
	struct callout_circq cc_wheel[BUCKETS];	/* Queues of timeouts */
	rb_tree_t	cc_tree;		/* TIMED callouts by c_key */
	uint64_t	cc_armed;		/* cc_event's time, or ~0 */
	int64_t		cc_rtbase;		/* boot time its REALTIME
						   callouts were keyed by, ns */
	char		cc_name1[12];
	char		cc_name2[12];
	struct cpu_info	*cc_cpu;
	/* Last, so that crash(8), which goes without, agrees on the rest. */
#if !defined(_RUMPKERNEL) && !defined(CRASH)
	struct clockintr cc_event;		/* due by the tree's head */
	bool		cc_event_bound;
	/* Tickless idle (tests/models/kern/TickIdle.tla). */
	bool		cc_tickless;		/* hardclock stopped */
	u_int		cc_idle_ticks;		/* cc_ticks when it stopped */
	uint64_t	cc_idle_when;		/* first hardclock skipped */
	uint64_t	cc_idle_period;		/* hardclock period */
	uint64_t	cc_busy[BUCKETS / 64];	/* buckets maybe not empty */
#endif
};

#define	CC_EXEC_WAIT		0	/* taking the callout's lock */
#define	CC_EXEC_CANCELLED	1	/* stopped meanwhile: no call */
#define	CC_EXEC_RUNNING		2	/* has the lock; function called */

#ifdef DDB
static struct callout_cpu ccb;
#endif

#ifndef CRASH /* _KERNEL */
static void	callout_softclock(void *);
static int64_t	callout_rtbase(void);
static void	callout_rebase(struct callout_cpu *);
static void	callout_wait(callout_impl_t *, void *, kmutex_t *);
static bool	callout_wait_locked(callout_impl_t *, kmutex_t *);

static struct callout_cpu callout_cpu0 __cacheline_aligned;
static void *callout_sih __read_mostly;

SDT_PROBE_DEFINE2(sdt, kernel, callout, init,
    "struct callout *"/*ch*/,
    "unsigned"/*flags*/);
SDT_PROBE_DEFINE1(sdt, kernel, callout, destroy,
    "struct callout *"/*ch*/);
SDT_PROBE_DEFINE4(sdt, kernel, callout, setfunc,
    "struct callout *"/*ch*/,
    "void (*)(void *)"/*func*/,
    "void *"/*arg*/,
    "unsigned"/*flags*/);
SDT_PROBE_DEFINE5(sdt, kernel, callout, schedule,
    "struct callout *"/*ch*/,
    "void (*)(void *)"/*func*/,
    "void *"/*arg*/,
    "unsigned"/*flags*/,
    "int"/*ticks*/);
SDT_PROBE_DEFINE6(sdt, kernel, callout, migrate,
    "struct callout *"/*ch*/,
    "void (*)(void *)"/*func*/,
    "void *"/*arg*/,
    "unsigned"/*flags*/,
    "struct cpu_info *"/*ocpu*/,
    "struct cpu_info *"/*ncpu*/);
SDT_PROBE_DEFINE4(sdt, kernel, callout, entry,
    "struct callout *"/*ch*/,
    "void (*)(void *)"/*func*/,
    "void *"/*arg*/,
    "unsigned"/*flags*/);
SDT_PROBE_DEFINE4(sdt, kernel, callout, return,
    "struct callout *"/*ch*/,
    "void (*)(void *)"/*func*/,
    "void *"/*arg*/,
    "unsigned"/*flags*/);
SDT_PROBE_DEFINE5(sdt, kernel, callout, stop,
    "struct callout *"/*ch*/,
    "void (*)(void *)"/*func*/,
    "void *"/*arg*/,
    "unsigned"/*flags*/,
    "bool"/*expired*/);
SDT_PROBE_DEFINE4(sdt, kernel, callout, halt,
    "struct callout *"/*ch*/,
    "void (*)(void *)"/*func*/,
    "void *"/*arg*/,
    "unsigned"/*flags*/);
SDT_PROBE_DEFINE5(sdt, kernel, callout, halt__done,
    "struct callout *"/*ch*/,
    "void (*)(void *)"/*func*/,
    "void *"/*arg*/,
    "unsigned"/*flags*/,
    "bool"/*expired*/);

syncobj_t callout_syncobj = {
	.sobj_name	= "callout",
	.sobj_flag	= SOBJ_SLEEPQ_SORTED,
	.sobj_boostpri  = PRI_KERNEL,
	.sobj_unsleep	= sleepq_unsleep,
	.sobj_changepri	= sleepq_changepri,
	.sobj_lendpri	= sleepq_lendpri,
	.sobj_owner	= syncobj_noowner,
};

static inline kmutex_t *
callout_lock(callout_impl_t *c)
{
	struct callout_cpu *cc;
	kmutex_t *lock;

	for (;;) {
		cc = c->c_cpu;
		lock = cc->cc_lock;
		mutex_spin_enter(lock);
		if (__predict_true(cc == c->c_cpu))
			return lock;
		mutex_spin_exit(lock);
	}
}

static int
callout_tree_compare_nodes(void *ctx, const void *n1, const void *n2)
{
	const callout_impl_t *c1 = n1, *c2 = n2;

	if (c1->c_key != c2->c_key)
		return c1->c_key < c2->c_key ? -1 : 1;
	if (c1 != c2)
		return (uintptr_t)c1 < (uintptr_t)c2 ? -1 : 1;
	return 0;
}

static int
callout_tree_compare_key(void *ctx, const void *n, const void *k)
{
	const callout_impl_t *c = n;
	const uint64_t key = *(const uint64_t *)k;

	if (c->c_key != key)
		return c->c_key < key ? -1 : 1;
	return 0;
}

static const rb_tree_ops_t callout_tree_ops = {
	.rbto_compare_nodes = callout_tree_compare_nodes,
	.rbto_compare_key = callout_tree_compare_key,
	.rbto_node_offset = offsetof(callout_impl_t, c_node),
	.rbto_context = NULL,
};

static void
callout_cpu_init_lists(struct callout_cpu *cc)
{
	int b;

	CIRCQ_INIT(&cc->cc_todo);
	for (b = 0; b < BUCKETS; b++)
		CIRCQ_INIT(&cc->cc_wheel[b]);
	rb_tree_init(&cc->cc_tree, &callout_tree_ops);
	cc->cc_armed = UINT64_MAX;
	cc->cc_rtbase = callout_rtbase();
}

/*
 * The time callouts are scheduled in: nanoseconds of uptime, the
 * clock clockintr(9) keeps.
 */
uint64_t
callout_nsecuptime(void)
{
	struct timespec ts;

	nanouptime(&ts);
	return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

/*
 * CLOCK_REALTIME callouts.  A callout scheduled for a time of the
 * realtime clock, nanoseconds since the Epoch, goes on the time tree
 * like any other, keyed by the uptime that time stands for: the
 * realtime deadline less the boot time its CPU keys realtime callouts
 * by, cc_rtbase.  When the realtime clock is stepped, the boot time
 * changes and callout_realtime_stepped() rebases each CPU: it moves
 * the CPU's realtime callouts by the change, under the CPU's lock, so
 * that they come due by the clock as it now reads; POSIX asks that of
 * absolute timers and waits on CLOCK_REALTIME (clock_settime).  A
 * realtime schedule rebases the CPU it takes first, so a new callout is
 * keyed by the boot time as it is.  A callout due by the time it was
 * scheduled for (key 0, a time before boot) stays due.  Only steps move
 * them: adjtime(2) and NTP slew the rate, and the uptime clock follows.
 * tests/models/kern/CalloutTime.tla is the model.
 */
static int64_t
callout_rtbase(void)
{
	struct bintime bt;

	getbinboottime(&bt);
	return (int64_t)bt.sec * 1000000000 +
	    (int64_t)(((uint64_t)1000000000 * (uint32_t)(bt.frac >> 32)) >> 32);
}

/*
 * The uptime key of a realtime deadline on cc, rebased (cc_lock held).
 * One that has passed by boot is due at once.
 */
static uint64_t
callout_rt2uptime(struct callout_cpu *cc, uint64_t rtwhen)
{

	KASSERT(mutex_owned(cc->cc_lock));
	/*
	 * KeyedByBase (tests/models/kern/CalloutTime.tla): keyed by
	 * cc_rtbase.  A step after the caller's rebase moves this key
	 * with the rest, when it takes this CPU's lock.
	 */
	if (cc->cc_rtbase < 0)
		return rtwhen + (uint64_t)-cc->cc_rtbase;
	if (rtwhen <= (uint64_t)cc->cc_rtbase)
		return 0;
	return rtwhen - (uint64_t)cc->cc_rtbase;
}

/* t moved by -delta, kept in [0, UINT64_MAX]; 0, due, stays due. */
static uint64_t
callout_shift(uint64_t t, int64_t delta)
{

	if (t == 0)
		return 0;
	if (delta > 0)
		return t > (uint64_t)delta ? t - (uint64_t)delta : 0;
	return t + (uint64_t)-delta < t ? UINT64_MAX : t + (uint64_t)-delta;
}

/* Ask cc's clockintr event for key (cc_lock held). */
static void
callout_event_arm(struct callout_cpu *cc, uint64_t key)
{

	KASSERT(mutex_owned(cc->cc_lock));
	cc->cc_armed = key;
#ifndef _RUMPKERNEL
	if (cc->cc_event_bound)
		clockintr_schedule(&cc->cc_event, key);
#endif
}

/*
 * The end of a soft interrupt, or a CPU's event being bound: the event
 * is due by the tree's head, or cancelled if the tree is empty.
 */
static void
callout_event_rearm(struct callout_cpu *cc)
{
	callout_impl_t *c;

	KASSERT(mutex_owned(cc->cc_lock));
	if ((c = RB_TREE_MIN(&cc->cc_tree)) != NULL) {
		callout_event_arm(cc, c->c_key);
	} else if (cc->cc_armed != UINT64_MAX) {
		cc->cc_armed = UINT64_MAX;
#ifndef _RUMPKERNEL
		if (cc->cc_event_bound)
			clockintr_cancel(&cc->cc_event);
#endif
	}
	/* Covered (tests/models/kern/CalloutTime.tla). */
	KASSERT(c == NULL || cc->cc_armed <= c->c_key);
}

/* Put a TIMED callout on cc's tree (cc_lock held). */
static void
callout_tree_insert(struct callout_cpu *cc, callout_impl_t *c)
{
	callout_impl_t *other __diagused;

	KASSERT(mutex_owned(cc->cc_lock));
	KASSERT(c->c_cpu == cc);
	KASSERT((c->c_flags & (CALLOUT_TIMED | CALLOUT_INTREE)) ==
	    CALLOUT_TIMED);
	c->c_flags |= CALLOUT_INTREE;
	other = rb_tree_insert_node(&cc->cc_tree, c);
	KASSERT(other == c);
}

/* Take a pending callout off the tree or its list (its CPU's lock held). */
static inline void
callout_unlink(callout_impl_t *c)
{

	KASSERT((c->c_flags & CALLOUT_PENDING) != 0);
	if ((c->c_flags & CALLOUT_INTREE) != 0) {
		rb_tree_remove_node(&c->c_cpu->cc_tree, c);
		c->c_flags &= ~CALLOUT_INTREE;
	} else
		CIRCQ_REMOVE(&c->c_list);
}

/*
 * Move the callouts at the head of cc's tree whose deadline has
 * passed to the todo list.  Those after the first that has not passed
 * are due later than now by their slack at least.
 */
static bool
callout_tree_take_due(struct callout_cpu *cc, uint64_t now)
{
	callout_impl_t *c;
	bool took = false;

	KASSERT(mutex_owned(cc->cc_lock));
	while ((c = RB_TREE_MIN(&cc->cc_tree)) != NULL && c->c_when <= now) {
		rb_tree_remove_node(&cc->cc_tree, c);
		c->c_flags &= ~CALLOUT_INTREE;
		CIRCQ_INSERT(&c->c_list, &cc->cc_todo);
		took = true;
	}
	return took;
}

#ifndef _RUMPKERNEL
/* The clockintr event: the time tree's head is due. */
static void
callout_clockintr(struct clockrequest *cr, void *frame, void *arg)
{

	softint_schedule(callout_sih);
}

/*
 * For each CPU, once clockintr(9) has its queue: bind the CPU's event,
 * and arm it for anything scheduled by time before.
 */
void
callout_init_cpu_clockintr(struct cpu_info *ci)
{
	struct callout_cpu *cc = ci->ci_data.cpu_callout;

	clockintr_bind(&cc->cc_event, ci, callout_clockintr, cc);
	mutex_spin_enter(cc->cc_lock);
	cc->cc_event_bound = true;
	callout_event_rearm(cc);
	mutex_spin_exit(cc->cc_lock);
}

/*
 * Tickless idle (tests/models/kern/TickIdle.tla).  A bit per bucket
 * says it may hold callouts: set when softclock puts one there,
 * cleared when the bucket is moved to the todo list or found empty.
 * An idle CPU looks for the first busy bucket its tick would move and
 * stops its hardclock until then (callout_idle_enter).  Its cc_ticks
 * stands still meanwhile; whoever needs the count current (a schedule
 * onto it, its soft interrupt, its waking) brings it up to the time
 * first (callout_wheel_catchup), moving the buckets the skipped ticks
 * would have moved.
 */
static inline void
callout_bucket_mark(struct callout_cpu *cc, u_int b)
{

	cc->cc_busy[b / 64] |= (uint64_t)1 << (b % 64);
}

static inline void
callout_bucket_move(struct callout_cpu *cc, u_int wheel, u_int time)
{
	u_int b = MASKWHEEL(wheel, time) + wheel * WHEELSIZE;

	CIRCQ_APPEND(&cc->cc_todo, &cc->cc_wheel[b]);
	cc->cc_busy[b / 64] &= ~((uint64_t)1 << (b % 64));
}

/*
 * The first busy bucket of a wheel, counting from index start, as an
 * offset from it; WHEELSIZE if none.  Empty buckets met on the way
 * lose their bit.
 */
static u_int
callout_wheel_busy(struct callout_cpu *cc, u_int wheel, u_int start)
{
	uint64_t *w = &cc->cc_busy[wheel * (WHEELSIZE / 64)];
	u_int off = 0, i = start, b, span, f;
	uint64_t m;

	while (off < WHEELSIZE) {
		b = i % 64;
		span = MIN(64 - b, WHEELSIZE - off);
		m = w[i / 64] >> b;
		if (span < 64)
			m &= ((uint64_t)1 << span) - 1;
		if (m == 0) {
			off += span;
			i = (i + span) % WHEELSIZE;
			continue;
		}
		f = ffs64(m) - 1;
		if (!CIRCQ_EMPTY(&cc->cc_wheel[wheel * WHEELSIZE + i + f])) 
			return off + f;
		w[i / 64] &= ~((uint64_t)1 << (b + f));
	}
	return WHEELSIZE;
}

/*
 * How many ticks from cc_ticks the wheel first has work: the tick
 * that moves the first busy bucket.  0 if none within 2^31 ticks.
 */
static u_int
callout_wheel_next(struct callout_cpu *cc)
{
	u_int wheel, first, j, cur = cc->cc_ticks;
	uint64_t dist, best = UINT64_MAX;

	for (wheel = 0; wheel < BUCKETS / WHEELSIZE; wheel++) {
		u_int shift = wheel * WHEELBITS;

		/* The first tick past cur that moves this wheel. */
		first = wheel == 0 ? cur + 1 : ((cur >> shift) + 1) << shift;
		j = callout_wheel_busy(cc, wheel, MASKWHEEL(wheel, first));
		if (j == WHEELSIZE)
			continue;
		dist = (uint64_t)(first - cur) + ((uint64_t)j << shift);
		best = MIN(best, dist);
	}
	return best > INT_MAX ? 0 : (u_int)best;
}

/*
 * cc's tick count by now, its hardclock stopped: every hardclock due
 * by now counts.  Then the buckets those ticks would have moved go to
 * the todo list.  Returns whether any did.  cc_lock held.
 */
static bool
callout_wheel_catchup(struct callout_cpu *cc, uint64_t now)
{
	u_int wheel, cur, target, first, step, n, j;
	uint64_t skipped;
	bool moved = false;

	KASSERT(mutex_owned(cc->cc_lock));
	KASSERT(cc->cc_tickless);
	if (now < cc->cc_idle_when)
		return false;
	skipped = (now - cc->cc_idle_when) / cc->cc_idle_period + 1;
	target = cc->cc_idle_ticks + (u_int)MIN(skipped, INT_MAX);
	cur = cc->cc_ticks;
	if ((int)(target - cur) <= 0)
		return false;
	for (wheel = 0; wheel < BUCKETS / WHEELSIZE; wheel++) {
		u_int shift = wheel * WHEELBITS;

		step = 1U << shift;
		first = wheel == 0 ? cur + 1 : ((cur >> shift) + 1) << shift;
		if ((int)(first - target) > 0)
			break;
		n = (target - first) / step + 1;
		for (j = 0; j < MIN(n, WHEELSIZE); j++) {
			u_int b = MASKWHEEL(wheel, first + j * step) +
			    wheel * WHEELSIZE;

			if ((cc->cc_busy[b / 64] &
			    ((uint64_t)1 << (b % 64))) == 0)
				continue;
			moved |= !CIRCQ_EMPTY(&cc->cc_wheel[b]);
			MOVEBUCKET(cc, wheel, first + j * step);
		}
	}
	cc->cc_ticks = target;
	return moved;
}

/* The time of tick t on tickless cc's old hardclock grid. */
static uint64_t
callout_tick_time(struct callout_cpu *cc, u_int t)
{
	int k = (int)(t - cc->cc_idle_ticks);

	return cc->cc_idle_when + (uint64_t)(MAX(k, 1) - 1) *
	    cc->cc_idle_period;
}

/*
 * Before cc's tick count is used: up to now if cc is stopped, and its
 * hardclock pulled in at once if that moved callouts to do.
 */
static inline void
callout_cpu_current(struct callout_cpu *cc)
{

	if (__predict_false(cc->cc_tickless) &&
	    callout_wheel_catchup(cc, callout_nsecuptime()))
		clockintr_hardclock_pull(cc->cc_cpu, 0);
}

/*
 * A tick callout went on stopped cc's todo list, due at tick t: wake
 * cc by then to sort it (Covered).
 */
static inline void
callout_todo_wake(struct callout_cpu *cc, u_int t)
{

	if (__predict_false(cc->cc_tickless))
		clockintr_hardclock_pull(cc->cc_cpu, callout_tick_time(cc, t));
}

/*
 * The idle loop, at splsched, about to wait: stop the hardclock until
 * the wheel next needs it, if allowed (clockintr_idle_enter).
 */
void
callout_idle_enter(struct cpu_info *ci)
{
	struct callout_cpu *cc = ci->ci_data.cpu_callout;
	uint64_t when, period;

	mutex_spin_enter(cc->cc_lock);
	if (!cc->cc_tickless && cc->cc_event_bound &&
	    CIRCQ_EMPTY(&cc->cc_todo) && cc->cc_active == NULL &&
	    clockintr_hardclock_stop(callout_wheel_next(cc), &when,
	    &period)) {
		cc->cc_tickless = true;
		cc->cc_idle_ticks = cc->cc_ticks;
		cc->cc_idle_when = when;
		cc->cc_idle_period = period;
	}
	mutex_spin_exit(cc->cc_lock);
}

/*
 * The CPU is awake: from its hardclock's own event (cr), or the idle
 * loop as it leaves.  Bring the wheel up to now, start the hardclock
 * again at the next period, and account for those skipped.
 */
void
callout_idle_exit(struct cpu_info *ci, struct clockrequest *cr)
{
	struct callout_cpu *cc = ci->ci_data.cpu_callout;
	uint64_t now, next, last, skipped;
	bool todo;

	KASSERT(ci == curcpu());
	mutex_spin_enter(cc->cc_lock);
	/* Its own event finds it stopped; else it would not tick again. */
	KASSERT(cr == NULL || cc->cc_tickless);
	if (!cc->cc_tickless) {
		mutex_spin_exit(cc->cc_lock);
		return;
	}
	now = callout_nsecuptime();
	(void)callout_wheel_catchup(cc, now);
	if (now < cc->cc_idle_when)
		next = cc->cc_idle_when;
	else
		next = cc->cc_idle_when + ((now - cc->cc_idle_when) /
		    cc->cc_idle_period + 1) * cc->cc_idle_period;
	cc->cc_tickless = false;
	todo = !CIRCQ_EMPTY(&cc->cc_todo);
	skipped = clockintr_hardclock_restart(next, cr);
	last = next - cc->cc_idle_period;
	mutex_spin_exit(cc->cc_lock);

	tick_restart(last, skipped);
	if (todo)
		softint_schedule(callout_sih);
}
#endif

/*
 * Check if the callout is currently running on an LWP that isn't curlwp.
 */
static inline bool __diagused
callout_running_somewhere_else(callout_impl_t *c, struct callout_cpu *cc)
{
	KASSERT(c->c_cpu == cc);

	return cc->cc_active == c && cc->cc_lwp != curlwp;
}

/*
 * Check if a soft interrupt on an LWP that isn't curlwp is running the
 * callout, or is done with it but has yet to take or to give up the
 * callout's lock: what callout_halt() waits for.  The callout stays on
 * the CPU meanwhile.
 */
static inline bool
callout_busy_somewhere_else(callout_impl_t *c, struct callout_cpu *cc)
{
	KASSERT(c->c_cpu == cc);

	return (cc->cc_active == c || cc->cc_leaving == c) &&
	    cc->cc_lwp != curlwp;
}

/*
 * The lock of a callout that has one: a mutex or a recursive mutex.
 */
static inline void
callout_lock_enter(u_int flags, void *lk)
{

	if ((flags & CALLOUT_RECMTX) != 0)
		recmutex_enter(lk);
	else
		mutex_enter(lk);
}

static inline void
callout_lock_exit(u_int flags, void *lk)
{

	if ((flags & CALLOUT_RECMTX) != 0)
		recmutex_exit(lk);
	else
		mutex_exit(lk);
}

static inline bool __diagused
callout_lock_owned(callout_impl_t *c)
{

	if ((c->c_flags & CALLOUT_RECMTX) != 0)
		return recmutex_owned(c->c_lock);
	return mutex_owned(c->c_lock);
}

/*
 * callout_cancel_exec:
 *
 *	The callout is not pending.  If its CPU's soft interrupt has
 *	taken it and is still on its way to the callout's lock, which
 *	the caller holds, see to it that the function is not called.
 *	Called with the callout lock held.
 */
static inline bool
callout_cancel_exec(callout_impl_t *c, struct callout_cpu *cc)
{

	KASSERT((c->c_flags & CALLOUT_LOCKED) != 0);
	KASSERT((c->c_flags & CALLOUT_PENDING) == 0);
	KASSERT(c->c_cpu == cc);
	KASSERT(callout_lock_owned(c));

	if (cc->cc_active != c || cc->cc_exec != CC_EXEC_WAIT)
		return false;
	KASSERT(cc->cc_lwp != curlwp);
	cc->cc_exec = CC_EXEC_CANCELLED;
	/*
	 * The soft interrupt no longer has the callout, which may be
	 * destroyed or freed once our caller gives up the lock.  It has
	 * still to take the lock, though, to find that it was cancelled:
	 * callout_halt() waits for that as well.
	 */
	cc->cc_active = NULL;
	cc->cc_leaving = c;
	c->c_flags &= ~(CALLOUT_FIRED | CALLOUT_INVOKING);
	return true;
}

/*
 * callout_startup:
 *
 *	Initialize the callout facility, called at system startup time.
 *	Do just enough to allow callouts to be safely registered.
 */
void
callout_startup(void)
{
	struct callout_cpu *cc;

	KASSERT(curcpu()->ci_data.cpu_callout == NULL);

	cc = &callout_cpu0;
	cc->cc_lock = mutex_obj_alloc(MUTEX_DEFAULT, IPL_SCHED);
	callout_cpu_init_lists(cc);
	curcpu()->ci_data.cpu_callout = cc;
}

/*
 * callout_init_cpu:
 *
 *	Per-CPU initialization.
 */
CTASSERT(sizeof(callout_impl_t) <= sizeof(callout_t));

void
callout_init_cpu(struct cpu_info *ci)
{
	struct callout_cpu *cc;

	if ((cc = ci->ci_data.cpu_callout) == NULL) {
		cc = kmem_zalloc(sizeof(*cc), KM_SLEEP);
		cc->cc_lock = mutex_obj_alloc(MUTEX_DEFAULT, IPL_SCHED);
		callout_cpu_init_lists(cc);
	} else {
		/* Boot CPU, one time only. */
		callout_sih = softint_establish(SOFTINT_CLOCK | SOFTINT_MPSAFE,
		    callout_softclock, NULL);
		if (callout_sih == NULL)
			panic("callout_init_cpu (2)");
	}

	sleepq_init(&cc->cc_sleepq);

	snprintf(cc->cc_name1, sizeof(cc->cc_name1), "late/%u",
	    cpu_index(ci));
	evcnt_attach_dynamic(&cc->cc_ev_late, EVCNT_TYPE_MISC,
	    NULL, "callout", cc->cc_name1);

	snprintf(cc->cc_name2, sizeof(cc->cc_name2), "wait/%u",
	    cpu_index(ci));
	evcnt_attach_dynamic(&cc->cc_ev_block, EVCNT_TYPE_MISC,
	    NULL, "callout", cc->cc_name2);

	cc->cc_cpu = ci;
	ci->ci_data.cpu_callout = cc;
}

/*
 * callout_init:
 *
 *	Initialize a callout structure.  This must be quick, so we fill
 *	only the minimum number of fields.
 */
void
callout_init(callout_t *cs, u_int flags)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	struct callout_cpu *cc;

	KASSERT((flags & ~CALLOUT_FLAGMASK) == 0);
	KASSERT((flags & CALLOUT_RETURNUNLOCKED) == 0);

	SDT_PROBE2(sdt, kernel, callout, init,  cs, flags);

	cc = curcpu()->ci_data.cpu_callout;
	c->c_func = NULL;
	c->c_magic = CALLOUT_MAGIC;
	if (__predict_true((flags & CALLOUT_MPSAFE) != 0 && cc != NULL)) {
		c->c_flags = flags;
		c->c_cpu = cc;
		return;
	}
	c->c_flags = flags | CALLOUT_BOUND;
	c->c_cpu = &callout_cpu0;
}

/*
 * callout_init_mtx, callout_init_recmutex:
 *
 *	Initialize a callout whose function is called with a mutex, or
 *	a recursive mutex, held.  The callout is scheduled and stopped
 *	with that lock held.  The function returns with the lock held,
 *	entered once, unless CALLOUT_RETURNUNLOCKED says that it
 *	releases the lock itself.  The kernel lock is not taken.
 */
static void
callout_init_lock(callout_t *cs, void *lk, u_int flags, u_int kind)
{
	callout_impl_t *c = (callout_impl_t *)cs;

	KASSERT(lk != NULL);
	KASSERT((flags & ~(CALLOUT_MPSAFE | CALLOUT_RETURNUNLOCKED)) == 0);

	callout_init(cs, CALLOUT_MPSAFE);
	c->c_lock = lk;
	c->c_flags |= kind | (flags & CALLOUT_RETURNUNLOCKED);
	/* A recursive mutex begins with its mutex. */
	LOCKDEBUG_CALLOUT(lk, true);
}

void
callout_init_mtx(callout_t *cs, kmutex_t *mtx, u_int flags)
{

	callout_init_lock(cs, mtx, flags, CALLOUT_MTX);
}

void
callout_init_recmutex(callout_t *cs, recmutex_t *rm, u_int flags)
{

	callout_init_lock(cs, rm, flags, CALLOUT_RECMTX);
}

/*
 * callout_destroy:
 *
 *	Destroy a callout structure.  The callout must be stopped.
 */
void
callout_destroy(callout_t *cs)
{
	callout_impl_t *c = (callout_impl_t *)cs;

	SDT_PROBE1(sdt, kernel, callout, destroy,  cs);

	KASSERTMSG(c->c_magic == CALLOUT_MAGIC,
	    "callout %p: c_magic (%#x) != CALLOUT_MAGIC (%#x)",
	    c, c->c_magic, CALLOUT_MAGIC);
	/*
	 * It's not necessary to lock in order to see the correct value
	 * of c->c_flags.  If the callout could potentially have been
	 * running, the current thread should have stopped it.
	 */
	KASSERTMSG((c->c_flags & CALLOUT_PENDING) == 0,
	    "pending callout %p: c_func (%p) c_flags (%#x) destroyed from %p",
	    c, c->c_func, c->c_flags, __builtin_return_address(0));
	KASSERTMSG(!callout_running_somewhere_else(c, c->c_cpu),
	    "running callout %p: c_func (%p) c_flags (%#x) destroyed from %p",
	    c, c->c_func, c->c_flags, __builtin_return_address(0));
	if ((c->c_flags & CALLOUT_LOCKED) != 0)
		LOCKDEBUG_CALLOUT(c->c_lock, false);
	c->c_magic = 0;
}

/*
 * callout_schedule_locked:
 *
 *	Schedule a callout to run.  The function and argument must
 *	already be set in the callout structure.  Must be called with
 *	callout_lock.
 */
static void
callout_schedule_locked(callout_impl_t *c, kmutex_t *lock, int to_ticks)
{
	struct callout_cpu *cc, *occ;
	int old_time;

	SDT_PROBE5(sdt, kernel, callout, schedule,
	    c, c->c_func, c->c_arg, c->c_flags, to_ticks);

	KASSERT(to_ticks >= 0);
	KASSERT(c->c_func != NULL);
	KASSERT((c->c_flags & CALLOUT_LOCKED) == 0 || callout_lock_owned(c));

	/* Initialize the time here, it won't change. */
	occ = c->c_cpu;
	c->c_flags &= ~(CALLOUT_FIRED | CALLOUT_INVOKING);

	/*
	 * If this timeout is already scheduled and now is moved
	 * earlier, reschedule it now.  Otherwise leave it in place
	 * and let it be rescheduled later.
	 */
	if ((c->c_flags & CALLOUT_PENDING) != 0) {
		/* Leave on existing CPU. */
		CALLOUT_CPU_CURRENT(occ);
		if (__predict_false((c->c_flags & CALLOUT_TIMED) != 0)) {
			/* From the time tree or the todo list to ticks. */
			callout_unlink(c);
			c->c_flags &= ~(CALLOUT_TIMED | CALLOUT_REALTIME);
			c->c_time = to_ticks + occ->cc_ticks;
			CIRCQ_INSERT(&c->c_list, &occ->cc_todo);
			CALLOUT_TODO_WAKE(occ, c->c_time);
			mutex_spin_exit(lock);
			return;
		}
		old_time = c->c_time;
		c->c_time = to_ticks + occ->cc_ticks;
		if (c->c_time - old_time < 0) {
			CIRCQ_REMOVE(&c->c_list);
			CIRCQ_INSERT(&c->c_list, &occ->cc_todo);
			CALLOUT_TODO_WAKE(occ, c->c_time);
		}
		mutex_spin_exit(lock);
		return;
	}

	/*
	 * The soft interrupt may have taken the callout for its old
	 * time and be waiting for the callout's lock, which we hold:
	 * that call is not to be made.
	 */
	if (__predict_false((c->c_flags & CALLOUT_LOCKED) != 0))
		(void)callout_cancel_exec(c, occ);
	c->c_flags &= ~(CALLOUT_TIMED | CALLOUT_REALTIME);

	/*
	 * A callout whose function is running stays with the CPU it
	 * runs on: that CPU's cc_active is all that says so, and
	 * callout_halt(), callout_destroy() and callout_active look
	 * for it only on the callout's CPU.  Moved, the callout could be
	 * halted and freed under its function, or run a second time
	 * beside it.  So does one whose soft interrupt has yet to pass
	 * the callout's lock (cc_leaving), for callout_halt().
	 */
	cc = curcpu()->ci_data.cpu_callout;
	if ((c->c_flags & CALLOUT_BOUND) != 0 || cc == occ ||
	    occ->cc_active == c || occ->cc_leaving == c ||
	    !mutex_tryenter(cc->cc_lock)) {
		/* Leave on existing CPU. */
		CALLOUT_CPU_CURRENT(occ);
		c->c_time = to_ticks + occ->cc_ticks;
		c->c_flags |= CALLOUT_PENDING;
		CIRCQ_INSERT(&c->c_list, &occ->cc_todo);
		CALLOUT_TODO_WAKE(occ, c->c_time);
	} else {
		/* Move to this CPU. */
		c->c_cpu = cc;
		CALLOUT_CPU_CURRENT(cc);
		c->c_time = to_ticks + cc->cc_ticks;
		c->c_flags |= CALLOUT_PENDING;
		CIRCQ_INSERT(&c->c_list, &cc->cc_todo);
		CALLOUT_TODO_WAKE(cc, c->c_time);
		mutex_spin_exit(cc->cc_lock);
		SDT_PROBE6(sdt, kernel, callout, migrate,
		    c, c->c_func, c->c_arg, c->c_flags,
		    occ->cc_cpu, cc->cc_cpu);
	}
	mutex_spin_exit(lock);
}

/*
 * callout_reset:
 *
 *	Reset a callout structure with a new function and argument, and
 *	schedule it to run.
 */
void
callout_reset(callout_t *cs, int to_ticks, void (*func)(void *), void *arg)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;

	KASSERT(c->c_magic == CALLOUT_MAGIC);
	KASSERT(func != NULL);

	lock = callout_lock(c);
	SDT_PROBE4(sdt, kernel, callout, setfunc,  cs, func, arg, c->c_flags);
	c->c_func = func;
	c->c_arg = arg;
	callout_schedule_locked(c, lock, to_ticks);
}

/*
 * callout_schedule:
 *
 *	Schedule a callout to run.  The function and argument must
 *	already be set in the callout structure.
 */
void
callout_schedule(callout_t *cs, int to_ticks)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;

	KASSERT(c->c_magic == CALLOUT_MAGIC);

	lock = callout_lock(c);
	callout_schedule_locked(c, lock, to_ticks);
}

/*
 * Schedule a callout for a time: not before when, nanoseconds of
 * uptime (callout_nsecuptime()), and by when + slack as far as the
 * timer goes.  Which CPU it goes to follows callout_schedule_locked().
 */
static void
callout_schedule_ns_locked(callout_impl_t *c, kmutex_t *lock, uint64_t when,
    uint64_t slack, bool realtime)
{
	struct callout_cpu *cc, *occ;
	const uint64_t rtwhen = when;
	uint64_t key;

	KASSERT(c->c_func != NULL);
	KASSERT((c->c_flags & CALLOUT_LOCKED) == 0 || callout_lock_owned(c));

	occ = c->c_cpu;
	c->c_flags &= ~(CALLOUT_FIRED | CALLOUT_INVOKING | CALLOUT_REALTIME);
	if (realtime) {
		c->c_flags |= CALLOUT_REALTIME;
		callout_rebase(occ);
		when = callout_rt2uptime(occ, rtwhen);
	}
	key = when + slack;
	if (key < when)
		key = UINT64_MAX;

	if ((c->c_flags & CALLOUT_PENDING) != 0) {
		/*
		 * On the todo list for a time that has passed: the soft
		 * interrupt looks at the time again when it takes it, so
		 * a later time can stay there.
		 */
		if ((c->c_flags & (CALLOUT_TIMED | CALLOUT_INTREE)) ==
		    CALLOUT_TIMED && when >= c->c_when) {
			c->c_when = when;
			c->c_key = key;
			mutex_spin_exit(lock);
			return;
		}
		callout_unlink(c);
		cc = occ;
	} else {
		if (__predict_false((c->c_flags & CALLOUT_LOCKED) != 0))
			(void)callout_cancel_exec(c, occ);
		/* As in callout_schedule_locked(). */
		cc = curcpu()->ci_data.cpu_callout;
		if ((c->c_flags & CALLOUT_BOUND) != 0 || cc == occ ||
		    occ->cc_active == c || occ->cc_leaving == c ||
		    !mutex_tryenter(cc->cc_lock)) {
			cc = occ;
		} else {
			c->c_cpu = cc;
			SDT_PROBE6(sdt, kernel, callout, migrate,
			    c, c->c_func, c->c_arg, c->c_flags,
			    occ->cc_cpu, cc->cc_cpu);
		}
	}

	if (realtime && cc != occ) {
		/* Keyed by the base of the CPU it goes to. */
		callout_rebase(cc);
		when = callout_rt2uptime(cc, rtwhen);
		key = when + slack;
		if (key < when)
			key = UINT64_MAX;
	}
	c->c_flags |= CALLOUT_PENDING | CALLOUT_TIMED;
	c->c_when = when;
	c->c_key = key;
	callout_tree_insert(cc, c);
	if (key < cc->cc_armed)
		callout_event_arm(cc, key);
	if (cc != occ)
		mutex_spin_exit(cc->cc_lock);
	mutex_spin_exit(lock);
}

void
callout_reset_ns(callout_t *cs, uint64_t when, uint64_t slack,
    void (*func)(void *), void *arg)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;

	KASSERT(c->c_magic == CALLOUT_MAGIC);
	KASSERT(func != NULL);

	lock = callout_lock(c);
	SDT_PROBE4(sdt, kernel, callout, setfunc,  cs, func, arg, c->c_flags);
	c->c_func = func;
	c->c_arg = arg;
	callout_schedule_ns_locked(c, lock, when, slack, false);
}

void
callout_schedule_ns(callout_t *cs, uint64_t when, uint64_t slack)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;

	KASSERT(c->c_magic == CALLOUT_MAGIC);

	lock = callout_lock(c);
	callout_schedule_ns_locked(c, lock, when, slack, false);
}

/*
 * As callout_reset_ns() and callout_schedule_ns(), for a time of a
 * clock: CLOCK_MONOTONIC, nanoseconds of uptime, or CLOCK_REALTIME,
 * nanoseconds since the Epoch, which runs when the realtime clock
 * reads when, should it be stepped meanwhile.
 */
void
callout_reset_clock(callout_t *cs, clockid_t clock, uint64_t when,
    uint64_t slack, void (*func)(void *), void *arg)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;

	KASSERT(c->c_magic == CALLOUT_MAGIC);
	KASSERT(func != NULL);
	KASSERT(clock == CLOCK_MONOTONIC || clock == CLOCK_REALTIME);

	lock = callout_lock(c);
	SDT_PROBE4(sdt, kernel, callout, setfunc,  cs, func, arg, c->c_flags);
	c->c_func = func;
	c->c_arg = arg;
	callout_schedule_ns_locked(c, lock, when, slack,
	    clock == CLOCK_REALTIME);
}

void
callout_schedule_clock(callout_t *cs, clockid_t clock, uint64_t when,
    uint64_t slack)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;

	KASSERT(c->c_magic == CALLOUT_MAGIC);
	KASSERT(clock == CLOCK_MONOTONIC || clock == CLOCK_REALTIME);

	lock = callout_lock(c);
	callout_schedule_ns_locked(c, lock, when, slack,
	    clock == CLOCK_REALTIME);
}

/*
 * Key cc's realtime callouts by the boot time as it is now (cc_lock
 * held): those that came due go to the head of the tree, and the CPU's
 * event is set by the head.  Callouts on the todo list are only moved;
 * the soft interrupt looks at their time when it takes them.
 */
static void
callout_rebase(struct callout_cpu *cc)
{
	struct callout_circq moved;
	callout_impl_t *c, *next;
	int64_t base, delta;

	KASSERT(mutex_owned(cc->cc_lock));
	base = callout_rtbase();
	delta = base - cc->cc_rtbase;
	if (delta == 0)
		return;
	cc->cc_rtbase = base;

	/* Off the tree, as their keys change. */
	CIRCQ_INIT(&moved);
	for (c = RB_TREE_MIN(&cc->cc_tree); c != NULL; c = next) {
		next = RB_TREE_NEXT(&cc->cc_tree, c);
		if ((c->c_flags & CALLOUT_REALTIME) == 0)
			continue;
		rb_tree_remove_node(&cc->cc_tree, c);
		c->c_flags &= ~CALLOUT_INTREE;
		CIRCQ_INSERT(&c->c_list, &moved);
	}
	for (c = CIRCQ_EMPTY(&cc->cc_todo) ? NULL : CIRCQ_FIRST(&cc->cc_todo);
	    c != NULL; c = CIRCQ_LAST(&c->c_list, &cc->cc_todo) ? NULL :
	    CIRCQ_NEXT(&c->c_list)) {
		if ((c->c_flags & CALLOUT_REALTIME) == 0)
			continue;
		c->c_when = callout_shift(c->c_when, delta);
		c->c_key = callout_shift(c->c_key, delta);
	}
	while (!CIRCQ_EMPTY(&moved)) {
		c = CIRCQ_FIRST(&moved);
		CIRCQ_REMOVE(&c->c_list);
		c->c_when = callout_shift(c->c_when, delta);
		c->c_key = callout_shift(c->c_key, delta);
		callout_tree_insert(cc, c);
	}
	callout_event_rearm(cc);
}

/* The realtime clock was stepped: rebase every CPU. */
void
callout_realtime_stepped(void)
{
	struct callout_cpu *cc;
	struct cpu_info *ci;
	CPU_INFO_ITERATOR cii;

	for (CPU_INFO_FOREACH(cii, ci)) {
		if ((cc = ci->ci_data.cpu_callout) == NULL)
			continue;
		mutex_spin_enter(cc->cc_lock);
		callout_rebase(cc);
		mutex_spin_exit(cc->cc_lock);
	}
}

/*
 * callout_stop:
 *
 *	Try to cancel a pending callout.  It may be too late: the callout
 *	could be running on another CPU.  If called from interrupt context,
 *	the callout could already be in progress at a lower priority.
 */
bool
callout_stop(callout_t *cs)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;
	bool expired;

	KASSERT(c->c_magic == CALLOUT_MAGIC);

	KASSERT((c->c_flags & CALLOUT_LOCKED) == 0 || callout_lock_owned(c));

	lock = callout_lock(c);

	if ((c->c_flags & CALLOUT_PENDING) != 0)
		callout_unlink(c);
	else if (__predict_false((c->c_flags & CALLOUT_LOCKED) != 0))
		(void)callout_cancel_exec(c, c->c_cpu);
	expired = ((c->c_flags & CALLOUT_FIRED) != 0);
	c->c_flags &= ~(CALLOUT_PENDING|CALLOUT_FIRED);

	SDT_PROBE5(sdt, kernel, callout, stop,
	    c, c->c_func, c->c_arg, c->c_flags, expired);

	mutex_spin_exit(lock);

	return expired;
}

/*
 * callout_halt:
 *
 *	Cancel a pending callout.  If in-flight, block until it completes.
 *	May not be called from a hard interrupt handler.  If the callout
 * 	can take locks, the caller of callout_halt() must not hold any of
 *	those locks, otherwise the two could deadlock.  If 'interlock' is
 *	non-NULL and we must wait for the callout to complete, it will be
 *	released and re-acquired before returning.
 *
 *	For a callout with a lock, 'interlock' may be that lock, entered
 *	once.  Then a call that the soft interrupt is about to make is
 *	prevented, and nothing is reported for it.
 */
bool
callout_halt(callout_t *cs, void *interlock)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;

	bool locked;

	KASSERT(c->c_magic == CALLOUT_MAGIC);
	KASSERT(!cpu_intr_p());

	/*
	 * Does the caller hold the callout's own lock?  A recursive
	 * mutex must have been entered once: it is given up to wait.
	 */
	locked = (c->c_flags & CALLOUT_LOCKED) != 0 &&
	    interlock == c->c_lock;
	if (__predict_false(locked)) {
		KASSERT(callout_lock_owned(c));
		KASSERT((c->c_flags & CALLOUT_RECMTX) == 0 ||
		    !recmutex_recursed(c->c_lock));
	} else {
		KASSERT(interlock == NULL || mutex_owned(interlock));
		/*
		 * Not with the callout's own lock held and not named: the
		 * soft interrupt would wait for the lock, and we for it.
		 */
		KASSERT((c->c_flags & CALLOUT_LOCKED) == 0 ||
		    !callout_lock_owned(c));
	}

	/* Fast path. */
	lock = callout_lock(c);
	SDT_PROBE4(sdt, kernel, callout, halt,
	    c, c->c_func, c->c_arg, c->c_flags);
	if ((c->c_flags & CALLOUT_PENDING) != 0)
		callout_unlink(c);
	else if (__predict_false(locked))
		(void)callout_cancel_exec(c, c->c_cpu);
	c->c_flags &= ~(CALLOUT_PENDING|CALLOUT_FIRED);
	if (__predict_false(callout_busy_somewhere_else(c, c->c_cpu))) {
		if (locked)
			return callout_wait_locked(c, lock);
		callout_wait(c, interlock, lock);
		return true;
	}
	SDT_PROBE5(sdt, kernel, callout, halt__done,
	    c, c->c_func, c->c_arg, c->c_flags, /*expired*/false);
	mutex_spin_exit(lock);
	return false;
}

/*
 * callout_wait:
 *
 *	Slow path for callout_halt().  Deliberately marked __noinline to
 *	prevent unneeded overhead in the caller.
 */
static void __noinline
callout_wait(callout_impl_t *c, void *interlock, kmutex_t *lock)
{
	struct callout_cpu *cc;
	struct lwp *l;
	kmutex_t *relock;
	int nlocks;

	l = curlwp;
	relock = NULL;
	for (;;) {
		/*
		 * At this point we know the callout is not pending, but it
		 * could be running on a CPU somewhere.  That can be curcpu
		 * in a few cases:
		 *
		 * - curlwp is a higher priority soft interrupt
		 * - the callout blocked on a lock and is currently asleep
		 * - the callout itself has called callout_halt() (nice!)
		 */
		cc = c->c_cpu;
		if (__predict_true(!callout_busy_somewhere_else(c, cc)))
			break;

		/* It's running - need to wait for it to complete. */
		if (interlock != NULL) {
			/*
			 * Avoid potential scheduler lock order problems by
			 * dropping the interlock without the callout lock
			 * held; then retry.
			 */
			mutex_spin_exit(lock);
			mutex_exit(interlock);
			relock = interlock;
			interlock = NULL;
		} else {
			/* XXX Better to do priority inheritance. */
			KASSERT(l->l_wchan == NULL);
			cc->cc_nwait++;
			cc->cc_ev_block.ev_count++;
			nlocks = sleepq_enter(&cc->cc_sleepq, l, cc->cc_lock);
			sleepq_enqueue(&cc->cc_sleepq, cc, "callout",
			    &callout_syncobj, false);
			sleepq_block(0, false, &callout_syncobj, nlocks);
		}

		/*
		 * Re-lock the callout and check the state of play again.
		 * It's a common design pattern for callouts to re-schedule
		 * themselves so put a stop to it again if needed.
		 */
		lock = callout_lock(c);
		if ((c->c_flags & CALLOUT_PENDING) != 0)
			callout_unlink(c);
		c->c_flags &= ~(CALLOUT_PENDING|CALLOUT_FIRED);
	}

	SDT_PROBE5(sdt, kernel, callout, halt__done,
	    c, c->c_func, c->c_arg, c->c_flags, /*expired*/true);

	mutex_spin_exit(lock);
	if (__predict_false(relock != NULL))
		mutex_enter(relock);
}

/*
 * callout_wait_locked:
 *
 *	Slow path for callout_halt() by a caller that holds the lock of
 *	a callout that has one.  The callout is not pending, and a soft
 *	interrupt on its way to the lock has been cancelled; it still
 *	has to get the lock to find that out, or its function is
 *	running without the lock (CALLOUT_RETURNUNLOCKED).  Give the
 *	lock up, wait, and stop the callout again with the lock held,
 *	so that each stop is as sure as the first.  Returns true if a
 *	function was running.
 */
static bool __noinline
callout_wait_locked(callout_impl_t *c, kmutex_t *lock)
{
	struct callout_cpu *cc;
	struct lwp *l;
	void *lk;
	u_int lkflags;
	bool ran;
	int nlocks;

	l = curlwp;
	lk = c->c_lock;
	lkflags = c->c_flags & CALLOUT_LOCKED;
	ran = false;
	for (;;) {
		cc = c->c_cpu;
		if (__predict_true(!callout_busy_somewhere_else(c, cc)))
			break;
		KASSERT(cc->cc_active != c || cc->cc_exec != CC_EXEC_WAIT);
		if (cc->cc_active == c && cc->cc_exec == CC_EXEC_RUNNING)
			ran = true;

		/*
		 * As in callout_wait(), the lock is released without
		 * the callout lock held.
		 */
		mutex_spin_exit(lock);
		callout_lock_exit(lkflags, lk);

		lock = callout_lock(c);
		cc = c->c_cpu;
		if (callout_busy_somewhere_else(c, cc)) {
			KASSERT(l->l_wchan == NULL);
			cc->cc_nwait++;
			cc->cc_ev_block.ev_count++;
			nlocks = sleepq_enter(&cc->cc_sleepq, l, cc->cc_lock);
			sleepq_enqueue(&cc->cc_sleepq, cc, "callout",
			    &callout_syncobj, false);
			sleepq_block(0, false, &callout_syncobj, nlocks);
		} else
			mutex_spin_exit(lock);

		/* Someone may have scheduled it meanwhile. */
		callout_lock_enter(lkflags, lk);
		lock = callout_lock(c);
		if ((c->c_flags & CALLOUT_PENDING) != 0)
			callout_unlink(c);
		else
			(void)callout_cancel_exec(c, c->c_cpu);
		c->c_flags &= ~(CALLOUT_PENDING|CALLOUT_FIRED);
	}

	SDT_PROBE5(sdt, kernel, callout, halt__done,
	    c, c->c_func, c->c_arg, c->c_flags, /*expired*/ran);

	mutex_spin_exit(lock);
	return ran;
}

/*
 * callout_lock_held:
 *
 *	True if the callout has a lock (callout_init_mtx(),
 *	callout_init_recmutex()) and the caller holds it.  For code
 *	that is handed a callout and has to choose between what a
 *	holder of the lock may do (callout_stop() is exact) and what
 *	only others may (callout_halt() without the lock).
 */
bool
callout_lock_held(callout_t *cs)
{
	callout_impl_t *c = (callout_impl_t *)cs;

	KASSERT(c->c_magic == CALLOUT_MAGIC);

	return (c->c_flags & CALLOUT_LOCKED) != 0 && callout_lock_owned(c);
}

/*
 * callout_lock_barrier:
 *
 *	Wait until no soft interrupt has the lock 'lk' to take or to
 *	give up for a callout that it took before now.  For the owner
 *	of a lock whose callouts are all stopped, and some of them
 *	freed after callout_stop() so that callout_halt() cannot wait
 *	for them: when this returns the lock may be destroyed.  The
 *	caller does not hold the lock, and may sleep.
 */
void
callout_lock_barrier(void *lk)
{
	struct callout_cpu *cc;
	struct cpu_info *ci;
	CPU_INFO_ITERATOR cii;
	struct lwp *l = curlwp;
	int nlocks;

	KASSERT(!cpu_intr_p());
	KASSERT(!cpu_softintr_p());

	for (CPU_INFO_FOREACH(cii, ci)) {
		cc = ci->ci_data.cpu_callout;
		mutex_spin_enter(cc->cc_lock);
		while (cc->cc_exec_lock == lk) {
			KASSERT(cc->cc_lwp != l);
			/*
			 * The soft interrupt wants the lock or holds it:
			 * a caller who held it would wait for ever.
			 */
			KASSERTMSG(cc->cc_exec_recmtx ? !recmutex_owned(lk) :
			    !mutex_owned(lk),
			    "callout_lock_barrier: lock %p held", lk);
			KASSERT(l->l_wchan == NULL);
			cc->cc_nwait++;
			cc->cc_ev_block.ev_count++;
			nlocks = sleepq_enter(&cc->cc_sleepq, l, cc->cc_lock);
			sleepq_enqueue(&cc->cc_sleepq, cc, "callout",
			    &callout_syncobj, false);
			sleepq_block(0, false, &callout_syncobj, nlocks);
			mutex_spin_enter(cc->cc_lock);
		}
		mutex_spin_exit(cc->cc_lock);
	}
}

#ifdef notyet
/*
 * callout_bind:
 *
 *	Bind a callout so that it will only execute on one CPU.
 *	The callout must be stopped, and must be MPSAFE.
 *
 *	XXX Disabled for now until it is decided how to handle
 *	offlined CPUs.  We may want weak+strong binding.
 */
void
callout_bind(callout_t *cs, struct cpu_info *ci)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	struct callout_cpu *cc;
	kmutex_t *lock;

	KASSERT((c->c_flags & CALLOUT_PENDING) == 0);
	KASSERT(c->c_cpu->cc_active != c);
	KASSERT(c->c_magic == CALLOUT_MAGIC);
	KASSERT((c->c_flags & CALLOUT_MPSAFE) != 0);

	lock = callout_lock(c);
	cc = ci->ci_data.cpu_callout;
	c->c_flags |= CALLOUT_BOUND;
	if (c->c_cpu != cc) {
		/*
		 * Assigning c_cpu effectively unlocks the callout
		 * structure, as we don't hold the new CPU's lock.
		 * Issue memory barrier to prevent accesses being
		 * reordered.
		 */
		membar_exit();
		c->c_cpu = cc;
	}
	mutex_spin_exit(lock);
}
#endif

void
callout_setfunc(callout_t *cs, void (*func)(void *), void *arg)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;

	KASSERT(c->c_magic == CALLOUT_MAGIC);
	KASSERT(func != NULL);

	lock = callout_lock(c);
	SDT_PROBE4(sdt, kernel, callout, setfunc,  cs, func, arg, c->c_flags);
	c->c_func = func;
	c->c_arg = arg;
	mutex_spin_exit(lock);
}

bool
callout_expired(callout_t *cs)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;
	bool rv;

	KASSERT(c->c_magic == CALLOUT_MAGIC);

	lock = callout_lock(c);
	rv = ((c->c_flags & CALLOUT_FIRED) != 0);
	mutex_spin_exit(lock);

	return rv;
}

bool
callout_active(callout_t *cs)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;
	bool rv;

	KASSERT(c->c_magic == CALLOUT_MAGIC);

	lock = callout_lock(c);
	rv = ((c->c_flags & (CALLOUT_PENDING|CALLOUT_FIRED)) != 0);
	mutex_spin_exit(lock);

	return rv;
}

bool
callout_pending(callout_t *cs)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;
	bool rv;

	KASSERT(c->c_magic == CALLOUT_MAGIC);

	lock = callout_lock(c);
	rv = ((c->c_flags & CALLOUT_PENDING) != 0);
	mutex_spin_exit(lock);

	return rv;
}

bool
callout_invoking(callout_t *cs)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;
	bool rv;

	KASSERT(c->c_magic == CALLOUT_MAGIC);

	lock = callout_lock(c);
	rv = ((c->c_flags & CALLOUT_INVOKING) != 0);
	mutex_spin_exit(lock);

	return rv;
}

void
callout_ack(callout_t *cs)
{
	callout_impl_t *c = (callout_impl_t *)cs;
	kmutex_t *lock;

	KASSERT(c->c_magic == CALLOUT_MAGIC);

	lock = callout_lock(c);
	c->c_flags &= ~CALLOUT_INVOKING;
	mutex_spin_exit(lock);
}

/*
 * callout_hardclock:
 *
 *	Called from hardclock() once every tick.  We schedule a soft
 *	interrupt if there is work to be done.
 */
void
callout_hardclock(void)
{
	struct callout_cpu *cc;
	int needsoftclock, ticks;

	cc = curcpu()->ci_data.cpu_callout;
	mutex_spin_enter(cc->cc_lock);

	ticks = ++cc->cc_ticks;

	MOVEBUCKET(cc, 0, ticks);
	if (MASKWHEEL(0, ticks) == 0) {
		MOVEBUCKET(cc, 1, ticks);
		if (MASKWHEEL(1, ticks) == 0) {
			MOVEBUCKET(cc, 2, ticks);
			if (MASKWHEEL(2, ticks) == 0)
				MOVEBUCKET(cc, 3, ticks);
		}
	}

	needsoftclock = !CIRCQ_EMPTY(&cc->cc_todo);

	/* Time callouts, where no clockintr event takes them. */
	if (__predict_false(RB_TREE_MIN(&cc->cc_tree) != NULL)) {
#ifndef _RUMPKERNEL
		if (!cc->cc_event_bound || !clockintr_active())
#endif
		if (callout_tree_take_due(cc, callout_nsecuptime()))
			needsoftclock = true;
	}
	mutex_spin_exit(cc->cc_lock);

	if (needsoftclock)
		softint_schedule(callout_sih);
}

/*
 * callout_softclock:
 *
 *	Soft interrupt handler, scheduled above if there is work to
 * 	be done.  Callouts are made in soft interrupt context.
 */
/*
 * callout_softclock_locked:
 *
 *	Call the function of a callout that has a lock, unless the
 *	callout was stopped or given a new time while we waited for
 *	the lock.  cc_exec is CC_EXEC_WAIT and the callout lock is not
 *	held.  The callout may be freed once it is cancelled: only its
 *	lock is used.
 */
static void __noinline
callout_softclock_locked(struct callout_cpu *cc, callout_impl_t *c, void *lk,
    void (*func)(void *), void *arg, u_int flags)
{

	callout_lock_enter(flags, lk);
	if (cc->cc_exec == CC_EXEC_CANCELLED) {
		callout_lock_exit(flags, lk);
		return;
	}
	KASSERT(cc->cc_exec == CC_EXEC_WAIT);
	cc->cc_exec = CC_EXEC_RUNNING;

	SDT_PROBE4(sdt, kernel, callout, entry,  c, func, arg, flags);
	(*func)(arg);
	SDT_PROBE4(sdt, kernel, callout, return,  c, func, arg, flags);

	if ((flags & CALLOUT_RETURNUNLOCKED) != 0)
		return;
	/* As it was entered: once. */
	KASSERTMSG((flags & CALLOUT_RECMTX) == 0 ||
	    (recmutex_owned(lk) && !recmutex_recursed(lk)),
	    "callout %p func %p returned with its lock recursed or released",
	    c, func);
	KASSERTMSG((flags & CALLOUT_MTX) == 0 || mutex_owned(lk),
	    "callout %p func %p released its lock", c, func);

	/*
	 * Done with the callout before the lock is given up, so that
	 * whoever takes the lock next and stops the callout may destroy
	 * it.  We still hold the lock: callout_halt() waits until we
	 * have left.
	 */
	mutex_spin_enter(cc->cc_lock);
	cc->cc_active = NULL;
	cc->cc_leaving = c;
	mutex_spin_exit(cc->cc_lock);
	callout_lock_exit(flags, lk);
}

static void
callout_softclock(void *v)
{
	callout_impl_t *c;
	struct callout_cpu *cc;
	void (*func)(void *);
	void *arg;
	int count, ticks, delta;
	uint64_t now;
	u_int flags;
	void *lk;
	lwp_t *l;

	l = curlwp;
	KASSERT(l->l_cpu == curcpu());
	cc = l->l_cpu->ci_data.cpu_callout;

	mutex_spin_enter(cc->cc_lock);
	cc->cc_lwp = l;
	now = callout_nsecuptime();
#ifndef _RUMPKERNEL
	/* An interrupt on a stopped CPU: its ticks by now first. */
	if (__predict_false(cc->cc_tickless))
		(void)callout_wheel_catchup(cc, now);
#endif
	(void)callout_tree_take_due(cc, now);
	while (!CIRCQ_EMPTY(&cc->cc_todo)) {
		c = CIRCQ_FIRST(&cc->cc_todo);
		KASSERT(c->c_magic == CALLOUT_MAGIC);
		KASSERT(c->c_func != NULL);
		KASSERT(c->c_cpu == cc);
		KASSERT((c->c_flags & CALLOUT_PENDING) != 0);
		KASSERT((c->c_flags & CALLOUT_FIRED) == 0);
		CIRCQ_REMOVE(&c->c_list);

		/*
		 * If due run it, otherwise put it back: a time callout
		 * on the tree, a tick callout into the right bucket.
		 */
		if (__predict_false((c->c_flags & CALLOUT_TIMED) != 0)) {
			if (c->c_when > now) {
				callout_tree_insert(cc, c);
				continue;
			}
		} else {
			ticks = cc->cc_ticks;
			delta = (int)((unsigned)c->c_time - (unsigned)ticks);
			if (delta > 0) {
				struct callout_circq *b =
				    BUCKET(cc, delta, c->c_time);

				CIRCQ_INSERT(&c->c_list, b);
#if !defined(_RUMPKERNEL)
				callout_bucket_mark(cc, b - cc->cc_wheel);
#endif
				continue;
			}
			if (delta < 0)
				cc->cc_ev_late.ev_count++;
		}
		/* NoEarly (tests/models/kern/CalloutTime.tla). */
		KASSERT((c->c_flags & CALLOUT_TIMED) == 0 || c->c_when <= now);

		c->c_flags = (c->c_flags & ~CALLOUT_PENDING) |
		    (CALLOUT_FIRED | CALLOUT_INVOKING);
		func = c->c_func;
		arg = c->c_arg;
		cc->cc_active = c;
		flags = c->c_flags;
		KASSERT(func != NULL);

		/*
		 * One test for the common kind: no kernel lock, and no
		 * lock of its own.
		 */
		if (__predict_true((flags & (CALLOUT_MPSAFE | CALLOUT_LOCKED))
		    == CALLOUT_MPSAFE)) {
			mutex_spin_exit(cc->cc_lock);
			SDT_PROBE4(sdt, kernel, callout, entry,
			    c, func, arg, flags);
			(*func)(arg);
			SDT_PROBE4(sdt, kernel, callout, return,
			    c, func, arg, flags);
		} else if ((flags & CALLOUT_LOCKED) != 0) {
			lk = c->c_lock;
			cc->cc_exec = CC_EXEC_WAIT;
			cc->cc_exec_lock = lk;
			cc->cc_exec_recmtx = (flags & CALLOUT_RECMTX) != 0;
			mutex_spin_exit(cc->cc_lock);
			callout_softclock_locked(cc, c, lk, func, arg, flags);
		} else {
			mutex_spin_exit(cc->cc_lock);
			SDT_PROBE4(sdt, kernel, callout, entry,
			    c, func, arg, flags);
			KERNEL_LOCK(1, NULL);
			(*func)(arg);
			KERNEL_UNLOCK_ONE(NULL);
			SDT_PROBE4(sdt, kernel, callout, return,
			    c, func, arg, flags);
		}
		KASSERTMSG(l->l_blcnt == 0,
		    "callout %p func %p leaked %d biglocks",
		    c, func, l->l_blcnt);
		mutex_spin_enter(cc->cc_lock);

		/*
		 * We can't touch 'c' here because it might be
		 * freed already.  If LWPs waiting for callout
		 * to complete, awaken them.
		 */
		cc->cc_active = NULL;
		cc->cc_leaving = NULL;
		cc->cc_exec_lock = NULL;
		if ((count = cc->cc_nwait) != 0) {
			cc->cc_nwait = 0;
			/* sleepq_wake() drops the lock. */
			sleepq_wake(&cc->cc_sleepq, cc, count, cc->cc_lock);
			mutex_spin_enter(cc->cc_lock);
		}
	}
	callout_event_rearm(cc);
	cc->cc_lwp = NULL;
	mutex_spin_exit(cc->cc_lock);
}
#endif /* !CRASH */

#ifdef DDB
static void
db_show_callout_bucket(struct callout_cpu *cc, struct callout_circq *kbucket,
    struct callout_circq *bucket)
{
	callout_impl_t *c, ci;
	db_expr_t offset;
	const char *name;
	static char question[] = "?";
	int b;

	if (CIRCQ_LAST(bucket, kbucket))
		return;

	for (c = CIRCQ_FIRST(bucket); /*nothing*/; c = CIRCQ_NEXT(&c->c_list)) {
		db_read_bytes((db_addr_t)c, sizeof(ci), (char *)&ci);
		c = &ci;
		db_find_sym_and_offset((db_addr_t)(intptr_t)c->c_func, &name,
		    &offset);
		name = name ? name : question;
		b = (bucket - cc->cc_wheel);
		if (b < 0)
			b = -WHEELSIZE;
		db_printf("%9d %2d/%-4d %16lx  %s\n",
		    c->c_time - cc->cc_ticks, b / WHEELSIZE, b,
		    (u_long)c->c_arg, name);
		if (CIRCQ_LAST(&c->c_list, kbucket))
			break;
	}
}

void
db_show_callout(db_expr_t addr, bool haddr, db_expr_t count, const char *modif)
{
	struct callout_cpu *cc;
	struct cpu_info *ci;
	int b;

#ifndef CRASH
	db_printf("hardclock_ticks now: %d\n", getticks());
#endif
	db_printf("    ticks  wheel               arg  func\n");

	/*
	 * Don't lock the callwheel; all the other CPUs are paused
	 * anyhow, and we might be called in a circumstance where
	 * some other CPU was paused while holding the lock.
	 */
	for (ci = db_cpu_first(); ci != NULL; ci = db_cpu_next(ci)) {
		db_read_bytes((db_addr_t)ci +
		    offsetof(struct cpu_info, ci_data.cpu_callout),
		    sizeof(cc), (char *)&cc);
		db_read_bytes((db_addr_t)cc, sizeof(ccb), (char *)&ccb);
		db_show_callout_bucket(&ccb, &cc->cc_todo, &ccb.cc_todo);
	}
	for (b = 0; b < BUCKETS; b++) {
		for (ci = db_cpu_first(); ci != NULL; ci = db_cpu_next(ci)) {
			db_read_bytes((db_addr_t)ci +
			    offsetof(struct cpu_info, ci_data.cpu_callout),
			    sizeof(cc), (char *)&cc);
			db_read_bytes((db_addr_t)cc, sizeof(ccb), (char *)&ccb);
			db_show_callout_bucket(&ccb, &cc->cc_wheel[b],
			    &ccb.cc_wheel[b]);
		}
	}
}
#endif /* DDB */
