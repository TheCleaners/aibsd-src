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
 *   do that again until chance is ruled out.
 * - What counts is the work by the clock on the wall.  Threads that wait
 *   for each other or for a CPU may do more in each cycle, and yet less.
 * - The gain must be larger than the noise by a margin.
 * - A trial ends by the clock, whatever the program does.
 * - If a program comes or goes meanwhile, or the CPUs that one may use
 *   change, or the program wasn't where it was sent, the trial says
 *   nothing.
 *
 * A program stays together where it was after a trial that didn't settle
 * anything, but if it can't be there it is soon free to go again.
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

#define	HOME_SCAN	100	/* ms: look for a program to try */
#define	HOME_WINDOW	50	/* ms: measure */
#define	HOME_SETTLE	20	/* ms: fill the cache before that */
#define	HOME_FIRST	150	/* ms of CPU time before the first trial */
#define	HOME_AGAIN	1	/* s: to the next one while undecided */
#define	HOME_WAIT	4	/* s: to the next one after that; it doubles */
#define	HOME_MAXWAIT	64	/* s */
#define	HOME_MARGIN	3	/* %: a smaller gain is none */
#define	HOME_STEADY	3	/* %: before and after are much the same */
#define	HOME_SAME	1	/* %: they are the same */
#define	HOME_ROUNDS	8	/* trials at most to decide */

/* What was measured, relative to the first window, is a fixed point number. */
#define	HOME_ONE	(1 << 16)
#define	HOME_CPU	256	/* the weight of one busy CPU */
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
};

static kmutex_t		home_lock;	/* home_on, for home_cv */
static kcondvar_t	home_cv;
static u_int		home_on;
static struct lwp	*home_lwp;
static volatile u_int	home_gen;	/* see sched_home_restricted() */
static u_int		home_serial;	/* number of the trial */
static u_int		*home_next;	/* per group: see sched_fetch() */

static struct evcnt home_ev_trial =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "trials");
static struct evcnt home_ev_moved =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "better there");
static struct evcnt home_ev_stayed =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "better here");
static struct evcnt home_ev_void =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "void");
static struct evcnt home_ev_left =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "given up");
EVCNT_ATTACH_STATIC(home_ev_trial);
EVCNT_ATTACH_STATIC(home_ev_moved);
EVCNT_ATTACH_STATIC(home_ev_stayed);
EVCNT_ATTACH_STATIC(home_ev_void);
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
	bool found = false, restless = false;

	home_anew();
	mutex_enter(&proc_lock);
	PROCLIST_FOREACH(p, &allproc) {
		if ((p->p_flag & PK_SYSTEM) != 0 || p->p_stat != SACTIVE)
			continue;
		/* Most are idle: see that without p_lock. */
		sf = &p->p_fit;
		n = home_ticks(p);
		busy = n - sf->sf_scan;
		sf->sf_scan = n;
		if (busy < howmany(nticks, 2))
			continue;
		/* All it did, it did since the last scan? */
		if (busy == n - sf->sf_first)
			restless = true;
		mutex_enter(p->p_lock);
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
		addrulwp(l, &tm);
	}
	binuptime(&now);
	*cpu = (uint64_t)tm.sec << 32 | tm.frac >> 32;
	*when = (uint64_t)now.sec << 32 | now.frac >> 32;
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
 *
 * The counters are read by the clock tick, so that they don't give the
 * work itself, but the speed.  The CPU time is exact.
 */
static int64_t
home_window(struct trial *t, const struct cpu_llc *where, bool first)
{
	struct sched_fit *sf;
	struct progress sum;
	struct proc *p;
	uint64_t n, ins, ref, rate, cpu, when, work, then, share;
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
		ins = sum.pg_ins - sf->sf_ins;
		ref = sum.pg_ref - sf->sf_ref;
		/* CPUs it kept busy, and its work, in units of 2^-16. */
		when = MAX((when - sf->sf_when) >> 16, 1);
		share = (int64_t)(cpu - sf->sf_cpu) > 0 ?
		    (cpu - sf->sf_cpu) / when : 0;
		share = MIN(share, (uint64_t)ncpu << 16);
		rate = ref != 0 ? (ins << 12) / (ref >> 4 | 1) : 0;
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
		work = MIN(rate, 64 << 16) * share >> 8;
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
 * things went better there, -1 if worse, 0 if it makes no difference.
 *
 * One trial will do if before and after are much the same and the gain is
 * more than chance makes of all the "others" that run.  If not, programs
 * change what they do by themselves.  Then the mean gain of
 * several trials has to be larger than the margin by a multiple of its
 * standard error: three for the least number of trials, less for more.
 * One that stands out never is enough, as then the error is as large as
 * the mean.
 */
static bool
home_decide(struct sched_fit *sf, u_int busy, u_int others, int64_t before,
    int64_t there, int64_t after, int *verdict)
{
	const int64_t one = (int64_t)busy * HOME_ONE;
	int64_t margin, diff, clear, gain, mean, var, n, q, lim;

	*verdict = 0;
	margin = one * HOME_MARGIN / 100;
	diff = llabs(before - after);
	n = ++sf->sf_rounds;
	if (n == 1 && diff < one * HOME_STEADY / 100) {
		clear = margin + diff + (int64_t)others * HOME_ONE / 100;
		if (there > MAX(before, after) + clear)
			*verdict = 1;
		else if (there < MIN(before, after) - clear)
			*verdict = -1;
		if (*verdict != 0 ||
		    (diff < one * HOME_SAME / 100 && others <= busy))
			return true;
	}

	/* The gain for the CPU time of the program, without the trend. */
	gain = (there - (before + after) / 2) / (int64_t)busy;
	gain = MAX(MIN(gain, 4 * HOME_ONE), -4 * HOME_ONE);
	sf->sf_sum += gain;
	sf->sf_sum2 += gain * gain;
	if (n < 3)
		return false;

	mean = sf->sf_sum / n;
	/* The square of the standard error. */
	var = (sf->sf_sum2 - sf->sf_sum * sf->sf_sum / n) / (n - 1) / n;
	/* Twice the factor: 3 * (1 + 2 / (n - 1)). */
	q = 3 * (n + 1);
	margin = HOME_ONE * HOME_MARGIN / 100;
#define	BEYOND(x)							\
	((lim = (x) * 2 * (n - 1) / q) > 0 && lim * lim > var)
	if (BEYOND(mean - margin))
		*verdict = 1;
	else if (BEYOND(-mean - margin))
		*verdict = -1;
	else if (!BEYOND(margin - llabs(mean)))
		return n == HOME_ROUNDS;
#undef BEYOND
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
	}
	sf->sf_here = t->t_here;
	sf->sf_there = t->t_there;
	sf->sf_next = getticks() + HOME_AGAIN * hz;
	home_move(p, t->t_here, NULL);
	mutex_exit(p->p_lock);
	home_ev_trial.ev_count++;

	before = home_window(t, t->t_here, true);
	if (before >= 0 && home_send(t, t->t_there, t->t_there)) {
		kpause("hometry", false, home_ms(HOME_SETTLE), NULL);
		there = home_window(t, t->t_there, false);
		/* Back, whatever that was. */
		if (home_send(t, t->t_here, t->t_here) && there >= 0) {
			kpause("homeback", false, home_ms(HOME_SETTLE), NULL);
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
		sf->sf_next = getticks() + sf->sf_void * hz;
	} else if (sf->sf_void = 0, home_decide(sf, t->t_busy,
	    t->t_total - t->t_busy, before, there, after, &verdict)) {
		sf->sf_rounds = 0;
		sf->sf_sum = sf->sf_sum2 = 0;
		sf->sf_wait = sf->sf_wait == 0 || verdict > 0 ? HOME_WAIT :
		    MIN(sf->sf_wait * 2, HOME_MAXWAIT);
		sf->sf_next = getticks() + sf->sf_wait * hz;
		if (verdict > 0) {
			home_ev_moved.ev_count++;
			home = t->t_there;
		} else if (verdict < 0)
			home_ev_stayed.ev_count++;
		if (verdict != 0)
			sf->sf_sure = true;
	}
	/*
	 * Without a verdict it stays where it was, too: a thread that did
	 * not make it back would draw the others after it.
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
	u_int n;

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

		kpause("homescan", false, home_ms(HOME_SCAN), NULL);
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
		if (home_scan(&t, MAX(n, 1)))
			home_try(&t);
	}
}

bool
sched_home_active(void)
{

	return atomic_load_relaxed(&home_on) != 0;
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
	if (on != 0) {
		if (cpu_nllc < 2)
			return SET_ERROR(EOPNOTSUPP);
		if ((error = progress_start()) != 0)
			return error;
	}
	/* The sysctl lock keeps others out. */
	if (on != 0 && home_lwp == NULL) {
		mutex_init(&home_lock, MUTEX_DEFAULT, IPL_NONE);
		cv_init(&home_cv, "homeoff");
		home_next = kmem_zalloc(cpu_nllc * sizeof(home_next[0]),
		    KM_SLEEP);
		home_on = on;
		error = kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL,
		    home_thread, NULL, &home_lwp, "schedhome");
		if (error) {
			home_on = 0;
			home_lwp = NULL;
			kmem_free(home_next, cpu_nllc * sizeof(home_next[0]));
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
