/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Homes: which last level cache a program runs best on, found by trying.
 *
 * CPUs with different caches or clocks suit different programs, and which
 * suits one can't be told from what it does where it is: a program that
 * misses little in a large cache may miss a lot in a small one.  So a
 * program that has run for a while is moved to another group of CPUs for a
 * moment and back.  What it got done there and at home, before and after,
 * decides; see kern_progress.c.  Its home (p_home) is then the group that
 * did clearly better, or without a clear difference the one it was in.
 * Only from a small cache to a larger one there is a hint before the first
 * trial, see home_guess().
 *
 * The scheduler only prefers the home, see sched_home() in kern_runq.c: no
 * thread waits for it while another CPU is idle, and affinity, processor
 * sets and CPUs that are offline come first.
 *
 * The rules, from the model in tests/models/kern/SchedFit.tla:
 *
 * - One trial at a time, and what counts is the sum over all programs that
 *   are running: if each only looked at itself, two could chase each other
 *   from group to group for ever.
 * - Compare with before and after, as programs change what they do, and
 *   do that again until chance is ruled out.  What chance does is known:
 *   the same comparison is made all the time while nothing moves.
 * - Trials begin at random, and so do their parts.  Programs have rhythms,
 *   and one in step with the trials would look like a gain each time.
 * - What counts is the work by the clock on the wall.  Threads that wait
 *   for each other or for a CPU may do more in each cycle, and yet less.
 * - The gain must be larger than the noise by a margin.
 * - A trial ends by the clock, whatever the program does.
 * - If a program comes or goes meanwhile, or the CPUs that one may use
 *   change, or the program wasn't where it was sent, the trial says
 *   nothing.
 *
 * While it isn't settled a program stays, together, where things went
 * better so far, if that is more than nothing: where it began was a guess
 * as well.  Trials go on from there, the other way round.  If it can't be
 * there it is soon free to go again.
 *
 * Only programs that keep a few CPUs busy, all in one group, are tried.
 * One with threads for more than half of the cores of a group is left
 * alone, and so is each program if groups have one core only.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/bitops.h>
#include <sys/condvar.h>
#include <sys/cprng.h>
#include <sys/cpu.h>
#include <sys/evcnt.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/progress.h>
#include <sys/pset.h>
#include <sys/resourcevar.h>
#include <sys/sched.h>
#include <sys/sdt.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#ifdef MULTIPROCESSOR

#define	HOME_SCAN	100	/* ms: look for a program to try, about */
#define	HOME_IDLE	1000	/* ms: the same while no program is busy */
#define	HOME_WINDOW	50	/* ms: measure */
#define	HOME_SETTLE	20	/* ms: fill the cache before that, or more */
#define	HOME_FIRST	150	/* ms of CPU time before the first trial */
#define	HOME_AGAIN	2	/* s: to the next one if that said nothing */
#define	HOME_SOON	400	/* ms, for each so far: while undecided */
#define	HOME_WAIT	4	/* s: to the next one after that; it doubles */
#define	HOME_MAXWAIT	64	/* s */
#define	HOME_MARGIN	3	/* %: a smaller gain is none */
#define	HOME_WORTH	20	/* %: if this wouldn't show, don't try */
#define	HOME_NOTES	32	/* changes of speed to remember */
#define	HOME_ROUNDS	8	/* trials at most to decide */
#define	HOME_MISS	250	/* cycles lost for a line from memory */

/* See home_guess().  In percent of the time the program runs. */
#define	HOME_LOOKS	1000	/* ms: for so long before the first trial */
#define	HOME_DOUBT	2	/* a smaller gain speaks against it */
#define	HOME_MOST	10	/* a larger one counts as this */
#define	HOME_CLEAR	25	/* the sum that is enough */

/* What was measured, relative to the first window, is a fixed point number. */
#define	HOME_ONE	(1 << 16)
#define	HOME_CPU	256	/* the weight of one busy CPU */
#define	HOME_LEAST	(HOME_ONE / 500)	/* it is never less unsure */
#define	HOME_ANY	(HOME_ONE / 10)	/* what programs may do, unseen */
#define	HOME_ODD	(HOME_CPU / 4)	/* may come, go or change */
#define	HOME_AWAY	50	/* scans until a home is given up */
#define	HOME_UNSURE	3	/* the same if no trial has shown it */

/* A trial. */
struct trial {
	struct proc	*t_proc;	/* only to compare with */
	pid_t		t_pid;
	const struct cpu_llc *t_here;	/* where it runs */
	const struct cpu_llc *t_there;	/* where it is to try */
	u_int		t_gen;		/* home_gen at the start */
	u_int		t_ticks;	/* length of a window */
	u_int		t_total;	/* weight of all programs */
	u_int		t_busy;		/* that of this one */
	uint64_t	t_noise;	/* what the others add by chance */
};

static kmutex_t		home_lock;	/* home_on, for home_cv */
static kcondvar_t	home_cv;
static u_int		home_on;
static struct lwp	*home_lwp;
static volatile u_int	home_gen;	/* see sched_home_restricted() */
static u_int		home_serial;	/* number of the trial */
static u_int		home_look;	/* number of the scan */
static bool		home_quiet;	/* it found no busy program */
static u_int		*home_next;	/* per group: see sched_fetch() */

/* How fast the CPUs of a group are. */
static struct home_clock {
	uint64_t	hc_act;		/* progress_clock() at the last look */
	uint64_t	hc_ref;
	u_int		hc_rate;	/* cycles in 1024 of constant rate, or 0 */
}			*home_clock;	/* per group */

static struct evcnt home_ev_trial =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "trials");
static struct evcnt home_ev_moved =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "better there");
static struct evcnt home_ev_stayed =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "better here");
static struct evcnt home_ev_void =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "void");
static struct evcnt home_ev_guessed =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "guessed");
static struct evcnt home_ev_left =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "given up");
EVCNT_ATTACH_STATIC(home_ev_trial);
EVCNT_ATTACH_STATIC(home_ev_moved);
EVCNT_ATTACH_STATIC(home_ev_stayed);
EVCNT_ATTACH_STATIC(home_ev_void);
EVCNT_ATTACH_STATIC(home_ev_guessed);
EVCNT_ATTACH_STATIC(home_ev_left);

/*
 * The CPUs that somebody may use have changed.
 */
void
sched_home_restricted(void)
{

	atomic_inc_uint(&home_gen);
}

static uint64_t
home_ticks(struct proc *p)
{
	uint64_t n;

	mutex_spin_enter(&p->p_stmutex);
	n = p->p_uticks + p->p_sticks;
	mutex_spin_exit(&p->p_stmutex);
	return n;
}

/*
 * The process executes a new program.
 */
void
sched_home_exec(struct proc *p)
{

	KASSERT(mutex_owned(p->p_lock));

	atomic_store_relaxed(&p->p_home, NULL);
	memset(&p->p_fit, 0, sizeof(p->p_fit));
	p->p_fit.sf_first = p->p_fit.sf_scan = home_ticks(p);
}

static void
home_anew(void)
{

	memset(home_next, 0, cpu_nllc * sizeof(home_next[0]));
}

static u_int
home_ms2ticks(u_int ms)
{

	return MAX(ms * (stathz != 0 ? stathz : hz) / 1000, 1);
}

static int
home_ms(u_int ms)
{

	return MAX(mstohz(ms), 1);
}

/*
 * A time from half of "ms" to one and a half.
 */
static u_int
home_about(u_int ms)
{

	return ms / 2 + cprng_fast32() % (ms + 1);
}

/*
 * To settle after a move, and then until chance starts the next window.
 */
static int
home_settle(void)
{

	return home_ms(HOME_SETTLE + cprng_fast32() % HOME_WINDOW);
}

/*
 * Cores of a group that are for everyone: all, or those that are idle.
 */
static u_int
home_cores(const struct cpu_llc *llc, bool idle)
{
	const struct cpu_info *ci;
	uint32_t map;
	u_int slot, n = 0;

	for (slot = 0; slot < llc->llc_nslot; slot++) {
		if ((ci = llc->llc_cpu[slot]) == NULL ||
		    (llc->llc_core[slot] & (CPU_LLC_BIT(slot) - 1)) != 0 ||
		    ci->ci_schedstate.spc_psid != PS_NONE ||
		    (atomic_load_relaxed(&ci->ci_schedstate.spc_flags) &
		    SPCF_OFFLINE) != 0)
			continue;
		map = atomic_load_relaxed(&llc->llc_idle[CPU_LLC_WORD(slot)]);
		if (!idle || (llc->llc_core[slot] & ~map) == 0)
			n++;
	}
	return n;
}

/*
 * Set the home of a process and bring those of its LWPs there that run
 * elsewhere, if there is room.  The others come when they wake up.  All
 * that are sent somewhere since home_next was cleared get different cores.
 */
static void
home_move(struct proc *p, const struct cpu_llc *home,
    const struct cpu_llc *where)
{
	struct lwp *l;

	KASSERT(mutex_owned(p->p_lock));

	atomic_store_release(&p->p_home, home);
	if (where == NULL)
		return;
	LIST_FOREACH(l, &p->p_lwps, l_sibling)
		sched_fetch(l, where, &home_next[where->llc_index]);
}

/*
 * The group that all running LWPs of a process are in.  NULL if there is
 * no such, or if one of the LWPs isn't free to go elsewhere.
 */
static const struct cpu_llc *
home_current(struct proc *p)
{
	const struct cpu_llc *llc = NULL, *one;
	struct lwp *l;
	bool ok = true;

	LIST_FOREACH(l, &p->p_lwps, l_sibling) {
		lwp_lock(l);
		one = l->l_stat == LSONPROC ? l->l_cpu->ci_llc : NULL;
		if (l->l_affinity != NULL || l->l_psid != PS_NONE ||
		    l->l_class != SCHED_OTHER ||
		    (one != NULL && llc != NULL && one != llc))
			ok = false;
		lwp_unlock(l);
		if (!ok)
			return NULL;
		if (one != NULL)
			llc = one;
	}
	return llc;
}

/*
 * The group to compare with "here", and with "n" idle cores: the same as
 * last time while that is undecided, or else the first after it that has
 * them.
 */
static const struct cpu_llc *
home_other(const struct proc *p, const struct cpu_llc *here, u_int n)
{
	const struct sched_fit * const sf = &p->p_fit;
	const struct cpu_llc *llc, *start;

	if (sf->sf_rounds != 0 && (here == sf->sf_here ||
	    here == sf->sf_there)) {
		llc = here == sf->sf_here ? sf->sf_there : sf->sf_here;
		return home_cores(llc, true) >= n ? llc : NULL;
	}

	start = sf->sf_there != NULL ? sf->sf_there : here;
	llc = start;
	do {
		llc = llc->llc_next;
		if (llc != here && home_cores(llc, true) >= n)
			return llc;
	} while (llc != start);
	return NULL;
}

/*
 * What a process has done and the CPU time it had, and when that was.  The
 * times are in units of 2^-32 s, and only good for differences.
 */
static void
home_sum(struct proc *p, struct progress *sum, uint64_t *cpu, uint64_t *when)
{
	struct progress one;
	struct bintime tm, now;
	struct lwp *l;

	KASSERT(mutex_owned(p->p_lock));

	*sum = p->p_progress;
	tm = p->p_rtime;
	LIST_FOREACH(l, &p->p_lwps, l_sibling) {
		progress_get(l, &one);
		sum->pg_ins += one.pg_ins;
		sum->pg_ref += one.pg_ref;
		sum->pg_act += one.pg_act;
		sum->pg_mem += one.pg_mem;
		addrulwp(l, &tm);
	}
	binuptime(&now);
	*cpu = (uint64_t)tm.sec << 32 | tm.frac >> 32;
	*when = (uint64_t)now.sec << 32 | now.frac >> 32;
}

/*
 * The CPUs a process kept busy, and the work it did, both by the clock on
 * the wall and in units of 2^-16 and 2^-24.  The counters are read by the
 * clock tick, so that they don't give the work itself, but the speed.
 */
static uint64_t
home_share(uint64_t cpu, uint64_t when)
{
	uint64_t share;

	when = MAX(when >> 16, 1);
	share = (int64_t)cpu > 0 ? cpu / when : 0;
	return MIN(share, (uint64_t)ncpu << 16);
}

static uint64_t
home_rate(uint64_t ins, uint64_t ref)
{

	return ref != 0 ? (ins << 12) / (ref >> 4 | 1) : 0;
}

static uint64_t
home_work(uint64_t rate, uint64_t share)
{

	return MIN(rate, 64 << 16) * share >> 8;
}

/*
 * Note the work of a process since the last scan, and compare it with that
 * of the scans before and after it, just as a trial does.  As nothing was
 * moved this gives what the result of a trial is by chance alone.
 */
static void
home_note(struct proc *p)
{
	struct sched_fit * const sf = &p->p_fit;
	struct progress sum;
	uint64_t act, cpu, stall, when, work = 0;
	int64_t diff;

	home_sum(p, &sum, &cpu, &when);
	if (sf->sf_look == home_look - 1)
		work = home_work(home_rate(sum.pg_ins - sf->sf_ins,
		    sum.pg_ref - sf->sf_ref),
		    home_share(cpu - sf->sf_cpu, when - sf->sf_when));
	if (work != 0 && (act = sum.pg_act - sf->sf_act) != 0) {
		stall = (sum.pg_mem - sf->sf_mem) * HOME_MISS * HOME_ONE / act;
		stall = MIN(stall, HOME_ONE);
		sf->sf_stall = sf->sf_speeds == 0 ? stall :
		    (sf->sf_stall + stall) / 2;
	}
	sf->sf_ins = sum.pg_ins;
	sf->sf_ref = sum.pg_ref;
	sf->sf_act = sum.pg_act;
	sf->sf_mem = sum.pg_mem;
	sf->sf_cpu = cpu;
	sf->sf_when = when;
	sf->sf_look = home_look;
	if (work == 0) {
		sf->sf_speeds = 0;
		return;
	}
	if (sf->sf_speeds == 2) {
		diff = (int64_t)(2 * sf->sf_speed[1] - sf->sf_speed[0] - work);
		diff = diff * HOME_ONE / (int64_t)(2 * sf->sf_speed[0]);
		diff = MAX(MIN(diff, HOME_ONE), -HOME_ONE);
		sf->sf_noise += diff * diff;
		if (++sf->sf_calm == HOME_NOTES) {
			sf->sf_noise /= 2;
			sf->sf_calm /= 2;
		}
	} else
		sf->sf_speeds++;
	sf->sf_speed[0] = sf->sf_speed[1];
	sf->sf_speed[1] = work;
}

/*
 * The sum of the squares in sf_noise, for windows of a trial: those are
 * shorter than the time between scans, and see a little more.
 */
static uint64_t
home_noise(const struct sched_fit *sf)
{

	return sf->sf_noise * 6 / 5;
}

/*
 * Whether x, the mean of n trials or how far that is beyond a limit, is
 * more than chance.  That is 2 + 5 / seen standard errors, if so many
 * changes were seen to tell the variance of one trial.
 */
static bool
home_beyond(int64_t x, uint64_t n, uint64_t seen, uint64_t var)
{
	const uint64_t many = 2 * seen + 5;

	var = MAX(var, (uint64_t)HOME_LEAST * HOME_LEAST);
	var = MIN(var, (uint64_t)16 * HOME_ONE * HOME_ONE);
	return x > 0 && (uint64_t)(x * x) * n * seen * seen >
	    many * many * var;
}

/*
 * Whether trials can show anything.  A program that is so restless that
 * even a large gain would be lost in what it does by itself had better be
 * left alone: trials aren't free.
 */
static bool
home_promising(const struct sched_fit *sf)
{

	return sf->sf_calm != 0 &&
	    home_beyond(HOME_ONE * (HOME_WORTH - HOME_MARGIN) / 100,
	    HOME_ROUNDS, sf->sf_calm + HOME_ROUNDS,
	    home_noise(sf) / sf->sf_calm);
}

/*
 * See how fast the CPUs of each group ran since the last time, if they did.
 * That depends on what they run and how warm they are, and the ranks that
 * the firmware gives are no measure of it.
 */
static void
home_clocks(void)
{
	const struct cpu_info *ci;
	const struct cpu_llc *llc;
	struct home_clock *hc;
	uint64_t act, ref, one, two;
	u_int slot;

	llc = cpu_llcs;
	do {
		act = ref = 0;
		for (slot = 0; slot < llc->llc_nslot; slot++) {
			if ((ci = llc->llc_cpu[slot]) == NULL)
				continue;
			progress_clock(ci, &one, &two);
			act += one;
			ref += two;
		}
		hc = &home_clock[llc->llc_index];
		one = act - hc->hc_act;
		two = ref - hc->hc_ref;
		if (two < 1000000)
			continue;
		hc->hc_act = act;
		hc->hc_ref = ref;
		hc->hc_rate = one / (two >> 10);
	} while ((llc = llc->llc_next) != cpu_llcs);
}

/*
 * What a program that runs where the cache is small would gain where it is
 * larger: the time that it waits for memory, if none of that was left, and
 * without what a slower clock costs.  Many programs wait for a moment now
 * and then.  So sum up what is seen at each look, less some doubt, and
 * begin anew when nothing is left (E. S. Page, Continuous Inspection Schemes,
 * Biometrika 41, 1954).  Returns 1 if the program should go there, 0 if that
 * isn't known yet, and -1 if it had better stay.
 */
static int
home_guess(struct sched_fit *sf, const struct cpu_llc *here,
    const struct cpu_llc *there)
{
	const u_int from = home_clock[here->llc_index].hc_rate;
	const u_int to = home_clock[there->llc_index].hc_rate;
	int64_t gain;

	if (from == 0 || to == 0 || sf->sf_speeds == 0)
		return 0;
	gain = (int64_t)to * HOME_ONE / from - HOME_ONE + sf->sf_stall;
	gain = MIN(gain, HOME_ONE * HOME_MOST / 100);
	sf->sf_lead = MAX(sf->sf_lead + gain - HOME_ONE * HOME_DOUBT / 100, 0);
	if (sf->sf_lead > HOME_ONE * HOME_CLEAR / 100)
		return 1;
	return gain < 0 ? -1 : 0;
}

/*
 * Bring programs home that had to go elsewhere, and find the one that has
 * waited longest for a trial.  None while new programs start: that trial
 * would say nothing, and a new one might take the place of the program.
 */
static bool
home_scan(struct trial *t, u_int nticks)
{
	const u_int now = getticks();
	const struct cpu_llc *here, *there, *home;
	struct sched_fit *sf;
	struct proc *p;
	uint64_t n;
	u_int busy, ncpus, late, latest = 0;
	int guess;
	bool found = false, restless = false;

	home_look++;
	home_quiet = true;
	home_anew();
	home_clocks();
	mutex_enter(&proc_lock);
	PROCLIST_FOREACH(p, &allproc) {
		if ((p->p_flag & PK_SYSTEM) != 0 || p->p_stat != SACTIVE)
			continue;
		/* Most are idle: see that without p_lock. */
		sf = &p->p_fit;
		n = home_ticks(p);
		busy = n - sf->sf_scan;
		sf->sf_scan = n;
		if (busy >= home_ms2ticks(HOME_SCAN / 2))
			home_quiet = false;
		if (busy < howmany(nticks, 2))
			continue;
		/* All it did, it did since the last scan? */
		if (busy == n - sf->sf_first)
			restless = true;
		mutex_enter(p->p_lock);
		home_note(p);
		ncpus = MAX((busy + nticks / 2) / nticks, 1);
		here = home_current(p);
		home = p->p_home;
		if (home != NULL) {
			sf->sf_away = here == home ? 0 : sf->sf_away + 1;
			if (ncpus > home_cores(home, false) / 2 + 1 ||
			    sf->sf_away > (sf->sf_sure ? HOME_AWAY :
			    HOME_UNSURE)) {
				/* It has grown, or finds no room there. */
				home_ev_left.ev_count++;
				home_move(p, NULL, NULL);
				sf->sf_away = 0;
				sf->sf_sure = false;
				goto next;
			}
			home_move(p, home, home);
		}
		if (n - sf->sf_first < home_ms2ticks(HOME_FIRST))
			goto next;
		/*
		 * Until a trial has shown the home: go where it is likely.
		 * The trials can still show that this was wrong, as a guess
		 * is no evidence for them.
		 */
		if (!sf->sf_guessed && !sf->sf_sure && home == NULL &&
		    here != NULL && ncpus <= home_cores(here, false) / 2 &&
		    (there = home_other(p, here, ncpus)) != NULL &&
		    ncpus <= home_cores(there, false) / 2 &&
		    there->llc_kb > here->llc_kb && progress_memory()) {
			guess = home_guess(sf, here, there);
			if (guess > 0) {
				home_ev_guessed.ev_count++;
				sf->sf_guessed = true;
				sf->sf_next = now +
				    home_ms(home_about(HOME_AGAIN * 1000));
				home_move(p, there, there);
				goto next;
			}
			if (sf->sf_next == 0)
				sf->sf_next = now + home_ms(home_about(guess <
				    0 ? HOME_WAIT * 1000 : HOME_LOOKS));
		}
		if (sf->sf_rounds == 0 && !home_promising(sf))
			goto next;
		if (sf->sf_next == 0)
			sf->sf_next = MAX(now, 1);
		late = now - sf->sf_next;
		if (late >= -(HOME_MAXWAIT + 1U) * hz ||	/* not yet */
		    (found && late <= latest) || here == NULL ||
		    (home != NULL && here != home) ||
		    ncpus > home_cores(here, false) / 2 ||
		    (there = home_other(p, here, ncpus)) == NULL ||
		    ncpus > home_cores(there, false) / 2)
			goto next;
		found = true;
		latest = late;
		t->t_proc = p;
		t->t_pid = p->p_pid;
		t->t_here = here;
		t->t_there = there;
next:
		mutex_exit(p->p_lock);
	}
	mutex_exit(&proc_lock);
	return found && !restless;
}

/*
 * The process on trial, locked, or NULL if it is gone or executes another
 * program.
 */
static struct proc *
home_find(const struct trial *t)
{
	struct proc *p;

	mutex_enter(&proc_lock);
	p = proc_find(t->t_pid);
	if (p != t->t_proc) {
		mutex_exit(&proc_lock);
		return NULL;
	}
	mutex_enter(p->p_lock);
	mutex_exit(&proc_lock);
	if (p->p_fit.sf_serial != home_serial) {
		mutex_exit(p->p_lock);
		return NULL;
	}
	return p;
}

/*
 * Whether an LWP of a process runs outside of a group.
 */
static bool
home_strayed(struct proc *p, const struct cpu_llc *llc)
{
	struct lwp *l;
	bool strayed = false;

	LIST_FOREACH(l, &p->p_lwps, l_sibling) {
		lwp_lock(l);
		if (l->l_stat == LSONPROC && l->l_cpu->ci_llc != llc)
			strayed = true;
		lwp_unlock(l);
		if (strayed)
			break;
	}
	return strayed;
}

/*
 * Measure what everybody gets done, with the program on trial in "where":
 * each program counts by the CPU time it had in the first window, and
 * relative to the work it did then.  -1 if that can't be compared.
 */
static int64_t
home_window(struct trial *t, const struct cpu_llc *where, bool first)
{
	struct sched_fit *sf;
	struct progress sum;
	struct proc *p;
	uint64_t n, ref, rate, cpu, when, work, then, share;
	int64_t total = 0;
	u_int weight, was, found = 0, odd = 0;
	bool strayed = false, tried, changed;
	int start;

	mutex_enter(&proc_lock);
	PROCLIST_FOREACH(p, &allproc) {
		if ((p->p_flag & PK_SYSTEM) != 0)
			continue;
		mutex_enter(p->p_lock);
		sf = &p->p_fit;
		/* The one on trial is marked, or executes something else. */
		if (first && p->p_pid != t->t_pid)
			sf->sf_serial = home_serial;
		home_sum(p, &sum, &sf->sf_cpu, &sf->sf_when);
		sf->sf_ins = sum.pg_ins;
		sf->sf_ref = sum.pg_ref;
		sf->sf_act = sum.pg_act;
		sf->sf_mem = sum.pg_mem;
		mutex_exit(p->p_lock);
	}
	mutex_exit(&proc_lock);

	start = getticks();
	kpause("homemeas", false, home_ms(HOME_WINDOW), NULL);
	if (first)
		t->t_ticks = MAX((getticks() - start) *
		    (stathz != 0 ? stathz : hz) / hz, 1);

	mutex_enter(&proc_lock);
	PROCLIST_FOREACH(p, &allproc) {
		if ((p->p_flag & PK_SYSTEM) != 0)
			continue;
		mutex_enter(p->p_lock);
		sf = &p->p_fit;
		if (sf->sf_serial != home_serial) {
			/* New: all it did counts against the trial. */
			n = home_ticks(p) - sf->sf_first;
			odd += MIN(n, t->t_ticks) * HOME_CPU / t->t_ticks;
			mutex_exit(p->p_lock);
			continue;
		}
		home_sum(p, &sum, &cpu, &when);
		ref = sum.pg_ref - sf->sf_ref;
		share = home_share(cpu - sf->sf_cpu, when - sf->sf_when);
		rate = home_rate(sum.pg_ins - sf->sf_ins, ref);
		/*
		 * If no clock tick saw it, its speed isn't known: then only
		 * the CPU time counts.  That won't do for the one on trial.
		 */
		if (first)
			sf->sf_rate = rate;
		else if (sf->sf_rate == 0 || rate == 0)
			rate = sf->sf_rate;
		if (rate == 0)
			rate = HOME_ONE;
		work = home_work(rate, share);
		if (p->p_pid == t->t_pid && (ref == 0 ||
		    home_strayed(p, where)))
			strayed = true;
		weight = share * HOME_CPU >> 16;
		if (first) {
			sf->sf_work = work;
			sf->sf_weight = work != 0 ? weight : 0;
			t->t_total += sf->sf_weight;
			if (p->p_pid == t->t_pid)
				t->t_busy = sf->sf_weight;
			else {
				n = sf->sf_look != home_look ||
				    sf->sf_calm == 0 ?
				    (uint64_t)HOME_ANY * HOME_ANY :
				    home_noise(sf) / sf->sf_calm;
				t->t_noise += ((uint64_t)sf->sf_weight *
				    sf->sf_weight / HOME_CPU) * (n >> 16);
			}
		}
		was = sf->sf_weight;
		then = sf->sf_work;
		tried = p->p_pid == t->t_pid && where == t->t_there;
		mutex_exit(p->p_lock);

		found += was;
		if (was == 0) {
			odd += weight;
			continue;
		}
		if (tried) {
			/* Any speed will do, if it's as busy as before. */
			changed = weight < was / 2 || weight / 2 > was;
			work = MIN(work, then * 4);
		} else
			changed = work < then / 2 || work / 2 > then;
		if (changed) {
			/* It does something else now. */
			odd += MAX(weight, was);
			work = then;
		}
		total += was * (work * HOME_ONE / then);
	}
	mutex_exit(&proc_lock);

	/* Those that are gone are missing. */
	n = t->t_total - MIN(found, t->t_total);
	odd += n;
	total += n * HOME_ONE;

	if (odd > HOME_ODD || strayed || t->t_busy < HOME_CPU / 4 ||
	    atomic_load_relaxed(&home_gen) != t->t_gen)
		return -1;
	return total;
}

/*
 * The trial is over: what was done before, with the program there, and
 * after.  Returns whether that settles it, and if so in *verdict: 1 if
 * things went better there, -1 if worse, 0 if it makes no difference.  If
 * it doesn't, or no more trials are worth it, *lean is set if things seem
 * to go better there.
 *
 * The mean gain of all trials so far has to be larger than the margin by a
 * multiple of its standard error.  How much one trial is off by chance is
 * known from the scans while nothing moved, see home_note(), so that a
 * steady program needs only one trial, and a restless one several.  The
 * others that run add their part ("noise"), as if each did what it does by
 * itself: if they change in step it is more.  So does the difference
 * between before and after, which would be nothing without chance.  The
 * fewer changes that is from, the larger the multiple.
 */
static bool
home_decide(struct sched_fit *sf, u_int busy, uint64_t noise, int64_t before,
    int64_t there, int64_t after, int *verdict, bool *lean)
{
	const int64_t margin = HOME_ONE * HOME_MARGIN / 100;
	int64_t diff, gain, mean, n, seen;
	uint64_t var;

	/* The gain for the CPU time of the program, without the trend. */
	gain = (there - (before + after) / 2) / (int64_t)busy;
	gain = MAX(MIN(gain, 4 * HOME_ONE), -4 * HOME_ONE);
	diff = MIN(llabs(before - after) / (int64_t)busy, HOME_ONE);
	n = ++sf->sf_rounds;
	sf->sf_sum += gain;
	sf->sf_sum2 += gain * gain;
	sf->sf_drift += diff * diff;
	mean = sf->sf_sum / n;

	/*
	 * The variance of one trial, of which "seen" changes tell.  If all
	 * three windows vary by v the gain does by 3/2 v, and the difference
	 * of two by 2 v.
	 */
	seen = sf->sf_calm + n;
	var = (home_noise(sf) + sf->sf_drift * 3 / 4) / seen;
	var += (noise << 16) / MAX((uint64_t)busy * busy / HOME_CPU, 1);
	if (n >= 3)
		var = MAX(var, (uint64_t)(sf->sf_sum2 -
		    sf->sf_sum * sf->sf_sum / n) / (n - 1));

	/* Chance alone would do that once in six times. */
	*lean = mean > margin &&
	    (uint64_t)((mean - margin) * (mean - margin)) * n > var;

	*verdict = 0;
	if (home_beyond(mean - margin, n, seen, var))
		*verdict = 1;
	else if (home_beyond(-mean - margin, n, seen, var))
		*verdict = -1;
	else if (!home_beyond(margin - llabs(mean), n, seen, var))
		return n == HOME_ROUNDS;
	return true;
}

/*
 * Send the program on trial to a group.  False if it is gone.
 */
static bool
home_send(const struct trial *t, const struct cpu_llc *home,
    const struct cpu_llc *where)
{
	struct proc *p;

	if ((p = home_find(t)) == NULL)
		return false;
	home_anew();
	home_move(p, home, where);
	mutex_exit(p->p_lock);
	return true;
}

static void
home_try(struct trial *t)
{
	const struct cpu_llc *home = t->t_here;
	struct sched_fit *sf;
	struct proc *p;
	int64_t before, there = -1, after = -1;
	int verdict = 0;
	bool lean = false;

	t->t_gen = atomic_load_relaxed(&home_gen);

	/* Has it executed another program since, or gone? */
	mutex_enter(&proc_lock);
	p = proc_find(t->t_pid);
	if (p != t->t_proc) {
		mutex_exit(&proc_lock);
		return;
	}
	mutex_enter(p->p_lock);
	mutex_exit(&proc_lock);
	sf = &p->p_fit;
	home_serial++;
	sf->sf_serial = home_serial;
	if (t->t_here == sf->sf_there && t->t_there == sf->sf_here) {
		/* The other way round than before. */
		sf->sf_sum = -sf->sf_sum;
	} else if (t->t_here != sf->sf_here || t->t_there != sf->sf_there) {
		sf->sf_rounds = 0;
		sf->sf_sum = sf->sf_sum2 = 0;
		sf->sf_drift = 0;
	}
	sf->sf_here = t->t_here;
	sf->sf_there = t->t_there;
	sf->sf_next = getticks() + home_ms(home_about(HOME_AGAIN * 1000));
	home_move(p, t->t_here, NULL);
	mutex_exit(p->p_lock);
	home_ev_trial.ev_count++;

	before = home_window(t, t->t_here, true);
	if (before >= 0 && home_send(t, t->t_there, t->t_there)) {
		kpause("hometry", false, home_settle(), NULL);
		there = home_window(t, t->t_there, false);
		/* Back, whatever that was. */
		if (home_send(t, t->t_here, t->t_here) && there >= 0) {
			kpause("homeback", false, home_settle(), NULL);
			after = home_window(t, t->t_here, false);
		}
	}

	if ((p = home_find(t)) == NULL) {
		home_ev_void.ev_count++;
		return;
	}
	sf = &p->p_fit;
	if (after < 0) {
		/* Where programs come and go it won't be better soon. */
		home_ev_void.ev_count++;
		sf->sf_void = sf->sf_void == 0 ? HOME_AGAIN :
		    MIN(sf->sf_void * 2, HOME_MAXWAIT);
		sf->sf_next = getticks() +
		    home_ms(home_about(sf->sf_void * 1000));
	} else if (sf->sf_void = 0, home_decide(sf, t->t_busy, t->t_noise,
	    before, there, after, &verdict, &lean)) {
		sf->sf_rounds = 0;
		sf->sf_sum = sf->sf_sum2 = 0;
		sf->sf_drift = 0;
		sf->sf_wait = sf->sf_wait == 0 || verdict > 0 ? HOME_WAIT :
		    MIN(sf->sf_wait * 2, HOME_MAXWAIT);
		sf->sf_next = getticks() +
		    home_ms(home_about(sf->sf_wait * 1000));
		if (verdict > 0) {
			home_ev_moved.ev_count++;
			home = t->t_there;
		} else if (verdict < 0)
			home_ev_stayed.ev_count++;
		if (verdict != 0)
			sf->sf_sure = true;
	} else {
		sf->sf_next = getticks() +
		    home_ms(home_about(sf->sf_rounds * HOME_SOON));
	}
	if (lean)
		home = t->t_there;
	/*
	 * It is sent there without a verdict, too: a thread that did not
	 * make it back would draw the others after it.
	 */
	home_anew();
	home_move(p, home, home);
	mutex_exit(p->p_lock);
}

/*
 * Nobody has a home any longer.
 */
static void
home_clear(void)
{
	struct proc *p;

	mutex_enter(&proc_lock);
	PROCLIST_FOREACH(p, &allproc) {
		mutex_enter(p->p_lock);
		atomic_store_relaxed(&p->p_home, NULL);
		mutex_exit(p->p_lock);
	}
	mutex_exit(&proc_lock);
}

static void
home_thread(void *arg)
{
	struct trial t;
	bool fresh = true;
	int now, last = 0;
	u_int n, pause = HOME_SCAN;

	for (;;) {
		mutex_enter(&home_lock);
		if (!home_on) {
			mutex_exit(&home_lock);
			home_clear();
			mutex_enter(&home_lock);
			while (!home_on)
				cv_wait(&home_cv, &home_lock);
			fresh = true;
		}
		mutex_exit(&home_lock);

		/* Let an idle machine sleep. */
		pause = home_quiet ? MIN(pause * 2, HOME_IDLE) : HOME_SCAN;
		kpause("homescan", false, home_ms(home_about(pause)), NULL);
		if (atomic_load_relaxed(&progress_on) == 0) {
			fresh = true;
			continue;
		}
		/*
		 * The time since the last scan, with any trial in between.
		 * The first scan only takes stock.
		 */
		now = getticks();
		n = (u_int)(now - last) * (stathz != 0 ? stathz : hz) / hz;
		if (fresh)
			n = INT_MAX;
		last = now;
		fresh = false;
		memset(&t, 0, sizeof(t));
		if (home_scan(&t, MAX(n, 1))) {
			home_try(&t);
			home_look++;	/* that wasn't time as usual */
		}
	}
}

bool
sched_home_active(void)
{

	return atomic_load_relaxed(&home_on) != 0;
}

/*
 * Turn it on or off.  The sysctl lock keeps others out.
 */
static int
home_set(u_int on)
{
	int error;

	if (on != 0) {
		if (cpu_nllc < 2)
			return SET_ERROR(EOPNOTSUPP);
		if ((error = progress_start()) != 0)
			return error;
	}
	if (on != 0 && home_lwp == NULL) {
		mutex_init(&home_lock, MUTEX_DEFAULT, IPL_NONE);
		cv_init(&home_cv, "homeoff");
		home_next = kmem_zalloc(cpu_nllc * sizeof(home_next[0]),
		    KM_SLEEP);
		home_clock = kmem_zalloc(cpu_nllc * sizeof(home_clock[0]),
		    KM_SLEEP);
		home_on = on;
		error = kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL,
		    home_thread, NULL, &home_lwp, "schedhome");
		if (error) {
			home_on = 0;
			home_lwp = NULL;
			kmem_free(home_next, cpu_nllc * sizeof(home_next[0]));
			kmem_free(home_clock,
			    cpu_nllc * sizeof(home_clock[0]));
			cv_destroy(&home_cv);
			mutex_destroy(&home_lock);
		}
		return error;
	}
	if (home_lwp != NULL) {
		mutex_enter(&home_lock);
		home_on = on;
		cv_signal(&home_cv);
		mutex_exit(&home_lock);
	}
	return 0;
}

/*
 * kern.sched.home
 */
static int
sysctl_sched_home(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	u_int on = home_on;
	int error;

	node.sysctl_data = &on;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (on > 1)
		return SET_ERROR(EINVAL);
	return home_set(on);
}

SYSCTL_SETUP(sysctl_sched_home_setup, "sysctl sched home setup")
{
	const struct sysctlnode *node = NULL;

	sysctl_createv(clog, 0, NULL, &node,
	    CTLFLAG_PERMANENT, CTLTYPE_NODE, "sched",
	    SYSCTL_DESCR("Scheduler options"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (node == NULL)
		return;
	sysctl_createv(clog, 0, &node, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT, "home",
	    SYSCTL_DESCR("Try programs on each last level cache and "
	    "keep them where they do best"),
	    sysctl_sched_home, 0, NULL, 0, CTL_CREATE, CTL_EOL);
}

#else	/* !MULTIPROCESSOR */

bool
sched_home_active(void)
{

	return false;
}

void
sched_home_restricted(void)
{
}

void
sched_home_exec(struct proc *p)
{
}

#endif
