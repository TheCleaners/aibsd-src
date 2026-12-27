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
 * suits one can't be told from how fast it is where it is.  So a
 * program that has run for a while is moved to another group of CPUs for a
 * moment and back.  What it got done there and at home, before and after,
 * decides; see kern_progress.c.  Its home (p_home) is then the group that
 * did clearly better, or without a clear difference the one it was in.
 *
 * Some CPUs count what programs wait for.  That is known sooner and without
 * a move, but doesn't always tell: a CPU does other work while it waits, or
 * waits for many things at once, and how much of that a larger cache would
 * save can't be seen.  So there are two bounds.  If the lower one says that
 * a program gains, it goes, see home_fit().  If only the upper one does, a
 * trial decides, see home_unsure().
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
 * What was found is kept for the file of the program, and the next process
 * that executes it begins there.  As the same program may do other work
 * then, that is only a guess again, and is forgotten if it isn't confirmed.
 *
 * All that is for CPUs that only count instructions.  Many programs are over
 * before a trial is, and each pays for it.  Where the caches differ in size
 * and the CPUs count what programs wait for, more is learned from whole runs,
 * and for nothing, see sched_home_exit() and SchedRuns.tla:
 *
 * - An unknown program begins where it would without any of this.  A guess
 *   at the start costs those that need the cache more than it is worth.
 * - When it exits, note where it ran, how fast, and how much memory it had.
 *   If that fits in the small cache as well, or if it hardly used the large
 *   one, it begins where the clock is faster the next time.
 * - After a whole run in each place the faster one is known.
 * - Only programs that run for long are tried meanwhile, and the rarer the
 *   longer they run.
 *
 * Only programs that keep a few CPUs busy, all in one group, are tried.
 * One with threads for more than half of the cores of a group is left
 * alone, and so is each program if groups have one core only.  Guesses
 * are for all programs that have room in one group.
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
#include <sys/hash.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/progress.h>
#include <sys/pset.h>
#include <sys/resourcevar.h>
#include <sys/rwlock.h>
#include <sys/sched.h>
#include <sys/sdt.h>
#include <sys/sysctl.h>
#include <sys/vnode.h>
#include <sys/systm.h>

#ifdef MULTIPROCESSOR

#define	HOME_SCAN	100	/* ms: look for a program to try, about */
#define	HOME_IDLE	1000	/* ms: the same while no program is busy */
#define	HOME_ARGS	1024	/* bytes of arguments to tell work apart */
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
#define	HOME_ARRIVE	30	/* ms: until a program is where it was sent */
#define	HOME_RATED	1000000	/* cycles per ms to tell how fast a group is */
#define	HOME_SLOWER	16	/* one part of this is new, if that is less */
#define	HOME_SURE	8	/* looks at a busy group to know its clock */
#define	HOME_FORGET	300	/* s: idle for so long, it is known no more */
#define	HOME_FAR	3	/* so many times as long takes one from memory */

/* With counters for memory, see home_need() and sched_home_exit(). */
#define	HOME_DEAR	400	/* cycles at most that such a line costs */
#define	HOME_DOUBT	2	/* %: a smaller gain speaks against it */
#define	HOME_CLEAR	25	/* %: the sum that is enough */
#define	HOME_BURST	15	/* %: one look adds no more: it takes two */
#define	HOME_CALM	4	/* changes to tell how restless one is */
#define	HOME_BUDGET	3000	/* ms it runs before the first trial */
#define	HOME_RARER	4	/* so many times as much until the next */
#define	HOME_PLAIN	10	/* %: if it loses so much there, that is */
#define	HOME_RARE	4	/* still so many times rarer */
#define	HOME_STAY	1000	/* ms: the first visit to the large cache */
#define	HOME_PROVE	600	/* ms after that to show the need again */
#define	HOME_SHARE	8	/* so many times as long as a run before one
				   goes elsewhere to compare */
#define	HOME_QUIET	3	/* other busy CPUs, or it says nothing */
#define	HOME_WHOLE	100	/* ms: a shorter run neither */
#define	HOME_SAME	8	/* one part of the instructions may differ */
#define	HOME_AGREE	8	/* so many times as many works of a file */
#define	HOME_BUSY	8	/* what a fast clock is worth in cache, for
				   unknown programs, if the large one is used */

/*
 * What is known without those counters: a table of words, read and written as
 * a whole and without a lock.  If two files share one, or an update is lost,
 * a program begins at the wrong place, and the trials take care of that.
 */
#define	KNOWN_SIZE	4096
#define	KNOWN_FILE	__BITS(31,12)	/* bits of sf_key */
#define	KNOWN_LLC	__BITS(9,4)	/* llc_index */
#define	KNOWN_USES	__BITS(3,0)	/* so often still; 0: nothing known */
#define	HOME_USES	8		/* without anything that confirms it */

static volatile uint32_t home_known[KNOWN_SIZE] __cacheline_aligned;

/*
 * With them: what is known of a file with certain arguments, a "work", and,
 * in a table of its own, of all works of a file.  A build executes the same
 * compiler with other arguments each time.  What was seen only once makes
 * room first, so that this doesn't displace all others.
 */
enum { LARGE, FAST, UNKNOWN };		/* the cache, the clock */

struct known {
	uint32_t	k_key;		/* sf_args or sf_key; 0: free */
	uint32_t	k_speed[2];	/* of a whole run in each place */
	uint32_t	k_ins[2];	/* what it did then, in 2^20 */
	uint32_t	k_rest;		/* waits that are no reason to move */
	uint32_t	k_ran;		/* ms that it ran, in all runs */
	uint32_t	k_next;		/* the same when a trial is due */
	uint32_t	k_whole;	/* the same when a whole run is, or 0 */
	uint32_t	k_file;		/* of a work: sf_key of its file */
	uint32_t	k_serial;	/* of the file's entry that counts it */
	uint16_t	k_works[2];	/* of a file: that do best in each */
	uint8_t		k_where;	/* where it does best */
	uint8_t		k_again;	/* so often it was found here */
	bool		k_big;		/* more memory than the small cache */
};
#define	WORKS_SETS	1024
#define	FILES_SETS	256
#define	KNOWN_WAYS	4

static kmutex_t		home_klock __cacheline_aligned;	/* both tables */
static struct known	(*home_works)[KNOWN_WAYS];
static struct known	(*home_files)[KNOWN_WAYS];
static uint32_t		home_serial;			/* last k_serial */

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
	u_int		t_about;	/* time it waited for memory there */
	u_int		t_most;		/* the same at most */
};

static kmutex_t		home_lock;	/* home_on, for home_cv */
static kcondvar_t	home_cv;
static u_int		home_on;
static struct lwp	*home_lwp;
static volatile u_int	home_gen;	/* see sched_home_restricted() */
static u_int		home_serial;	/* number of the trial */
static u_int		home_look;	/* number of the scan */
static bool		home_counts __read_mostly; /* see home_fit() */
static bool		home_quiet;	/* it found no busy program */
static u_int		*home_next;	/* per group: see sched_fetch() */

/* How fast the CPUs of a group are. */
static struct home_clock {
	uint64_t	hc_act;		/* progress_clock() at the last look */
	uint64_t	hc_ref;
	u_int		hc_rate;	/* cycles in 1024 of constant rate */
	u_int		hc_most;	/* the highest so far; 0: not known yet */
	u_int		hc_when;	/* when the group was last busy */
	u_int		hc_looks;	/* at it in a row, up to HOME_SURE */
	u_int		hc_alone;	/* the same with one program there */
}			*home_clock;	/* per group */

static struct evcnt home_ev_trial =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "trials");
static struct evcnt home_ev_moved =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "better there");
static struct evcnt home_ev_stayed =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "better here");
static struct evcnt home_ev_back =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "back from a visit");
static struct evcnt home_ev_void =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "void");
static struct evcnt home_ev_needed =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "needs the cache");
static struct evcnt home_ev_plain =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "plainly faster");
static struct evcnt home_ev_whole =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "whole runs");
static struct evcnt home_ev_known =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "known");
static struct evcnt home_ev_left =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "given up");
EVCNT_ATTACH_STATIC(home_ev_trial);
EVCNT_ATTACH_STATIC(home_ev_moved);
EVCNT_ATTACH_STATIC(home_ev_stayed);
EVCNT_ATTACH_STATIC(home_ev_void);
EVCNT_ATTACH_STATIC(home_ev_needed);
EVCNT_ATTACH_STATIC(home_ev_back);
EVCNT_ATTACH_STATIC(home_ev_plain);
EVCNT_ATTACH_STATIC(home_ev_whole);
EVCNT_ATTACH_STATIC(home_ev_known);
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
 * The idle CPUs of a group in the same word as "slot".  The one we are on
 * counts as idle: it runs either home_thread(), which is done soon, or the
 * program that all this is about.
 */
static uint32_t
home_idle(const struct cpu_llc *llc, u_int slot)
{
	const struct cpu_info * const self = curcpu();
	uint32_t map;

	map = atomic_load_relaxed(&llc->llc_idle[CPU_LLC_WORD(slot)]);
	if (self->ci_llc == llc &&
	    CPU_LLC_WORD(self->ci_llc_slot) == CPU_LLC_WORD(slot))
		map |= CPU_LLC_BIT(self->ci_llc_slot);
	return map;
}

/*
 * Cores of a group that are for everyone: all, or those that are idle.
 */
static u_int
home_cores(const struct cpu_llc *llc, bool idle)
{
	const struct cpu_info *ci;
	u_int slot, n = 0;

	for (slot = 0; slot < llc->llc_nslot; slot++) {
		if ((ci = llc->llc_cpu[slot]) == NULL ||
		    (llc->llc_core[slot] & (CPU_LLC_BIT(slot) - 1)) != 0 ||
		    ci->ci_schedstate.spc_psid != PS_NONE ||
		    (atomic_load_relaxed(&ci->ci_schedstate.spc_flags) &
		    SPCF_OFFLINE) != 0)
			continue;
		if (!idle || (llc->llc_core[slot] & ~home_idle(llc, slot)) == 0)
			n++;
	}
	return n;
}

/*
 * Whether a cache is there for a program alone.  A larger one is no gain
 * without a measurement if another program fills it, and that one would
 * lose.  That may as well be one in a processor set.
 */
static bool
home_unshared(const struct cpu_llc *llc)
{
	const struct cpu_info *ci;
	u_int slot;

	for (slot = 0; slot < llc->llc_nslot; slot++) {
		if ((ci = llc->llc_cpu[slot]) != NULL &&
		    (atomic_load_relaxed(&ci->ci_schedstate.spc_flags) &
		    SPCF_OFFLINE) == 0 &&
		    (home_idle(llc, slot) & CPU_LLC_BIT(slot)) == 0)
			return false;
	}
	return home_cores(llc, false) != 0;
}

/*
 * Whether others keep so many CPUs busy, or any that share the cache with a
 * program, that what it does now says little about it.  "cpus" are its own.
 */
static bool
home_loud(const struct cpu_llc *here, u_int cpus)
{
	const struct cpu_llc *llc = cpu_llcs;
	const struct cpu_info *ci;
	u_int slot, n, all = 0;

	do {
		n = 0;
		for (slot = 0; slot < llc->llc_nslot; slot++) {
			if ((ci = llc->llc_cpu[slot]) != NULL &&
			    (atomic_load_relaxed(&ci->ci_schedstate.spc_flags) &
			    SPCF_OFFLINE) == 0 &&
			    (home_idle(llc, slot) & CPU_LLC_BIT(slot)) == 0)
				n++;
		}
		if (llc == here && n > cpus)
			return true;
		all += n;
	} while ((llc = llc->llc_next) != cpu_llcs);
	return all > cpus + HOME_QUIET;
}

/*
 * What is known for a key.  Returns false if that is nothing.
 */
static bool
home_recall(uint32_t key, uint32_t *word)
{

	*word = atomic_load_relaxed(&home_known[key % KNOWN_SIZE]);
	return *word != 0 && ((*word ^ key) & KNOWN_FILE) == 0;
}

static void
home_store(uint32_t key, uint32_t what)
{

	atomic_store_relaxed(&home_known[key % KNOWN_SIZE],
	    (key & KNOWN_FILE) | what);
}

/*
 * A program does well there: begin there the next time.
 */
static void
home_learn(const struct sched_fit *sf, const struct cpu_llc *llc)
{

	if (sf->sf_key != 0 && llc->llc_index <= __SHIFTOUT_MASK(KNOWN_LLC))
		home_store(sf->sf_key, __SHIFTIN(llc->llc_index, KNOWN_LLC) |
		    __SHIFTIN(HOME_USES, KNOWN_USES));
}

/*
 * Note where a work does best, and count that for its file, unless this
 * entry of the file has counted it already.
 */
static void
home_known_set(struct known *k, struct known *file, u_int where)
{

	if (file != NULL) {
		if (k->k_serial == file->k_serial) {
			if (k->k_where == where)
				return;
			if (k->k_where != UNKNOWN &&
			    file->k_works[k->k_where] != 0)
				file->k_works[k->k_where]--;
		}
		if (where != UNKNOWN && file->k_works[where] != UINT16_MAX)
			file->k_works[where]++;
	}
	k->k_serial = file != NULL ? file->k_serial : 0;
	k->k_where = where;
}

/*
 * The entry for a key in one set of a table, or if "add" is set a new one if
 * there is none.  That takes the place of one that wasn't found again so far.
 * If all were, each loses a little, and nothing is added this time.
 */
static struct known *
home_known_find(struct known set[KNOWN_WAYS], uint32_t key, bool add)
{
	struct known *k, *old = NULL;
	u_int i;

	KASSERT(mutex_owned(&home_klock));

	for (i = 0; i < KNOWN_WAYS; i++) {
		k = &set[i];
		if (k->k_key == key)
			return k;
		if (old == NULL || (old->k_key != 0 && (k->k_key == 0 ||
		    k->k_again < old->k_again)))
			old = k;
	}
	if (!add)
		return NULL;
	if (old->k_key != 0 && old->k_again != 0) {
		for (i = 0; i < KNOWN_WAYS; i++)
			set[i].k_again--;
		return NULL;
	}
	/* Not always the same one of several. */
	if (old->k_key != 0) {
		k = &set[cprng_fast32() % KNOWN_WAYS];
		if (k->k_again == 0)
			old = k;
	}
	/* The file doesn't count a work any longer that is forgotten. */
	if (old->k_file != 0) {
		home_known_set(old, home_known_find(
		    home_files[old->k_file % FILES_SETS], old->k_file, false),
		    UNKNOWN);
	}
	memset(old, 0, sizeof(*old));
	old->k_key = key;
	old->k_where = UNKNOWN;
	return old;
}

static struct known *
home_work_find(const struct sched_fit *sf, bool add)
{
	struct known *k;

	k = home_known_find(home_works[sf->sf_args % WORKS_SETS],
	    sf->sf_args, add);
	if (k != NULL)
		k->k_file = sf->sf_key;
	return k;
}

static struct known *
home_file_find(const struct sched_fit *sf, bool add)
{
	struct known *file;

	file = home_known_find(home_files[sf->sf_key % FILES_SETS],
	    sf->sf_key, add);
	if (file != NULL && file->k_serial == 0) {
		if (++home_serial == 0)
			home_serial = 1;
		file->k_serial = home_serial;
	}
	return file;
}


/*
 * A group with a larger cache than "here", or if "here" is NULL than any
 * other.  Of several one that nobody uses.  NULL if there is none.
 */
static const struct cpu_llc *
home_larger(const struct cpu_llc *here)
{
	const struct cpu_llc *llc = cpu_llcs, *best = NULL;
	u_int least = here != NULL ? here->llc_kb : UINT_MAX;

	do {
		if (here == NULL)
			least = MIN(least, llc->llc_kb);
		if (best == NULL || llc->llc_kb > best->llc_kb ||
		    (llc->llc_kb == best->llc_kb && llc->llc_kb > least &&
		    !home_unshared(best) && home_unshared(llc)))
			best = llc;
	} while ((llc = llc->llc_next) != cpu_llcs);
	return best->llc_kb > least ? best : NULL;
}

/*
 * How fast the CPUs of two groups are, to compare with each other only.  A
 * limit or heat often slows all of them, but shows only where something
 * runs.  So take what they run at now if both are busy, and else the best
 * of both.  False if it isn't known.
 */
static bool
home_speeds(const struct cpu_llc *here, const struct cpu_llc *there,
    u_int *from, u_int *to)
{
	const struct home_clock * const a = &home_clock[here->llc_index];
	const struct home_clock * const b = &home_clock[there->llc_index];

	if (a->hc_most == 0 || b->hc_most == 0)
		return false;
	if (a->hc_looks == HOME_SURE && b->hc_looks == HOME_SURE) {
		*from = a->hc_rate;
		*to = b->hc_rate;
	} else {
		*from = a->hc_most;
		*to = b->hc_most;
	}
	return true;
}

/*
 * A group with a smaller cache than "here", but faster CPUs as far as is
 * known: go by what they ran at, as the ranks of the firmware may say
 * nothing, or something else.  NULL if there is none with room.
 */
static const struct cpu_llc *
home_faster(const struct cpu_llc *here, u_int ncpus)
{
	const struct cpu_llc *llc = cpu_llcs, *best = NULL;
	uint64_t rate, most = 0;
	u_int from, to;

	do {
		if (llc->llc_kb >= here->llc_kb || llc->llc_kb == 0)
			continue;
		if (!home_speeds(here, llc, &from, &to))
			rate = UINT_MAX;	/* see */
		else if ((rate = (uint64_t)to * 1024 / from) * 100 <=
		    1024 * (100 + HOME_DOUBT))
			continue;
		if (rate > most && home_cores(llc, true) >= ncpus) {
			best = llc;
			most = rate;
		}
	} while ((llc = llc->llc_next) != cpu_llcs);
	return best;
}

/*
 * What a process has done.
 */
static void
home_progress(struct proc *p, struct progress *sum)
{
	struct progress one;
	struct lwp *l;

	KASSERT(mutex_owned(p->p_lock));

	*sum = p->p_progress;
	LIST_FOREACH(l, &p->p_lwps, l_sibling) {
		progress_get(l, &one);
		sum->pg_ins += one.pg_ins;
		sum->pg_ref += one.pg_ref;
		sum->pg_act += one.pg_act;
		sum->pg_stall += one.pg_stall;
		sum->pg_mem += one.pg_mem;
		sum->pg_near += one.pg_near;
		sum->pg_large += one.pg_large;
	}
}

/*
 * The same with the CPU time it had, and when that was.  The times are in
 * units of 2^-32 s, and only good for differences.
 */
static void
home_sum(struct proc *p, struct progress *sum, uint64_t *cpu, uint64_t *when)
{
	struct bintime tm, now;
	struct lwp *l;

	home_progress(p, sum);
	tm = p->p_rtime;
	LIST_FOREACH(l, &p->p_lwps, l_sibling)
		addrulwp(l, &tm);
	binuptime(&now);
	*cpu = (uint64_t)tm.sec << 32 | tm.frac >> 32;
	*when = (uint64_t)now.sec << 32 | now.frac >> 32;
}

/*
 * A program starts: where it did best before, or if it never did this work,
 * where most of what the file did does best.  And note when to try it.
 */
static u_int
home_begin(struct sched_fit *sf)
{
	const struct cpu_llc *llc;
	struct known *k, *work;
	u_int where = UNKNOWN, i;

	sf->sf_due = HOME_BUDGET;
	mutex_enter(&home_klock);
	if ((k = work = home_work_find(sf, false)) != NULL) {
		if (k->k_again != UINT8_MAX)
			k->k_again++;
		where = k->k_where;
		sf->sf_rest = k->k_rest;
		sf->sf_due = MAX(k->k_next, HOME_BUDGET);
		sf->sf_due -= MIN(sf->sf_due, k->k_ran);
		/*
		 * The other place is only known from a trial, or not at all.
		 * While others use it a run there would say nothing.
		 */
		if (where == FAST && k->k_big && k->k_speed[LARGE] == 0 &&
		    (llc = home_larger(NULL)) != NULL && home_unshared(llc))
			where = LARGE;
	}
	if ((k = home_file_find(sf, false)) != NULL) {
		if (k->k_again != UINT8_MAX)
			k->k_again++;
		for (i = 0; where == UNKNOWN && i < 2; i++) {
			if (k->k_works[i] >= 2 &&
			    k->k_works[i] > k->k_works[!i] * HOME_AGREE)
				where = i;
		}
		if (k->k_next > k->k_ran)
			sf->sf_due = MAX(sf->sf_due, k->k_next - k->k_ran);
	}
	/*
	 * Too much memory for a guess, and maybe never long enough for a
	 * trial: give it a whole run with the faster clock, now that this is
	 * only a small part of all.  If that is disturbed, wait for longer.
	 */
	if (where == UNKNOWN && work != NULL && work->k_whole != 0 &&
	    work->k_speed[FAST] == 0 && work->k_ran >= work->k_whole) {
		work->k_whole = MIN((uint64_t)work->k_ran * HOME_RARER,
		    UINT32_MAX);
		where = FAST;
	}
	mutex_exit(&home_klock);
	return where;
}

/*
 * The process executes a new program, from the file with these attributes and
 * under this name, which p_comm doesn't have yet.
 */
void
sched_home_exec(struct lwp *l, const struct vattr *va, const char *name,
    const char *args, size_t len)
{
	struct proc * const p = l->l_proc;
	struct sched_fit * const sf = &p->p_fit;
	const struct cpu_llc *llc;
	uint32_t key, word;
	u_int next = 0;

	KASSERT(mutex_owned(p->p_lock));

	atomic_store_relaxed(&p->p_home, NULL);
	memset(sf, 0, sizeof(*sf));
	sf->sf_first = sf->sf_scan = home_ticks(p);
	sf->sf_start = getticks();
	sf->sf_where = UNKNOWN;

	if (atomic_load_acquire(&home_on) == 0)
		return;

	/* A file that was written to is another program. */
	key = hash32_buf(&va->va_fsid, sizeof(va->va_fsid), HASH32_BUF_INIT);
	key = hash32_buf(&va->va_fileid, sizeof(va->va_fileid), key);
	key = hash32_buf(&va->va_size, sizeof(va->va_size), key);
	key = hash32_buf(&va->va_mtime.tv_sec, sizeof(va->va_mtime.tv_sec),
	    key);
	key = hash32_buf(&va->va_mtime.tv_nsec, sizeof(va->va_mtime.tv_nsec),
	    key);
	/* That of a script is its interpreter: go by the name as well. */
	key = hash32_str(name, key);
	sf->sf_key = MAX(murmurhash2(&key, sizeof(key), 0), 1);

	/*
	 * A program may do very different work.  If it did the same before,
	 * go by that, and else by what it did last.
	 */
	key = hash32_buf(&len, sizeof(len), key);
	key = hash32_buf(args, MIN(len, HOME_ARGS), key);
	sf->sf_args = MAX(murmurhash2(&key, sizeof(key), 0), 1);
	home_progress(p, &sf->sf_begun);

	if (home_counts) {
		sf->sf_where = home_begin(sf);
		if (sf->sf_where != FAST || (llc = home_larger(NULL)) == NULL ||
		    (llc = home_faster(llc, 1)) == NULL)
			return;
		home_ev_known.ev_count++;
		atomic_store_release(&p->p_home, llc);
		sched_fetch(l, llc, &next);
		return;
	}

	key = sf->sf_key;
	if (!home_recall(key, &word))
		return;
	if (__SHIFTOUT(word, KNOWN_USES) == 0)
		return;

	llc = cpu_llcs;
	while (llc->llc_index != __SHIFTOUT(word, KNOWN_LLC)) {
		if ((llc = llc->llc_next) == cpu_llcs)
			return;
	}
	if (!home_unshared(llc))
		return;
	atomic_store_relaxed(&home_known[key % KNOWN_SIZE],
	    word - __SHIFTIN(1, KNOWN_USES));
	home_ev_known.ev_count++;
	sf->sf_next = MAX((u_int)getticks() +
	    home_ms(home_about(HOME_AGAIN * 1000)), 1);
	atomic_store_release(&p->p_home, llc);
	sched_fetch(l, llc, &next);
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
home_current(struct proc *p, bool *split)
{
	const struct cpu_llc *llc = NULL, *one;
	struct lwp *l;
	bool ok = true;

	*split = false;

	LIST_FOREACH(l, &p->p_lwps, l_sibling) {
		lwp_lock(l);
		one = l->l_stat == LSONPROC ? l->l_cpu->ci_llc : NULL;
		if (l->l_affinity != NULL || l->l_psid != PS_NONE ||
		    l->l_class != SCHED_OTHER ||
		    (one != NULL && llc != NULL && one != llc))
			ok = false;
		lwp_unlock(l);
		if (!ok) {
			*split = true;
			return NULL;
		}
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
 * home_waits: how much of its time a program waited for memory between two
 * sums, about and at most.  Nothing changes if it didn't run.
 */
static void
home_waits(const struct progress *was, const struct progress *sum,
    u_int *about, u_int *most)
{
	const uint64_t act = sum->pg_act - was->pg_act;
	uint64_t far, lines, stall;

	if (act == 0)
		return;
	stall = MIN(sum->pg_stall - was->pg_stall, act) * HOME_ONE / act;
	lines = sum->pg_mem - was->pg_mem;
	far = lines * HOME_FAR;
	*about = stall * far / MAX(far + sum->pg_near - was->pg_near, 1);
	*most = MAX(*about, MIN(stall,
	    MIN(lines * HOME_DEAR, act) * HOME_ONE / act));
}

/*
 * Note the work of a process since the last scan, and compare it with that
 * of the scans before and after it, just as a trial does.  As nothing was
 * moved this gives what the result of a trial is by chance alone.
 *
 * And note how much of the time it waited for memory.  The CPU counts how
 * long it waits for loads, but not for which.  What a cache line costs is
 * different for each program, as many can be on their way at once; but one
 * from memory costs about HOME_FAR times that of one from the last level
 * cache in all of them.  Returns whether that is known for this time.
 */
static bool
home_note(struct proc *p)
{
	struct sched_fit * const sf = &p->p_fit;
	struct progress sum;
	uint64_t cpu, when, work = 0;
	int64_t diff;

	home_sum(p, &sum, &cpu, &when);
	if (sf->sf_look == home_look - 1)
		work = home_work(home_rate(sum.pg_ins - sf->sf_last.pg_ins,
		    sum.pg_ref - sf->sf_last.pg_ref),
		    home_share(cpu - sf->sf_cpu, when - sf->sf_when));
	if (work != 0)
		home_waits(&sf->sf_last, &sum, &sf->sf_stall, &sf->sf_most);
	sf->sf_last = sum;
	sf->sf_cpu = cpu;
	sf->sf_when = when;
	sf->sf_look = home_look;
	/* That it runs at another speed after a move is not by chance. */
	if (work == 0 || sf->sf_cold) {
		sf->sf_speeds = 0;
		return work != 0;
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
	return true;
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
 *
 * What counts is how fast a program would run there.  A CPU that just woke up
 * is slow for a moment, and so is one that only takes interrupts: leave out
 * the times in which the group had next to nothing to do, and believe that
 * it became slower only bit by bit.  Else a group that was idle looks slow,
 * and new programs are sent away from it.
 *
 * It may take most of a second until a group that was idle is fast.  So the
 * first looks only show the best so far, and don't count before there are
 * enough of them in a row: short programs with pauses only see slow CPUs.
 * What it ran at before it was idle is no longer true, but the best of all
 * times is kept, see home_speeds().  That needs looks at a program that runs
 * alone: CPUs are slower while many are busy, and a group that was only seen
 * like that would look slow next to one with a single program.
 *
 * That may be too low, if it is from a time when something slowed down all
 * CPUs or many of them.  Then nothing would run there again to show it.  So
 * forget it when only others were busy for some time, and let some program
 * see.
 */
static void
home_clocks(void)
{
	static u_int last;
	const u_int now = getticks();
	const u_int since = now - last;
	const uint64_t enough = (uint64_t)HOME_RATED *
	    hztoms(MIN(since, (u_int)hz * 10));
	const struct cpu_info *ci;
	const struct cpu_llc *llc;
	struct home_clock *hc;
	uint64_t act, ref, one, two;
	bool busy = false;
	u_int i, slot, rate;

	last = now;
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
		hc->hc_act = act;
		hc->hc_ref = ref;
		if (two < MAX(enough, HOME_RATED)) {
			hc->hc_looks = hc->hc_alone = 0;
			if (now - hc->hc_when > (u_int)hz * HOME_FORGET)
				hc->hc_most = 0;
			continue;
		}
		hc->hc_when = now;
		busy = true;
		rate = one / (two >> 10);
		if (hc->hc_most != 0 && rate > hc->hc_most)
			hc->hc_most += (rate - hc->hc_most + 1) / 2;
		if (hc->hc_looks < HOME_SURE) {
			hc->hc_rate = hc->hc_looks == 0 ? rate :
			    MAX(hc->hc_rate, rate);
			hc->hc_looks++;
		} else if (rate >= hc->hc_rate)
			hc->hc_rate += (rate - hc->hc_rate + 1) / 2;
		else
			hc->hc_rate -= howmany(hc->hc_rate - rate,
			    HOME_SLOWER);
		if (home_loud(llc, 1))
			hc->hc_alone = 0;
		else if (hc->hc_alone < HOME_SURE &&
		    ++hc->hc_alone == HOME_SURE && hc->hc_most == 0)
			hc->hc_most = hc->hc_rate;
	} while ((llc = llc->llc_next) != cpu_llcs);
	/* If nobody ran, no program was kept away: don't count that time. */
	for (i = 0; !busy && i < cpu_nllc; i++)
		home_clock[i].hc_when += since;
}

/*
 * What the slower clock costs a program where the cache is large.
 */
static int
home_clock_gain(void)
{
	const struct cpu_llc *large, *fast;
	u_int from, to;

	if ((large = home_larger(NULL)) == NULL ||
	    (fast = home_faster(large, 0)) == NULL ||
	    !home_speeds(fast, large, &from, &to) || to >= from)
		return 0;
	return HOME_ONE - (int)((uint64_t)to * HOME_ONE / from);
}

/*
 * The memory that fits in the small cache with some room to spare, in pages.
 */
static segsz_t
home_small(void)
{
	const struct cpu_llc *llc = cpu_llcs;
	u_int least = UINT_MAX;

	do {
		least = MIN(least, llc->llc_kb);
	} while ((llc = llc->llc_next) != cpu_llcs);
	return ((segsz_t)least * 7 / 8) >> (PAGE_SHIFT - 10);
}

/*
 * What a program that runs where the cache is small would gain where it is
 * larger: the time that it waits for memory, less what is left of that when
 * it does best here all the same, and less what a slower clock costs.  Many
 * programs wait for a moment now and then.  So sum up what is seen at each
 * look, less some doubt, and begin anew when nothing is left (E. S. Page,
 * Continuous Inspection Schemes, Biometrika 41, 1954).  Returns true if the
 * program should go there.
 */
static bool
home_need(struct sched_fit *sf)
{
	const int doubt = HOME_ONE * HOME_DOUBT / 100;
	int gain;

	gain = (int)sf->sf_stall - (int)sf->sf_rest - home_clock_gain();
	gain = MIN(gain, HOME_ONE * HOME_BURST / 100);
	sf->sf_lead = MAX(sf->sf_lead + gain - doubt, 0);
	/* While there is no room, don't count for ever. */
	sf->sf_lead = MIN(sf->sf_lead, HOME_ONE * HOME_CLEAR * 2 / 100);
	return sf->sf_lead > HOME_ONE * HOME_CLEAR / 100;
}

/*
 * What was found while a program ran: it does best there, and is tried again
 * only when it ran for several times as long.
 */
static void
home_found(struct sched_fit *sf, u_int where, u_int ran, bool plain)
{
	const u_int rarer = plain ? HOME_RARER * HOME_RARE : HOME_RARER;
	struct known *k, *file;

	if (where != UNKNOWN)
		sf->sf_where = where;
	sf->sf_due = MIN(ran, UINT_MAX / 2 / rarer) * rarer;
	if (sf->sf_key == 0)
		return;
	mutex_enter(&home_klock);
	file = home_file_find(sf, true);
	if (file != NULL)
		file->k_next = MIN((uint64_t)file->k_ran + ran +
		    (file->k_ran + (uint64_t)ran) / 2, UINT32_MAX);
	if ((k = home_work_find(sf, true)) != NULL) {
		if (where != UNKNOWN) {
			home_known_set(k, file, where);
			k->k_rest = sf->sf_rest;
			/* Whole runs from before say something else. */
			k->k_speed[LARGE] = k->k_speed[FAST] = 0;
		}
		sf->sf_due = MIN(((uint64_t)k->k_ran + ran) * rarer,
		    UINT32_MAX);
		k->k_next = sf->sf_due;
		sf->sf_due -= MIN(sf->sf_due, k->k_ran);
	}
	mutex_exit(&home_klock);
}

/*
 * Whether a process has or had more memory than fits in the small cache.  It
 * may be about to exit or to execute something: then that doesn't matter.
 */
static bool
home_big(struct proc *p)
{
	bool big;

	if (!rw_tryenter(&p->p_reflock, RW_READER))
		return false;
	big = p->p_vmspace->vm_rssmax > home_small();
	rw_exit(&p->p_reflock);
	return big;
}

/*
 * A busy program where the cache is small: if it needs the larger one and
 * nobody else uses that, it goes there.  Then it has no home: that is where
 * it would have been without all this.
 *
 * Many programs work in phases, and the need may only be that of one.  So
 * this is a visit, and each is longer than the one before.  The need is
 * remembered, but no longer if the program doesn't show it again soon after
 * it is back.  One that is calm enough for a trial stays as long again for
 * that.
 */
static void
home_watch(struct proc *p, const struct cpu_llc *here, bool noted, u_int ran,
    u_int ncpus)
{
	struct sched_fit * const sf = &p->p_fit;
	const struct cpu_llc *there;

	if (here == NULL)
		return;
	if ((there = home_larger(here)) == NULL) {
		if (sf->sf_back == 0 || ran < sf->sf_back ||
		    (ran - sf->sf_back < sf->sf_stay &&
		    sf->sf_calm >= HOME_CALM && home_promising(sf)) ||
		    (there = home_faster(here, ncpus)) == NULL)
			return;
		sf->sf_back = 0;
		sf->sf_left = ran;
		sf->sf_lead = 0;
		sf->sf_cold = true;
		home_ev_back.ev_count++;
		home_move(p, there, there);
		return;
	}
	/* While it fills the cache again it always waits for memory. */
	if (!noted || sf->sf_cold) {
		sf->sf_cold = false;
		return;
	}
	if (!home_need(sf) || !home_unshared(there) || !home_big(p)) {
		if (sf->sf_stay != 0 && sf->sf_where == LARGE &&
		    ran - sf->sf_left >= HOME_PROVE)
			home_found(sf, FAST, ran, false);
		return;
	}
	home_ev_needed.ev_count++;
	sf->sf_lead = 0;
	sf->sf_rest = 0;
	sf->sf_cold = true;
	home_found(sf, LARGE, ran, false);
	sf->sf_stay = MIN(MAX(sf->sf_stay * HOME_RARER, HOME_STAY),
	    UINT_MAX / 8);
	sf->sf_back = sf->sf_due = ran + sf->sf_stay;
	home_move(p, NULL, there);
}

/*
 * A trial of a program that ran for so long is over.
 */
static void
home_tried(struct sched_fit *sf, const struct trial *t, int verdict,
    bool settled, bool plain, u_int ran)
{

	sf->sf_lead = 0;
	sf->sf_cold = true;
	if (sf->sf_void != 0) {
		sf->sf_due = ran + sf->sf_void * 1000;
		return;
	}
	if (settled)
		sf->sf_back = 0;
	/* It waits for memory there, but not for so much that it matters. */
	sf->sf_rest = verdict > 0 ?
	    MAX((int)t->t_about - home_clock_gain(), 0) : 0;
	home_found(sf, !settled ? UNKNOWN : verdict > 0 ? FAST : LARGE,
	    ran, plain);
}

/*
 * How long the program ran, in ms: the CPU time, but not more than the time
 * since it started.  What it learns has to be worth the time that the user
 * waits for it, and that isn't longer with more threads.
 */
static u_int
home_ran(const struct sched_fit *sf, uint64_t n)
{
	uint64_t ran, all;

	ran = (n - sf->sf_first) * 1000 / (stathz != 0 ? stathz : hz);
	if (sf->sf_key != 0) {
		all = (uint64_t)(u_int)(getticks() - sf->sf_start) * 1000 / hz;
		ran = MIN(ran, all);
	}
	return MIN(ran, UINT_MAX / 2);
}

/*
 * A program is done.  Note what the whole run says of it: that costs nothing,
 * and the next one begins where this one would have done best.
 */
void
sched_home_exit(struct proc *p)
{
	struct sched_fit * const sf = &p->p_fit;
	const struct cpu_llc *here;
	struct known *k, *file;
	struct progress sum, d;
	u_int about = 0, most = 0, ran, where;
	uint32_t ins, speed, other;
	bool big, whole;
	int gain;

	if (atomic_load_acquire(&home_on) == 0 || !home_counts ||
	    sf->sf_key == 0)
		return;

	mutex_enter(p->p_lock);
	home_progress(p, &sum);
	ran = home_ran(sf, home_ticks(p));
	mutex_exit(p->p_lock);

	d.pg_ins = sum.pg_ins - sf->sf_begun.pg_ins;
	d.pg_ref = sum.pg_ref - sf->sf_begun.pg_ref;
	d.pg_act = sum.pg_act - sf->sf_begun.pg_act;
	d.pg_stall = sum.pg_stall - sf->sf_begun.pg_stall;
	d.pg_near = sum.pg_near - sf->sf_begun.pg_near;
	d.pg_large = sum.pg_large - sf->sf_begun.pg_large;
	gain = home_clock_gain();
	big = p->p_vmspace->vm_rssmax > home_small();

	/* In one place all the time, or nearly so? */
	where = d.pg_ref == 0 ? UNKNOWN :
	    d.pg_large < d.pg_ref / 10 ? FAST :
	    d.pg_large > d.pg_ref - d.pg_ref / 10 ? LARGE : UNKNOWN;
	/* And without others that disturbed it, most of the time? */
	here = curcpu()->ci_llc;
	whole = where != UNKNOWN && ran >= HOME_WHOLE && !sf->sf_wide &&
	    sf->sf_loud * 4 <= sf->sf_seen &&
	    (sf->sf_seen != 0 || !home_loud(here, 0));
	speed = home_rate(d.pg_ins, d.pg_ref);
	ins = MIN(d.pg_ins >> 20, UINT32_MAX);

	mutex_enter(&home_klock);
	file = home_file_find(sf, true);
	if (file != NULL)
		file->k_ran = MIN((uint64_t)file->k_ran + ran, UINT32_MAX);
	if ((k = home_work_find(sf, true)) == NULL)
		goto out;
	k->k_ran = MIN((uint64_t)k->k_ran + ran, UINT32_MAX);
	k->k_big = big;

	if (whole && speed != 0) {
		k->k_speed[where] = speed;
		k->k_ins[where] = ins;
		if (where == LARGE && k->k_whole == 0)
			k->k_whole = MIN((uint64_t)ran * HOME_SHARE,
			    UINT32_MAX);
		other = k->k_ins[!where];
		/* Both do the same work: the faster one wins. */
		if (k->k_speed[!where] != 0 &&
		    MAX(ins, other) - MIN(ins, other) <=
		    MAX(ins, other) / HOME_SAME) {
			home_ev_whole.ev_count++;
			if ((uint64_t)k->k_speed[FAST] * 100 >
			    (uint64_t)k->k_speed[LARGE] * 101) {
				home_known_set(k, file, FAST);
				if (where == FAST) {
					home_waits(&sf->sf_begun, &sum, &about,
					    &most);
					k->k_rest = MAX((int)about - gain, 0);
				}
			} else if ((uint64_t)k->k_speed[FAST] * 101 <
			    (uint64_t)k->k_speed[LARGE] * 100) {
				home_known_set(k, file, LARGE);
				k->k_rest = 0;
			}
		}
	}

	/*
	 * Nothing known of it: what fits in the small cache needs no larger
	 * one, and neither does what hardly waited for that, even if each of
	 * its lines were as slow as can be.  A CPU doesn't count all lines
	 * that it fetches, so that this is only what to try next.
	 */
	if (k->k_where == UNKNOWN && !sf->sf_wide && (!big ||
	    (where == LARGE && gain > 0 && d.pg_act != 0 &&
	    MIN(d.pg_stall, d.pg_near * HOME_DEAR) <
	    d.pg_act / HOME_ONE * gain)))
		home_known_set(k, file, FAST);
out:
	mutex_exit(&home_klock);
}

/*
 * What faster CPUs are worth in cache when a program has to be placed that
 * has no home: see sched_spreadcpu(), and "fast" is what was set there.  One
 * that is known to need the cache goes by its share of that alone.  So does
 * an unknown one, unless the large cache is in use: with only a share of it
 * most do better with the faster clock.
 */
u_int
sched_home_weight(const struct proc *p, u_int fast)
{
	const struct cpu_llc *llc;

	if (atomic_load_acquire(&home_on) == 0 || !home_counts)
		return fast;
	if (p->p_fit.sf_key != 0 && p->p_fit.sf_where != UNKNOWN)
		return 1;
	if ((llc = home_larger(NULL)) == NULL || home_unshared(llc))
		return 1;
	return MAX(fast, HOME_BUSY);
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
	u_int busy, due, late, most, ncpus, ran, latest = 0;
	bool found = false, noted, restless = false, split, loud;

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
		if (busy >= MIN(home_ms2ticks(HOME_SCAN / 2),
		    howmany(nticks, 2)))
			home_quiet = false;
		if (busy < howmany(nticks, 2))
			continue;
		/* All it did, it did since the last scan? */
		if (busy == n - sf->sf_first)
			restless = true;
		mutex_enter(p->p_lock);
		/* It has just executed another program: that didn't run yet. */
		if (n < sf->sf_first)
			goto next;
		noted = home_note(p);
		ncpus = MAX((busy + nticks / 2) / nticks, 1);
		here = home_current(p, &split);
		home = p->p_home;
		if (home != NULL) {
			/* One that sleeps just now isn't away. */
			if (here == home)
				sf->sf_away = 0;
			else if (here != NULL || split)
				sf->sf_away++;
			most = home_cores(home, false);
			if (ncpus > (home_counts ? most : most / 2 + 1) ||
			    sf->sf_away > (sf->sf_sure ? HOME_AWAY :
			    HOME_UNSURE)) {
				/* It has grown, or finds no room there. */
				home_ev_left.ev_count++;
				home_move(p, NULL, NULL);
				sf->sf_away = 0;
				sf->sf_sure = false;
				sf->sf_wide = ncpus > most;
				goto next;
			}
			home_move(p, home, home);
		}
		loud = false;
		if (home_counts) {
			loud = home_loud(here, ncpus);
			if (sf->sf_seen == UINT16_MAX) {
				sf->sf_seen /= 2;
				sf->sf_loud /= 2;
			}
			sf->sf_seen++;
			sf->sf_loud += loud;
			if (here != NULL && ncpus > home_cores(here, false))
				sf->sf_wide = true;
		}
		if (n - sf->sf_first < home_ms2ticks(HOME_FIRST))
			goto next;
		if (home_counts) {
			ran = home_ran(sf, n);
			home_watch(p, here, noted, ran, ncpus);
			/* A child that executes nothing has no budget yet. */
			due = sf->sf_key != 0 ? sf->sf_due :
			    MAX(sf->sf_due, HOME_BUDGET);
			if (sf->sf_cold || loud || ran < due ||
			    sf->sf_calm < HOME_CALM || here == NULL ||
			    home_larger(here) != NULL)
				goto next;
		}
		if (sf->sf_rounds == 0 && !home_promising(sf))
			goto next;
		if (sf->sf_next == 0)
			sf->sf_next = MAX(now, 1);
		late = now - sf->sf_next;
		if (late >= -(HOME_MAXWAIT * 3 / 2 + 1U) * hz ||	/* not yet */
		    (found && late <= latest) || here == NULL ||
		    (home != NULL && here != home) ||
		    ncpus > home_cores(here, false) / 2 ||
		    (there = home_counts ? home_faster(here, ncpus) :
		    home_other(p, here, ncpus)) == NULL ||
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
		sf->sf_last = sum;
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
		ref = sum.pg_ref - sf->sf_last.pg_ref;
		share = home_share(cpu - sf->sf_cpu, when - sf->sf_when);
		rate = home_rate(sum.pg_ins - sf->sf_last.pg_ins, ref);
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
			home_waits(&sf->sf_last, &sum, &t->t_about,
			    &t->t_most);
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

/*
 * home_plain: it is tried in the faster group, from the one with the larger
 * cache.  If even at most the time it waits for memory there is less than
 * the clock saves, no larger cache makes up for that.  The speeds of three
 * short windows tell less: a program changes what it does, and here the
 * cache was empty.  That only adds to the waits.
 */
static bool
home_plain(const struct trial *t)
{
	u_int large, fast;

	if (!home_counts || home_larger(t->t_there) != t->t_here ||
	    !home_speeds(t->t_there, t->t_here, &fast, &large))
		return false;
	return (int)t->t_most + (int)((uint64_t)large * HOME_ONE / fast) -
	    HOME_ONE <= HOME_ONE * HOME_DOUBT / 100;
}

static void
home_try(struct trial *t)
{
	const struct cpu_llc *home = t->t_here;
	struct sched_fit *sf;
	struct proc *p;
	int64_t before, there = -1, after = -1;
	int verdict = 0;
	bool lean = false, settled = true, plain = false, loss = false;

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
		t->t_most = HOME_ONE;
		there = home_window(t, t->t_there, false);
		plain = there >= 0 && home_plain(t);
		/* Back, whatever that was, unless it is plain. */
		if (!plain && home_send(t, t->t_here, t->t_here) && there >= 0) {
			kpause("homeback", false, home_settle(), NULL);
			after = home_window(t, t->t_here, false);
		}
	}

	if ((p = home_find(t)) == NULL) {
		home_ev_void.ev_count++;
		return;
	}
	sf = &p->p_fit;
	if (plain) {
		home_ev_plain.ev_count++;
		sf->sf_void = 0;
		sf->sf_rounds = 0;
		sf->sf_sum = sf->sf_sum2 = 0;
		sf->sf_drift = 0;
		sf->sf_wait = HOME_WAIT;
		sf->sf_next = getticks() +
		    home_ms(home_about(sf->sf_wait * 1000));
		home = t->t_there;
		verdict = 1;
	} else if (after < 0) {
		/* Where programs come and go it won't be better soon. */
		home_ev_void.ev_count++;
		sf->sf_void = sf->sf_void == 0 ? HOME_AGAIN :
		    MIN(sf->sf_void * 2, HOME_MAXWAIT);
		sf->sf_next = getticks() +
		    home_ms(home_about(sf->sf_void * 1000));
	} else if (sf->sf_void = 0, home_decide(sf, t->t_busy, t->t_noise,
	    before, there, after, &verdict, &lean)) {
		loss = verdict < 0 && -sf->sf_sum / (int)sf->sf_rounds >
		    HOME_ONE * HOME_PLAIN / 100;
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
		if (verdict != 0) {
			sf->sf_sure = true;
			if (!home_counts)
				home_learn(sf, home);
		}
	} else {
		settled = false;
		sf->sf_next = getticks() +
		    home_ms(home_about(sf->sf_rounds * HOME_SOON));
	}
	if (home_counts) {
		home_tried(sf, t, verdict, settled, loss,
		    home_ran(sf, home_ticks(p)));
		home_anew();
		home_move(p, verdict > 0 ? home : NULL, home);
		mutex_exit(p->p_lock);
		return;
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

		/* Let an idle machine sleep. */
		pause = home_quiet ? MIN(pause * 2, HOME_IDLE) : HOME_SCAN;
		mutex_exit(&home_lock);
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
		/* These stay, as sched_home_exec() may be looking at them. */
		if (home_next == NULL) {
			home_next = kmem_zalloc(cpu_nllc *
			    sizeof(home_next[0]), KM_SLEEP);
			home_clock = kmem_zalloc(cpu_nllc *
			    sizeof(home_clock[0]), KM_SLEEP);
			/* With caches all the same there is just the clock. */
			if (progress_memory() && home_larger(NULL) != NULL) {
				mutex_init(&home_klock, MUTEX_DEFAULT,
				    IPL_NONE);
				home_works = kmem_zalloc(WORKS_SETS *
				    sizeof(home_works[0]), KM_SLEEP);
				home_files = kmem_zalloc(FILES_SETS *
				    sizeof(home_files[0]), KM_SLEEP);
				home_counts = true;
			}
		}
		atomic_store_release(&home_on, on);
		error = kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL,
		    home_thread, NULL, &home_lwp, "schedhome");
		if (error) {
			home_on = 0;
			home_lwp = NULL;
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
 * All CPUs run, but no program yet.  Turn this on where one cache is larger
 * and the CPUs count how long programs wait for memory: there what is learned
 * costs next to nothing.  With only the clock to go by it has to be asked for.
 */
void
sched_home_default(void)
{

	if (cpu_nllc < 2 || !progress_memory() || home_larger(NULL) == NULL)
		return;
	if (home_set(1) == 0)
		sched_prefer_fast();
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

void
sched_home_default(void)
{
}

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
sched_home_exec(struct lwp *l, const struct vattr *va, const char *name,
    const char *args, size_t len)
{
}

void
sched_home_exit(struct proc *p)
{
}

u_int
sched_home_weight(const struct proc *p, u_int fast)
{

	return fast;
}

#endif
