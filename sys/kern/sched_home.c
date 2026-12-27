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
 * A guess is for one program alone with a cache.  It does not send a second
 * one to a larger cache that is in use; a trial, which measures both, can.
 * But if both have been looked at long enough, and the second one gains more
 * by a margin, they change places, see home_swap() and SchedSwap.tla.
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
#include <sys/sched.h>
#include <sys/sdt.h>
#include <sys/sysctl.h>
#include <sys/vnode.h>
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
#define	HOME_ARRIVE	30	/* ms: until a program is where it was sent */
#define	HOME_RATED	1000000	/* cycles per ms to tell how fast a group is */
#define	HOME_SLOWER	16	/* one part of this is new, if that is less */
#define	HOME_SURE	8	/* looks at a busy group to know its clock */
#define	HOME_FORGET	300	/* s: idle for so long, it is known no more */
#define	HOME_FAR	3	/* so many times as long takes one from memory */

/* See home_guess().  In percent of the time the program runs. */
#define	HOME_DEAR	400	/* cycles at most that such a line costs */
#define	HOME_VOIDS	4	/* s: with a longer sf_void go by a guess */
#define	HOME_TOLD	8	/* looks to learn from what a trial said */
#define	HOME_CHANCE	2000	/* ms: then wait so long for another trial */
#define	HOME_CALM	4	/* changes to tell how restless one is */
#define	HOME_DOUBTS	3	/* looks that don't tell before a trial */
#define	HOME_DOUBT	2	/* a smaller gain speaks against it */
#define	HOME_CLEAR	25	/* the sum that is enough */
#define	HOME_BURST	15	/* one look adds no more: it takes two */
#define	HOME_FADE	256	/* looks until sf_rest is a third */
#define	HOME_MEMORY	64	/* looks that the mean is of, at most */
#define	HOME_STAY	500	/* ms: until the first guess is checked */
#define	HOME_PLAIN	5	/* %: twice the gain, twice that; */
#define	HOME_PLAINEST	4	/* but no more than this many times */
#define	HOME_RECALL	2000	/* ms: the same if only memory sent it there */
#define	HOME_KNOWN	8000	/* ms: the same if it was good before */
#define	HOME_LONG	64000	/* ms: it doubles up to this */
#define	HOME_SEEN	8	/* looks at each before one takes the place */
#define	HOME_MORE	3	/* of the other, and so much more it gains */

/*
 * What is known of programs: a table of words, read and written as a whole
 * and without a lock.  If two files share one, or an update is lost, a
 * program begins at the wrong place, and the trials take care of that.
 */
#define	KNOWN_SIZE	1024
#define	KNOWN_FILE	__BITS(31,12)	/* bits of sf_key */
#define	KNOWN_WHAT	__BITS(11,0)
/* From trials: */
#define	KNOWN_LLC	__BITS(9,4)	/* llc_index */
#define	KNOWN_USES	__BITS(3,0)	/* so often still; 0: nothing known */
#define	HOME_USES	8		/* without anything that confirms it */
/*
 * From guesses.  All that is measured fits, or one would seem to gain less
 * after its next start, and lose its place to another just like it.
 *
 * Something that was confirmed is trusted for some starts, and the first
 * check comes later: a program that runs for a few seconds only would pay for
 * a check or a new guess each time.  See SchedKnown.tla.
 */
#define	KNOWN_TRUST	__BITS(11,10)	/* starts before it is doubted */
#define	HOME_KEEP	UINT_MAX	/* leave the trust as it is */
#define	KNOWN_MEAN	__BITS(9,4)	/* sf_mean + 16 %, in percent */
#define	KNOWN_LOOKS	__BITS(3,0)	/* sf_looks / 4 */
#define	HOME_GAIN	47		/* %: a larger one counts as this */
#define	HOME_ENOUGH	12		/* looks, at the least gain */

static volatile uint32_t home_known[KNOWN_SIZE] __cacheline_aligned;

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
	u_int		t_most;		/* time it waited for memory there */
};

/* Who has the largest cache and who else wants it, in one scan. */
struct rivals {
	struct proc	*r_holder;	/* it is the home of this one */
	struct proc	*r_rival;	/* gains most of those elsewhere */
	const struct cpu_llc *r_there;	/* the group with that cache */
	const struct cpu_llc *r_here;	/* where the rival runs */
	int		r_has;		/* sf_mean of the holder */
	int		r_mean;		/* that of the rival */
	uint32_t	r_key;		/* and what it executes */
	u_int		r_looks;	/* sf_looks of the holder */
	u_int		r_cpus;		/* that the holder keeps busy */
	u_int		r_ncpus;	/* the same of the rival */
	u_int		r_busy;		/* busy programs there */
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
static bool		home_wanted;	/* one waits for the largest cache */
static u_int		*home_next;	/* per group: see sched_fetch() */

/* How fast the CPUs of a group are. */
static struct home_clock {
	uint64_t	hc_act;		/* progress_clock() at the last look */
	uint64_t	hc_ref;
	u_int		hc_rate;	/* cycles in 1024 of constant rate */
	u_int		hc_most;	/* the highest so far; 0: not known yet */
	u_int		hc_when;	/* when the group was last busy */
	u_int		hc_looks;	/* at the busy group, up to HOME_SURE */
	volatile u_int	hc_sent;	/* when home_claim() gave it away */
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
static struct evcnt home_ev_plain =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "plainly faster");
static struct evcnt home_ev_again =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "guess checked");
static struct evcnt home_ev_known =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "known");
static struct evcnt home_ev_left =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "given up");
static struct evcnt home_ev_swapped =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "sched home", "changed places");
EVCNT_ATTACH_STATIC(home_ev_trial);
EVCNT_ATTACH_STATIC(home_ev_moved);
EVCNT_ATTACH_STATIC(home_ev_stayed);
EVCNT_ATTACH_STATIC(home_ev_void);
EVCNT_ATTACH_STATIC(home_ev_guessed);
EVCNT_ATTACH_STATIC(home_ev_plain);
EVCNT_ATTACH_STATIC(home_ev_again);
EVCNT_ATTACH_STATIC(home_ev_known);
EVCNT_ATTACH_STATIC(home_ev_left);
EVCNT_ATTACH_STATIC(home_ev_swapped);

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
 * The same, and take it: until a program that was sent there arrives all
 * CPUs are still idle.
 */
static bool
home_claim(const struct cpu_llc *llc)
{
	volatile u_int * const sent = &home_clock[llc->llc_index].hc_sent;
	const u_int now = getticks(), last = atomic_load_relaxed(sent);

	return now - last > (u_int)home_ms(HOME_ARRIVE) &&
	    home_unshared(llc) && atomic_cas_uint(sent, last, now) == last;
}

/*
 * A program does well there: begin there the next time.
 */
static void
home_learn(const struct sched_fit *sf, const struct cpu_llc *llc)
{

	if (sf->sf_key == 0 || llc->llc_index > __SHIFTOUT_MASK(KNOWN_LLC))
		return;
	atomic_store_relaxed(&home_known[sf->sf_key % KNOWN_SIZE],
	    (sf->sf_key & KNOWN_FILE) | __SHIFTIN(llc->llc_index, KNOWN_LLC) |
	    __SHIFTIN(HOME_USES, KNOWN_USES));
}

/*
 * The same for what it would gain from a larger cache.  The trust is that of
 * the file: a look at one of its processes leaves it as it is.
 */
static void
home_learn_mean(const struct sched_fit *sf, u_int nlooks, u_int trust)
{
	volatile uint32_t *known;
	uint32_t word;
	const u_int most = __SHIFTOUT_MASK(KNOWN_MEAN);
	const int mean = (sf->sf_mean * 100 + 16 * HOME_ONE + HOME_ONE / 2) /
	    HOME_ONE;
	/* Up or down by chance, or programs with few looks never add up. */
	const u_int looks = (nlooks + cprng_fast32() % 4) / 4;

	if (sf->sf_key == 0)
		return;
	known = &home_known[sf->sf_key % KNOWN_SIZE];
	if (trust == HOME_KEEP) {
		word = atomic_load_relaxed(known);
		trust = ((word ^ sf->sf_key) & KNOWN_FILE) == 0 ?
		    __SHIFTOUT(word, KNOWN_TRUST) : 0;
	}
	if (sf->sf_mean <= HOME_ONE * HOME_DOUBT / 100)
		trust = 0;
	atomic_store_relaxed(known,
	    (sf->sf_key & KNOWN_FILE) | __SHIFTIN(trust, KNOWN_TRUST) |
	    __SHIFTIN(mean < 0 ? 0 : MIN((u_int)mean, most), KNOWN_MEAN) |
	    __SHIFTIN(MIN(looks, __SHIFTOUT_MASK(KNOWN_LOOKS)), KNOWN_LOOKS));
}

/*
 * It does gain.  If that was known of it, then it needn't be looked at again
 * for some time.
 */
static void
home_confirm(struct sched_fit *sf)
{

	if (sf->sf_seen)
		home_learn_mean(sf, MAX(sf->sf_looks, HOME_ENOUGH),
		    __SHIFTOUT_MASK(KNOWN_TRUST));
	else
		home_learn_mean(sf, sf->sf_looks, HOME_KEEP);
	sf->sf_seen = true;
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
 * nothing, or something else.  If another program wants the larger cache then
 * any will do.  NULL if there is none with room.
 */
static const struct cpu_llc *
home_faster(const struct cpu_llc *here, u_int ncpus)
{
	const u_int least = home_wanted ? 0 : 100 + HOME_DOUBT;
	const struct cpu_llc *llc = cpu_llcs, *best = NULL;
	uint64_t rate, most = 0;
	u_int from, to;

	do {
		if (llc->llc_kb >= here->llc_kb || llc->llc_kb == 0)
			continue;
		if (!home_speeds(here, llc, &from, &to))
			rate = UINT_MAX;	/* see */
		else if ((rate = (uint64_t)to * 1024 / from) * 100 <=
		    1024 * least)
			continue;
		if (rate > most && home_cores(llc, true) >= ncpus) {
			best = llc;
			most = rate;
		}
	} while ((llc = llc->llc_next) != cpu_llcs);
	return best;
}

/*
 * The process executes a new program, from the file with these attributes and
 * under this name, which p_comm doesn't have yet.
 */
void
sched_home_exec(struct lwp *l, const struct vattr *va, const char *name)
{
	struct proc * const p = l->l_proc;
	struct sched_fit * const sf = &p->p_fit;
	const struct cpu_llc *llc;
	volatile uint32_t *known;
	uint32_t key, word;
	u_int looks, trust, next = 0;

	KASSERT(mutex_owned(p->p_lock));

	atomic_store_relaxed(&p->p_home, NULL);
	memset(sf, 0, sizeof(*sf));
	sf->sf_first = sf->sf_scan = home_ticks(p);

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
	key = murmurhash2(&key, sizeof(key), 0);
	key = MAX(key, 1);
	sf->sf_key = key;

	known = &home_known[key % KNOWN_SIZE];
	word = atomic_load_relaxed(known);
	if (((word ^ key) & KNOWN_FILE) != 0)
		return;

	if (home_counts) {
		sf->sf_mean = ((int)__SHIFTOUT(word, KNOWN_MEAN) - 16) *
		    HOME_ONE / 100;
		/* It may do other work now: that is to count soon. */
		looks = __SHIFTOUT(word, KNOWN_LOOKS) * 4;
		sf->sf_looks = MIN(looks, HOME_SEEN);
		sf->sf_seen = sf->sf_mean > HOME_ONE * HOME_DOUBT / 100;
		trust = __SHIFTOUT(word, KNOWN_TRUST);
		if (!sf->sf_seen || (int)looks * sf->sf_mean <
		    HOME_ENOUGH * HOME_ONE * HOME_DOUBT / 100 ||
		    (llc = home_larger(NULL)) == NULL ||
		    !home_claim(llc))
			return;
		home_ev_known.ev_count++;
		/*
		 * The same file may do very different work, and be gone
		 * before anybody looks.  So this is believed only a few
		 * times, unless one that runs for longer confirms it.
		 */
		(void)atomic_cas_32(known, word, trust != 0 ?
		    word - __SHIFTIN(1, KNOWN_TRUST) :
		    (word & ~KNOWN_LOOKS) |
		    __SHIFTIN(__SHIFTOUT(word, KNOWN_LOOKS) / 2, KNOWN_LOOKS));
		sf->sf_stay = HOME_KNOWN;
		sf->sf_tried = true;
		sf->sf_cold = true;
		sf->sf_until = MAX((u_int)getticks() +
		    home_ms(home_about(HOME_RECALL << trust)), 1);
		atomic_store_release(&p->p_home, llc);
		sched_fetch(l, llc, &next);
		return;
	}
	if (__SHIFTOUT(word, KNOWN_USES) == 0)
		return;

	llc = cpu_llcs;
	while (llc->llc_index != __SHIFTOUT(word, KNOWN_LLC)) {
		if ((llc = llc->llc_next) == cpu_llcs)
			return;
	}
	if (!home_claim(llc))
		return;
	atomic_store_relaxed(known, word - __SHIFTIN(1, KNOWN_USES));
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
		sum->pg_stall += one.pg_stall;
		sum->pg_mem += one.pg_mem;
		sum->pg_near += one.pg_near;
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
 * home_waits: how much of its time a program waited for memory since the
 * counters in sf, about and at most.  Nothing changes if it didn't run.
 */
static void
home_waits(const struct sched_fit *sf, const struct progress *sum,
    u_int *about, u_int *most)
{
	const uint64_t act = sum->pg_act - sf->sf_act;
	uint64_t far, lines, stall;

	if (act == 0)
		return;
	stall = MIN(sum->pg_stall - sf->sf_load, act) * HOME_ONE / act;
	lines = sum->pg_mem - sf->sf_mem;
	far = lines * HOME_FAR;
	*about = stall * far / MAX(far + sum->pg_near - sf->sf_near, 1);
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
		work = home_work(home_rate(sum.pg_ins - sf->sf_ins,
		    sum.pg_ref - sf->sf_ref),
		    home_share(cpu - sf->sf_cpu, when - sf->sf_when));
	if (work != 0)
		home_waits(sf, &sum, &sf->sf_stall, &sf->sf_most);
	sf->sf_ins = sum.pg_ins;
	sf->sf_ref = sum.pg_ref;
	sf->sf_act = sum.pg_act;
	sf->sf_load = sum.pg_stall;
	sf->sf_mem = sum.pg_mem;
	sf->sf_near = sum.pg_near;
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
 * enough of them.  What it ran at before it was idle is no longer true, but
 * the best of all times is kept, see home_speeds().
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
			if (hc->hc_most != 0)
				hc->hc_looks = 0;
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
			if (++hc->hc_looks == HOME_SURE && hc->hc_most == 0)
				hc->hc_most = hc->hc_rate;
		} else if (rate >= hc->hc_rate)
			hc->hc_rate += (rate - hc->hc_rate + 1) / 2;
		else
			hc->hc_rate -= howmany(hc->hc_rate - rate,
			    HOME_SLOWER);
	} while ((llc = llc->llc_next) != cpu_llcs);
	/* If nobody ran, no program was kept away: don't count that time. */
	for (i = 0; !busy && i < cpu_nllc; i++)
		home_clock[i].hc_when += since;
}

/*
 * Whether trials said nothing so often that it isn't worth to wait for the
 * next one.  When the time for that has come it gets its chance, as what
 * was in the way may be gone.
 */
static bool
home_blind(struct sched_fit *sf)
{
	const u_int now = getticks();

	if (sf->sf_void <= HOME_VOIDS)
		return false;
	if ((int)(now - sf->sf_next) >= home_ms(HOME_CHANCE))
		sf->sf_next = now + home_ms(home_about(sf->sf_void * 1000));
	return (int)(now - sf->sf_next) < 0;
}

/*
 * What a program that runs where the cache is small would gain where it is
 * larger: the time that it waits for memory, less what was left of that when
 * it was there, and less what a slower clock costs.  Many programs wait for
 * a moment now and then.  So sum up what is seen at each look, less some
 * doubt, and begin anew when nothing is left (E. S. Page, Continuous
 * Inspection Schemes, Biometrika 41, 1954).  Returns true if the program
 * should go there.
 */
static bool
home_guess(struct sched_fit *sf, const struct cpu_llc *here,
    const struct cpu_llc *there)
{
	const int doubt = HOME_ONE * HOME_DOUBT / 100;
	u_int from, to;
	int gain, most;

	/* The clock there may not be known, until something runs there. */
	gain = (int)sf->sf_stall;
	if (home_speeds(here, there, &from, &to))
		gain += (int)((uint64_t)to * HOME_ONE / from) - HOME_ONE;
	/*
	 * A trial just measured what it gains.  What seems to be more than
	 * that is time it waits there as well.
	 */
	if (sf->sf_told != 0) {
		if (sf->sf_told == HOME_TOLD)
			sf->sf_rest = 0;
		gain = MAX(MIN(gain - sf->sf_mean, HOME_ONE), 0);
		sf->sf_rest = (int)sf->sf_rest + (gain - (int)sf->sf_rest) /
		    (HOME_TOLD + 1 - sf->sf_told);
		sf->sf_told--;
		return false;
	}
	gain -= (int)sf->sf_rest;
	/* What it did there may be long ago. */
	sf->sf_rest -= howmany(sf->sf_rest, HOME_FADE);
	most = gain + (int)(sf->sf_most - sf->sf_stall);
	/* If no trial can tell, the truth is as likely above the middle. */
	if (home_blind(sf) ||
	    (sf->sf_calm >= HOME_CALM && !home_promising(sf)))
		gain = most = (gain + most) / 2;
	gain = MIN(gain, HOME_ONE * HOME_GAIN / 100);

	if (gain <= doubt && most > doubt)
		sf->sf_doubts = MIN(sf->sf_doubts + 1, 2 * HOME_DOUBTS);
	else if (sf->sf_doubts != 0)
		sf->sf_doubts--;

	sf->sf_looks = MIN(sf->sf_looks + 1, HOME_MEMORY);
	/* To tell two programs apart the middle does better than the least. */
	most = (gain + MIN(most, HOME_ONE * HOME_GAIN / 100)) / 2;
	sf->sf_mean += (most - sf->sf_mean) / (int)sf->sf_looks;
	home_learn_mean(sf, sf->sf_looks, HOME_KEEP);

	/* Many wait a lot for a moment, and are done before they are there. */
	gain = MIN(gain, HOME_ONE * HOME_BURST / 100);
	sf->sf_lead = MAX(sf->sf_lead + gain - doubt, 0);
	/* While there is no room, don't count for ever. */
	sf->sf_lead = MIN(sf->sf_lead, HOME_ONE * HOME_CLEAR * 2 / 100);
	return sf->sf_lead > HOME_ONE * HOME_CLEAR / 100;
}

/*
 * A program has the larger cache until sf_until.  A trial is to tell then
 * whether it still needs it, so don't let that wait for longer.
 */
static void
home_until(struct sched_fit *sf)
{

	sf->sf_until = MAX((u_int)getticks() +
	    home_ms(home_about(sf->sf_stay)), 1);
	sf->sf_stay = MIN(sf->sf_stay * 2, HOME_LONG);
	if (sf->sf_next != 0 && (int)(sf->sf_next - sf->sf_until) > 0)
		sf->sf_next = sf->sf_until;
}

/*
 * To the larger cache, for a while.
 */
static void
home_settle_in(struct proc *p, const struct cpu_llc *there)
{
	struct sched_fit * const sf = &p->p_fit;

	/*
	 * To check takes it away from its cache for a while.  That costs
	 * the more the more it gains there, and says the less.
	 */
	if (sf->sf_stay <= HOME_STAY)
		sf->sf_stay = HOME_STAY * MAX(1, MIN(HOME_PLAINEST,
		    sf->sf_mean / (HOME_ONE * HOME_PLAIN / 100)));
	home_until(sf);
	home_confirm(sf);
	sf->sf_lead = 0;
	sf->sf_doubts = 0;
	sf->sf_tried = true;
	sf->sf_cold = true;
	home_move(p, there, there);
}

/*
 * Where the CPUs count what programs wait for, that is asked first, and
 * trials are for what it doesn't tell, see home_unsure().  It shows only
 * where the cache is small what a larger one is good for: if all is found in
 * the large one, it might be so in the small one.  So a program can go to
 * the larger cache only for a time.  Then a trial shows whether it still
 * needs it, or, if there was none within HOME_STAY, the program goes back
 * and has to show it again.  If it does, it may stay twice as long.
 */
static void
home_fit(struct rivals *r, struct proc *p, const struct cpu_llc *here,
    u_int ncpus, bool noted)
{
	struct sched_fit * const sf = &p->p_fit;
	const struct cpu_llc *there;
	const u_int now = getticks();

	if (here == NULL)
		return;
	if ((there = home_larger(here)) == NULL) {
		if (noted && !sf->sf_cold)
			sf->sf_rest = (3 * sf->sf_rest + sf->sf_stall) / 4;
		else if (noted)
			sf->sf_cold = false;
		if (sf->sf_until != 0 && (int)(now - sf->sf_until) < 0)
			return;
		/* A trial tells whether it still needs it, if one can. */
		if (sf->sf_tried && (int)(now - sf->sf_until) <
		    home_ms(HOME_STAY))
			return;
		sf->sf_tried = false;
		/* With no room there, look later. */
		there = home_faster(here, ncpus);
		if (there == NULL) {
			sf->sf_until = MAX(now + home_ms(HOME_STAY), 1);
			return;
		}
		/* It may just have started here. */
		if (sf->sf_until != 0)
			home_ev_again.ev_count++;
		sf->sf_until = 0;
		sf->sf_tried = false;
		sf->sf_lead = 0;
		sf->sf_cold = true;
		home_move(p, there, there);
		return;
	}
	/* While it fills the cache again it always waits for memory. */
	if (!noted || sf->sf_cold) {
		sf->sf_cold = false;
		return;
	}
	if (!home_guess(sf, here, there) ||
	    ncpus > home_cores(there, false))
		return;
	if (!home_claim(there)) {
		if (sf->sf_looks >= HOME_SEEN && sf->sf_mean > r->r_mean) {
			r->r_rival = p;
			r->r_mean = sf->sf_mean;
			r->r_key = sf->sf_key;
			r->r_ncpus = ncpus;
			r->r_here = here;
		}
		return;
	}
	home_ev_guessed.ev_count++;
	home_settle_in(p, there);
}

/*
 * Where to try a program if what the CPUs count doesn't tell: in the larger
 * cache if that is free, and one that a trial brought there the other way
 * round when its time is over.  NULL if there is no need or no room.
 */
static const struct cpu_llc *
home_unsure(const struct sched_fit *sf, const struct cpu_llc *here,
    u_int ncpus)
{
	const struct cpu_llc *there;
	u_int from, to;

	if (here == NULL)
		return NULL;
	if ((there = home_larger(here)) != NULL)
		return sf->sf_doubts >= HOME_DOUBTS && home_unshared(there) ?
		    there : NULL;
	if (!sf->sf_tried || (int)(getticks() - sf->sf_until) < 0)
		return NULL;
	/* A trial is too short to learn the clock: home_fit() sends it there. */
	there = home_faster(here, ncpus);
	return there != NULL && home_speeds(here, there, &from, &to) ?
	    there : NULL;
}

/*
 * After such a trial the program is to go "home".  It may keep the larger
 * cache for a time if it did better there, or as long as that isn't settled.
 */
static void
home_tried(struct sched_fit *sf, const struct cpu_llc *home, int verdict,
    bool settled, int gain)
{
	const bool large = home_larger(home) == NULL;
	const bool told = verdict != 0 || (settled && sf->sf_void == 0);

	sf->sf_told = told && !large ? HOME_TOLD : 0;
	/*
	 * What a trial says of the one that has the cache is too much to
	 * compare it with others: its data were gone from there, and all lose
	 * while they share the other cache.  So that is no look at it either,
	 * unless it says that there is nothing to gain.
	 */
	if (told && (!large || !sf->sf_tried || verdict == 0)) {
		sf->sf_mean = MAX(MIN(gain, HOME_ONE * HOME_GAIN / 100),
		    -HOME_ONE / 2);
		sf->sf_looks = MAX(sf->sf_looks, HOME_ENOUGH);
	}
	if (large && verdict != 0)
		home_confirm(sf);
	else if (told) {
		home_learn_mean(sf, sf->sf_looks, 0);
		sf->sf_seen = false;
	}
	sf->sf_lead = 0;
	sf->sf_doubts = 0;
	sf->sf_cold = true;
	/* A few that say nothing are no reason to leave. */
	if (sf->sf_void != 0 && sf->sf_void <= HOME_VOIDS)
		settled = false;
	sf->sf_tried = large && (verdict != 0 || !settled);
	if (!large) {
		sf->sf_until = 0;
		sf->sf_stay = HOME_STAY;
	} else if (verdict != 0) {
		sf->sf_stay = MAX(sf->sf_stay, HOME_KNOWN);
		home_until(sf);
	} else
		sf->sf_until = MAX(settled ? (u_int)getticks() : sf->sf_next,
		    1);
}

/*
 * Whether an LWP of a process runs in a group.
 */
static bool
home_inside(struct proc *p, const struct cpu_llc *llc)
{
	struct lwp *l;
	bool inside = false;

	LIST_FOREACH(l, &p->p_lwps, l_sibling) {
		lwp_lock(l);
		if (l->l_stat == LSONPROC && l->l_cpu->ci_llc == llc)
			inside = true;
		lwp_unlock(l);
		if (inside)
			break;
	}
	return inside;
}

/*
 * A program is busy: note it if that is where the cache is largest, even if
 * only partly, or if it only sleeps there just now.
 */
static void
home_held(struct rivals *r, struct proc *p, const struct cpu_llc *here,
    u_int ncpus)
{

	if (r->r_there == NULL || (here != r->r_there && (here != NULL ||
	    (p->p_home != r->r_there && !home_inside(p, r->r_there)))))
		return;
	r->r_busy++;
	if (here == NULL || p->p_home != here)
		return;
	r->r_holder = p;
	r->r_has = p->p_fit.sf_mean;
	r->r_looks = p->p_fit.sf_looks;
	r->r_cpus = ncpus;
}

/*
 * After a scan: the program with the largest cache gives it to one that gains
 * more from it, and takes the place of that one.  Not if there is a third,
 * as the cache would still be shared; nor if the other one has hardly been
 * looked at, or they are about equal: they would do it again and again.
 */
static bool
home_swap(const struct rivals *r)
{
	struct sched_fit *sf;
	volatile u_int *sent;
	u_int now, last;

	KASSERT(mutex_owned(&proc_lock));

	if (r->r_holder == NULL || r->r_rival == NULL || r->r_busy != 1 ||
	    r->r_mean < r->r_has + HOME_ONE * HOME_MORE / 100 ||
	    home_larger(r->r_here) != r->r_there ||
	    r->r_cpus > home_cores(r->r_here, true) + r->r_ncpus)
		return false;

	/* Nobody else may go there now, see home_claim(). */
	sent = &home_clock[r->r_there->llc_index].hc_sent;
	now = getticks();
	last = atomic_load_relaxed(sent);
	if (now - last <= (u_int)home_ms(HOME_ARRIVE) ||
	    atomic_cas_uint(sent, last, now) != last)
		return false;

	/* Each of them may just have executed something else. */
	mutex_enter(r->r_holder->p_lock);
	sf = &r->r_holder->p_fit;
	if (r->r_holder->p_home != r->r_there || sf->sf_looks != r->r_looks) {
		mutex_exit(r->r_holder->p_lock);
		return false;
	}
	sf->sf_until = 0;
	sf->sf_tried = false;
	sf->sf_lead = 0;
	sf->sf_cold = true;
	home_move(r->r_holder, r->r_here, r->r_here);
	mutex_exit(r->r_holder->p_lock);

	mutex_enter(r->r_rival->p_lock);
	if (r->r_rival->p_fit.sf_looks >= HOME_SEEN &&
	    r->r_rival->p_fit.sf_key == r->r_key) {
		home_ev_swapped.ev_count++;
		/* Two are measured: don't let them begin again so soon. */
		r->r_rival->p_fit.sf_stay =
		    MAX(r->r_rival->p_fit.sf_stay, HOME_KNOWN);
		home_settle_in(r->r_rival, r->r_there);
	}
	mutex_exit(r->r_rival->p_lock);
	return true;
}

/*
 * A program that runs only now and then shows nothing.  Its time with the
 * larger cache ends all the same.  Without a home it would stay there, as
 * that is where it ran last.
 */
static void
home_lapse(struct proc *p)
{
	struct sched_fit * const sf = &p->p_fit;
	const struct cpu_llc *there;

	mutex_enter(p->p_lock);
	if (p->p_home != NULL && sf->sf_until != 0 &&
	    (int)(getticks() - sf->sf_until) >= 0) {
		if ((there = home_faster(p->p_home, 1)) == NULL) {
			sf->sf_until = MAX((u_int)getticks() +
			    home_ms(HOME_STAY), 1);
			goto out;
		}
		home_ev_again.ev_count++;
		sf->sf_until = 0;
		sf->sf_tried = false;
		sf->sf_lead = 0;
		sf->sf_cold = true;
		home_move(p, there, there);
	}
out:	mutex_exit(p->p_lock);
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
	u_int busy, late, most, ncpus, latest = 0;
	bool found = false, noted, restless = false, split;
	struct rivals r = { .r_holder = NULL };

	home_look++;
	home_quiet = true;
	home_anew();
	home_clocks();
	if (home_counts)
		r.r_there = home_larger(NULL);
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
		if (busy < howmany(nticks, 2)) {
			if (home_counts && atomic_load_relaxed(&p->p_home) !=
			    NULL)
				home_lapse(p);
			continue;
		}
		/* All it did, it did since the last scan? */
		if (busy == n - sf->sf_first)
			restless = true;
		mutex_enter(p->p_lock);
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
				sf->sf_until = 0;
				sf->sf_tried = false;
				goto next;
			}
			home_move(p, home, home);
		}
		if (home_counts)
			home_held(&r, p, here, ncpus);
		if (n - sf->sf_first < home_ms2ticks(HOME_FIRST))
			goto next;
		if (home_counts) {
			home_fit(&r, p, here, ncpus, noted);
			if (home_unsure(sf, here, ncpus) == NULL)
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
		    (there = home_counts ? home_unsure(sf, here, ncpus) :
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
	if (home_swap(&r)) {
		found = false;
		r.r_rival = NULL;
	}
	home_wanted = r.r_rival != NULL;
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
		sf->sf_load = sum.pg_stall;
		sf->sf_mem = sum.pg_mem;
		sf->sf_near = sum.pg_near;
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
			u_int about;

			home_waits(sf, &sum, &about, &t->t_most);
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
home_plain(const struct trial *t, int *gain)
{
	u_int large, fast;

	if (!home_counts || home_larger(t->t_there) != t->t_here ||
	    !home_speeds(t->t_there, t->t_here, &fast, &large))
		return false;
	*gain = (int)t->t_most +
	    (int)((uint64_t)large * HOME_ONE / fast) - HOME_ONE;
	return *gain <= HOME_ONE * HOME_DOUBT / 100;
}

static void
home_try(struct trial *t)
{
	const struct cpu_llc *home = t->t_here;
	struct sched_fit *sf;
	struct proc *p;
	int64_t before, there = -1, after = -1;
	int gain = 0, verdict = 0;
	bool lean = false, settled = true, plain = false;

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
		plain = there >= 0 && home_plain(t, &gain);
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
		gain = -gain;
	} else if (after < 0) {
		/* Where programs come and go it won't be better soon. */
		home_ev_void.ev_count++;
		sf->sf_void = sf->sf_void == 0 ? HOME_AGAIN :
		    MIN(sf->sf_void * 2, HOME_MAXWAIT);
		sf->sf_next = getticks() +
		    home_ms(home_about(sf->sf_void * 1000));
	} else if (sf->sf_void = 0, home_decide(sf, t->t_busy, t->t_noise,
	    before, there, after, &verdict, &lean)) {
		gain = sf->sf_sum / sf->sf_rounds;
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
	if (lean)
		home = t->t_there;
	if (home_counts)
		home_tried(sf, home, verdict, settled,
		    home_larger(t->t_there) == NULL ? gain : -gain);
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
		/* These stay, as sched_home_exec() may be looking at them. */
		if (home_next == NULL) {
			home_next = kmem_zalloc(cpu_nllc *
			    sizeof(home_next[0]), KM_SLEEP);
			home_clock = kmem_zalloc(cpu_nllc *
			    sizeof(home_clock[0]), KM_SLEEP);
			/* With caches all the same there is just the clock. */
			home_counts = progress_memory() &&
			    home_larger(NULL) != NULL;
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
sched_home_exec(struct lwp *l, const struct vattr *va, const char *name)
{
}

#endif
