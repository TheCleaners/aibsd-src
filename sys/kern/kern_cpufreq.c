/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The rate of the CPUs' clocks.
 *
 * A driver that can change the rate of a CPU clock registers a
 * domain: the CPUs that share the clock, the rates, and a function
 * that sets one.  What rate a domain runs at is decided here, from
 * three things.
 *
 * The load.  Each clock tick a CPU works out how much of the time
 * since the last one it was busy, from the time its idle LWP ran,
 * which the scheduler tells exactly at each switch away from it
 * (cpufreq_idle_done).  Interrupts and soft interrupts run on top of
 * whatever LWP there is, the idle one too, so a tick that lands in
 * one counts its interval as busy.  That goes into an average that
 * forgets with a half-life (cpufreq_util_step); a CPU that has not
 * been idle at all for a few ticks counts as fully busy at once.  The
 * rate the CPU wants is the current rate times that share, plus some
 * headroom: a CPU busy four fifths of the time at one rate wants the
 * next.
 *
 * The policy: follow the load, the highest or lowest rate, or a rate
 * fixed by the administrator.
 *
 * Requests by other parts of the kernel: not below a rate (something
 * that needs the CPU at a deadline), not above a rate (heat).  Where
 * the two cross, the ceiling wins (cpufreq_pick).
 *
 * Setting a rate may take long and may sleep, so it is done by one
 * thread per domain, without the domain's lock, and by nothing else.
 * Whoever changes a policy or a request does so with the lock and
 * kicks the thread; a tick stores what its CPU wants and kicks if
 * that raises the rate, unless a kick is on its way.  The thread
 * takes the kick flag down, resolves, sets, and does so again: it
 * sleeps only when the rate it last set is the rate resolved
 * (tests/models/kern/CpuFreq.tla).
 *
 * Across a suspend the hardware forgets what it was given, and until
 * a CPU's driver has switched it on again it must not be written to
 * or read.  A driver says so from its power handlers, for each of its
 * devices: cpufreq_domain_suspend, after which nobody is in the driver
 * and nobody goes in, and cpufreq_domain_resume once the device's
 * hardware is back.  When the last device is back the thread hands
 * the rate or the range down again (tests/models/kern/CpuFreqSleep.tla).
 *
 * Some firmware sets a ceiling far below what the cooling can take, for
 * a load it knows nothing about.  With "thermal" on, the ceiling comes
 * from the CPUs' temperature sensors instead (cpufreq_heat.h).  Each busy
 * CPU reads its own sensor from its tick, so that no idle one is woken for
 * it, and one more thread per domain turns the hottest reading into a
 * ceiling.  The firmware's ceiling is what it starts from, and what holds
 * again as soon as the thread has not looked for a second while a CPU was
 * busy.
 *
 * The power profile (kern_power.c) sets three things in every domain: what
 * hardware that chooses its own rate is to prefer, how far below its limit
 * the temperature has to stay and whether the ceiling is taken from it at
 * all, and, to save energy, a request not to go above the rate that the CPUs
 * can hold for any length of time, where the driver knows one.  What the
 * administrator has set for a domain stands above each of them.
 *
 * Three things adapt to what is measured.  The time a rate change
 * takes is measured, and the rate is not raised for a load that has
 * not lasted that long.  Slowing down waits until the
 * load has stayed low for a hold time; if the load is back before as
 * long again has passed the hold doubles, if it stays away four times
 * as long it halves, and it is never less than a multiple of the time
 * a rate change takes.  And the headroom grows when a CPU was found
 * fully busy below the highest rate, the estimate having been too
 * low, and shrinks again with each slowing down.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/cpu.h>
#include <sys/cpufreq.h>
#include <sys/intr.h>
#include <sys/kcpuset.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/once.h>
#include <sys/power_profile.h>
#include <sys/queue.h>
#include <sys/sysctl.h>
#include <sys/syslog.h>
#include <sys/systm.h>
#include <sys/time.h>
#include <sys/xcall.h>

#include "cpufreq_heat.h"

#define	CPUFREQ_HEAT_MS		20		/* between two looks */
#define	CPUFREQ_HEAT_HARD	8000		/* mK below the limit */
#define	CPUFREQ_HEAT_HOT_NS	(10 * 1000 * 1000 * 1000ULL)
#define	CPUFREQ_HEAT_STEP	100000		/* kHz */

#define	CPUFREQ_UTIL_ONE	1024U		/* busy all the time */
#define	CPUFREQ_HALFLIFE_NS	32000000U
#define	CPUFREQ_BURST_TICKS	3		/* never idle: fully busy */
#define	CPUFREQ_HEADROOM_MIN	9		/* eighths: 1.125 */
#define	CPUFREQ_HEADROOM_MAX	16		/* 2 */
#define	CPUFREQ_HOLD_SETS	16		/* hold >= this many sets */
#define	CPUFREQ_HOLD_MAX_NS	(16 * 1000 * 1000 * 1000ULL)
#define	CPUFREQ_DENY_MIN_NS	(1000 * 1000 * 1000ULL)
#define	CPUFREQ_DENY_MAX_NS	(64 * 1000 * 1000 * 1000ULL)

/* In a cr_kind, for requests made here. */
#define	CPUFREQ_REQ_ADMIN	0x20		/* the administrator's */

/*
 * What the power profiles mean here.  cp_heat: go above the firmware's
 * ceiling where the temperature allows it.  Not yet for "balanced", which
 * is what a machine runs with if nobody chooses: a CPU that has seen only
 * light loads meets its first heavy one at a ceiling learned from those.
 */
static const struct cpufreq_profile {
	u_int			cp_pref;
	u_int			cp_margin;	/* mK, target below limit */
	bool			cp_heat;
	bool			cp_sustained;	/* not above cd_sustained */
} cpufreq_profiles[POWER_PROFILE_COUNT] = {
	[POWER_PROFILE_SAVER] = {
		.cp_pref = CPUFREQ_PREF_SAVING,
		.cp_margin = 25000,
		.cp_heat = false,
		.cp_sustained = true,
	},
	[POWER_PROFILE_BALANCED] = {
		.cp_pref = CPUFREQ_PREF_BALANCED,
		.cp_margin = 20000,
		.cp_heat = false,
		.cp_sustained = false,
	},
	[POWER_PROFILE_PERFORMANCE] = {
		.cp_pref = CPUFREQ_PREF_PERFORMANCE,
		.cp_margin = 15000,
		.cp_heat = true,
		.cp_sustained = false,
	},
};

struct cpufreq_cpu {
	struct cpufreq_domain	*cc_domain;
	/* The CPU's own, at IPL_SCHED.  */
	uint64_t		cc_stamp;	/* ns: the last tick */
	uint64_t		cc_idle;	/* ns: idle LWP ran, finished */
	uint64_t		cc_idle_seen;	/* ns: same at the last tick */
	uint64_t		cc_busyrun;	/* ns: not idle since */
	/* Read by the domain's thread.  */
	u_int			cc_ticks;	/* getticks() at the last */
	u_int			cc_util;	/* of CPUFREQ_UTIL_ONE */
	u_int			cc_want;	/* kHz */
	bool			cc_burst;
	/* The temperature, by the CPU's tick for cpufreq_heat_thread. */
	struct cpufreq_sensor	*cc_sensor;
	u_int			cc_temp;	/* mK */
	u_int			cc_khz;		/* mean rate, 0: unknown */
	u_int			cc_sampled;	/* getticks() */
} __aligned(COHERENCY_UNIT);

struct cpufreq_req {
	LIST_ENTRY(cpufreq_req)	cr_list;
	struct cpufreq_domain	*cr_domain;
	int			cr_kind;
	bool			cr_firmware;
	bool			cr_admin;
	bool			cr_bycpu;	/* cpufreq_req_add_cpu */
	u_int			cr_cpu;		/* cr_bycpu */
	u_int			cr_khz;
	const char		*cr_who;
};

struct cpufreq_domain {
	LIST_ENTRY(cpufreq_domain) cd_list;
	const char		*cd_name;
	kcpuset_t		*cd_cpus;
	u_int			*cd_rates;
	u_int			cd_nrates;
	int			(*cd_set)(void *, u_int);
	int			(*cd_range)(void *, u_int, u_int, u_int);
	u_int			(*cd_get)(void *);
	void			*cd_cookie;

	kmutex_t		cd_lock;
	kcondvar_t		cd_cv;
	void			*cd_sih;	/* cpufreq_kick */
	struct lwp		*cd_lwp;	/* the thread */
	bool			cd_kick;
	bool			cd_dying;	/* cpufreq_domain_unregister */
	/* With cd_lock: the driver across a suspend.  */
	kcondvar_t		cd_idlecv;	/* cd_busy is 0 */
	u_int			cd_suspended;	/* devices not yet back */
	u_int			cd_busy;	/* callers in the driver */
	bool			cd_stale;	/* the hardware forgot the rate */
	LIST_HEAD(, cpufreq_req) cd_reqs;
	struct cpufreq_req	*cd_admin_min, *cd_admin_max;
	struct cpufreq_req	cd_profile_req;	/* "power-saver" */
	bool			cd_profile_listed;
	u_int			cd_sustained;	/* kHz, 0: not known */
	int			cd_pref_admin;	/* -1: the profile's */

	/* Written with cd_lock, read by ticks without.  */
	u_int			cd_cur;		/* kHz, the rate last set */
	u_int			cd_policy;
	u_int			cd_fixed;
	u_int			cd_floor;	/* largest "not below" */
	u_int			cd_ceil;	/* smallest "not above" */
	u_int			cd_headroom;	/* eighths */
	bool			cd_holdoff;	/* a raise is held back */
	u_int			cd_pref;	/* CPUFREQ_PREF_*, cd_range */
	bool			cd_nofirmware;	/* the firmware is not heard */

	/* The thread's.  */
	uint64_t		cd_hold;	/* ns */
	uint64_t		cd_settime;	/* ns, average */
	uint64_t		cd_quiet_since;	/* ns, 0: not quiet */
	uint64_t		cd_busy_since;	/* ns, 0: not busy */
	uint64_t		cd_slowed_at;	/* ns, 0: not yet */
	u_int			cd_denied;	/* kHz the set refused */
	uint64_t		cd_denied_until;
	uint64_t		cd_deny_wait;
	uint64_t		cd_nsets;
	u_int			cd_lo, cd_hi;	/* kHz, the range last set */
	u_int			cd_denied_lo, cd_denied_hi, cd_denied_pref;
	u_int			cd_pref_set;
	bool			cd_range_set;

	/* The ceiling from the temperature; with cd_lock. */
	kcondvar_t		cd_heatcv;
	struct lwp		*cd_heatlwp;	/* once it was switched on */
	struct therm		cd_therm;
	int			cd_heat_admin;	/* 0, 1, -1: the profile's */
	int			cd_degraded;	/* POWER_DEGRADED_* or -1 */
	uint64_t		cd_hot;		/* ns, the last time */
	bool			cd_heat_on;	/* it may be used */
	bool			cd_heat_use;	/* and there is a ceiling */
	bool			cd_heat_ok;	/* it holds, not the firmware's */
	bool			cd_heat_asleep;	/* until a CPU is busy */
	u_int			cd_heat_seen;	/* getticks(): the last look */
	u_int			cd_heat_bad;	/* a sensor did not answer */
	u_int			cd_heat_hard;	/* mK: look at once */
	u_int			cd_fwceil;	/* kHz, UINT_MAX: none */

	struct sysctllog	*cd_log;
	char			*cd_avail;	/* the rates, as text */
	size_t			cd_availlen;
};

struct cpufreq_cpu *cpufreq_cpus __read_mostly;

static struct cpufreq_domain *cpufreq_all;	/* the domain of every CPU */
static LIST_HEAD(, cpufreq_domain) cpufreq_domains =
    LIST_HEAD_INITIALIZER(cpufreq_domains);
/* Requests for CPUs that have no domain yet.  */
static LIST_HEAD(, cpufreq_req) cpufreq_waiting =
    LIST_HEAD_INITIALIZER(cpufreq_waiting);
static kmutex_t cpufreq_list_lock;
static ONCE_DECL(cpufreq_once);

/*
 * The arithmetic.  tests/models/kern/CpuFreqPick.c checks these four
 * for every input: copies, kept the same by check-sync.
 */

/*
 * The rate for what is wanted, between a floor and a ceiling: the
 * lowest rate that is enough, but none above the ceiling if any rate
 * is that low.  The ceiling is applied last: a floor above it counts
 * as the ceiling.
 */
static u_int
cpufreq_pick(const u_int *rates, u_int n, u_int want, u_int flr, u_int ceil)
{
	u_int i, r;

	if (want < flr)
		want = flr;
	if (want > ceil)
		want = ceil;
	r = rates[0];
	for (i = 0; i < n; i++) {
		if (rates[i] > ceil)
			break;
		r = rates[i];
		if (rates[i] >= want)
			break;
	}
	return r;
}

/*
 * The range for hardware that chooses its own rate between a lowest
 * and a highest: narrowed by the floor and the ceiling, the ceiling
 * last, and to one rate by every policy but the automatic one.
 */
static void
cpufreq_range(u_int lowest, u_int highest, u_int policy, u_int fixed,
    u_int flr, u_int ceil, u_int *lop, u_int *hip)
{
	u_int lo, hi;

	hi = highest;
	if (hi > ceil)
		hi = ceil;
	if (hi < lowest)
		hi = lowest;
	lo = lowest;
	if (lo < flr)
		lo = flr;
	if (lo > hi)
		lo = hi;
	switch (policy) {
	case CPUFREQ_POLICY_FIXED:
		if (fixed < lo)
			fixed = lo;
		if (fixed > hi)
			fixed = hi;
		lo = hi = fixed;
		break;
	case CPUFREQ_POLICY_MAX:
		lo = hi;
		break;
	case CPUFREQ_POLICY_MIN:
		hi = lo;
		break;
	}
	*lop = lo;
	*hip = hi;
}

/* 2^(-k/8) in 1/65536ths.  */
static const uint32_t cpufreq_decay8[8] = {
	65536, 60097, 55109, 50535, 46341, 42495, 38968, 35734
};

/*
 * The share of time busy, after dt more, of which busy was: the old
 * share fades by half each half-life and the new one takes its place.
 */
static u_int
cpufreq_util_step(u_int util, uint64_t dt, uint64_t busy)
{
	u_int y, e, rest, share, i;

	if (dt == 0)
		return util;
	if (busy > dt)
		busy = dt;
	/*
	 * What is kept of the old share, 2^(-dt/half-life), in
	 * 65536ths: whole eighths of a half-life from the table, and
	 * for the rest, less than an eighth, 1 - ln 2 * rest/half-life
	 * (in 32768ths), which is within half a percent there.
	 */
	if (dt >= 16 * CPUFREQ_HALFLIFE_NS)
		y = 0;				/* all forgotten */
	else {
		e = (u_int)dt / (CPUFREQ_HALFLIFE_NS / 8);
		rest = (u_int)dt % (CPUFREQ_HALFLIFE_NS / 8);
		y = cpufreq_decay8[e % 8] >> (e / 8);
		y = (y * (32768 - 22713 * (rest >> 7) /
		    (CPUFREQ_HALFLIFE_NS >> 7))) >> 15;
	}
	/* Two thousand parts of the time tell the share well enough.  */
	for (i = 0; i < 64 && dt > 2048; i++) {
		dt >>= 1;
		busy >>= 1;
	}
	share = (u_int)busy * CPUFREQ_UTIL_ONE / (u_int)dt;
	/* Rounded towards the new share, so that it is reached.  */
	return (util * y + share * (65536 - y) +
	    (share > util ? 65535 : 0)) >> 16;
}

static u_int
cpufreq_want(u_int cur, u_int util, u_int headroom8)
{
	uint64_t w;

	w = (uint64_t)cur * util * headroom8 / (8ULL * CPUFREQ_UTIL_ONE);
	return w > UINT_MAX ? UINT_MAX : (u_int)w;
}

/* A time since boot in ns: 2^64 ns is 584 years.  */
static uint64_t
cpufreq_bt2ns(const struct bintime *bt)
{

	return (uint64_t)bt->sec * 1000000000ULL +
	    (((bt->frac >> 32) * 1000000000ULL) >> 32);
}

static uint64_t
cpufreq_now(void)
{
	struct bintime bt;

	binuptime(&bt);
	return cpufreq_bt2ns(&bt);
}

/*
 * The CPUs that no domain has: a driver governs the others, and these
 * run at whatever rate the firmware or their own hardware chooses,
 * with no limit asked for here reaching them.  Empty where all is
 * well.
 */
static int
cpufreq_sysctl_ungoverned(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	const size_t len = (size_t)maxcpus * 12 + 1;
	size_t off = 0;
	char *buf;
	int error;

	buf = kmem_zalloc(len, KM_SLEEP);
	mutex_enter(&cpufreq_list_lock);
	for (CPU_INFO_FOREACH(cii, ci)) {
		if (cpufreq_all != NULL || (cpufreq_cpus != NULL &&
		    cpufreq_cpus[cpu_index(ci)].cc_domain != NULL))
			continue;
		if (off < len)
			off += snprintf(buf + off, len - off, "%s%s",
			    off != 0 ? " " : "", cpu_name(ci));
	}
	mutex_exit(&cpufreq_list_lock);
	node.sysctl_data = buf;
	node.sysctl_size = MIN(off, len - 1) + 1;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	kmem_free(buf, len);
	return error;
}

static void	cpufreq_profile_changed(void *);

static int
cpufreq_domain_init(void)
{
	const struct sysctlnode *root;

	mutex_init(&cpufreq_list_lock, MUTEX_DEFAULT, IPL_NONE);
	(void)power_profile_hook_establish(cpufreq_profile_changed, NULL);
	if (sysctl_createv(NULL, 0, NULL, &root, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "cpufreq", SYSCTL_DESCR("CPU clock rates"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL) == 0)
		(void)sysctl_createv(NULL, 0, &root, NULL, CTLFLAG_PERMANENT,
		    CTLTYPE_STRING, "ungoverned",
		    SYSCTL_DESCR("CPUs in no clock domain"),
		    cpufreq_sysctl_ungoverned, 0, NULL, 0,
		    CTL_CREATE, CTL_EOL);
	return 0;
}

/*
 * At boot, not with the first domain: where no driver governs a CPU,
 * kern.cpufreq.ungoverned is what says so.
 */
SYSCTL_SETUP(sysctl_cpufreq_setup, "kern.cpufreq")
{

	RUN_ONCE(&cpufreq_once, cpufreq_domain_init);
}

static void
cpufreq_kick_locked(struct cpufreq_domain *cd)
{

	KASSERT(mutex_owned(&cd->cd_lock));
	atomic_store_relaxed(&cd->cd_kick, true);
	cv_signal(&cd->cd_cv);
}

/* Soft interrupt: a tick found that its CPU's load changes the rate.  */
static void	cpufreq_limits(struct cpufreq_domain *);

/* Did a sensor fail to answer within the last second? */
static bool
cpufreq_heat_isbad(struct cpufreq_domain *cd)
{
	const u_int bad = atomic_load_relaxed(&cd->cd_heat_bad);

	return bad != 0 && (u_int)getticks() - bad <= (u_int)hz;
}

/*
 * A CPU is busy, or too hot, or cpufreq_heat_thread has not looked for a
 * while: wake it, and trust the firmware meanwhile in the last case.
 */
static void
cpufreq_heat_check(struct cpufreq_domain *cd)
{
	bool silent;

	KASSERT(mutex_owned(&cd->cd_lock));
	if (!cd->cd_heat_use)
		return;
	silent = false;
	if (cd->cd_heat_asleep) {
		/* From now on it has a second to show that it runs. */
		atomic_store_relaxed(&cd->cd_heat_asleep, false);
		atomic_store_relaxed(&cd->cd_heat_seen, (u_int)getticks());
	} else
		silent = (u_int)getticks() - cd->cd_heat_seen > (u_int)hz;
	if (cd->cd_heat_ok && (silent || cpufreq_heat_isbad(cd))) {
		cd->cd_heat_ok = false;
		cpufreq_limits(cd);
	}
	cv_signal(&cd->cd_heatcv);
}

static void
cpufreq_kick(void *arg)
{
	struct cpufreq_domain * const cd = arg;

	mutex_enter(&cd->cd_lock);
	cpufreq_heat_check(cd);
	cpufreq_kick_locked(cd);
	mutex_exit(&cd->cd_lock);
}

/*
 * The scheduler switches away from a CPU's idle LWP, which ran since
 * l_stime.  Called on that CPU at IPL_SCHED.
 */
void
cpufreq_idle_done(struct lwp *l, const struct bintime *now)
{
	struct cpufreq_cpu * const cc = &cpufreq_cpus[cpu_index(l->l_cpu)];
	const uint64_t t1 = cpufreq_bt2ns(now), t0 = cpufreq_bt2ns(&l->l_stime);

	if (t1 > t0)
		cc->cc_idle += t1 - t0;
}

/* On a busy CPU, from its tick: how warm is it, and at what rate? */
static void
cpufreq_heat_sample(struct cpufreq_domain *cd, struct cpufreq_cpu *cc)
{
	const struct cpufreq_sensor * const cs =
	    atomic_load_consume(&cc->cc_sensor);
	const u_int now = getticks();
	u_int temp, khz;

	if (cs == NULL || now - cc->cc_sampled < mstohz(CPUFREQ_HEAT_MS))
		return;
	if (!(*cs->cs_read)(cs->cs_cookie, &temp, &khz)) {
		atomic_store_relaxed(&cc->cc_temp, 0);
		atomic_store_relaxed(&cc->cc_sampled, now);
		atomic_store_relaxed(&cd->cd_heat_bad, now != 0 ? now : 1);
		softint_schedule(cd->cd_sih);
		return;
	}
	KASSERT(temp != 0);
	atomic_store_relaxed(&cc->cc_temp, temp);
	atomic_store_relaxed(&cc->cc_khz, khz);
	atomic_store_release(&cc->cc_sampled, now);
	if (temp >= atomic_load_relaxed(&cd->cd_heat_hard) ||
	    atomic_load_relaxed(&cd->cd_heat_asleep) ||
	    now - atomic_load_relaxed(&cd->cd_heat_seen) > (u_int)hz)
		softint_schedule(cd->cd_sih);
}

/*
 * Each clock tick, on each CPU: what the CPU wants now, stored, and
 * then a look at whether that raises the domain's rate.  intr: the
 * tick interrupted an interrupt or a soft interrupt.
 */
void
cpufreq_tick(struct cpu_info *ci, bool intr)
{
	struct cpufreq_cpu * const cc = &cpufreq_cpus[cpu_index(ci)];
	struct cpufreq_domain *cd = atomic_load_consume(&cc->cc_domain);
	struct lwp * const idle = ci->ci_data.cpu_idlelwp;
	uint64_t now, idletime, dt, didle;
	u_int cur, want, pick, policy;

	if (__predict_false(cd == NULL)) {
		/* A CPU attached after a domain of every CPU was made.  */
		cd = atomic_load_consume(&cpufreq_all);
		if (cd == NULL)
			return;
		atomic_store_release(&cc->cc_domain, cd);
	}
	if (idle == NULL)
		return;
	if (atomic_load_relaxed(&cd->cd_heat_use) && ci->ci_onproc != idle)
		cpufreq_heat_sample(cd, cc);
	/* Hardware that follows the load itself is not told the load.  */
	if (cd->cd_range != NULL)
		return;

	now = cpufreq_now();
	atomic_store_relaxed(&cc->cc_ticks, (u_int)getticks());
	idletime = cc->cc_idle;
	if (ci->ci_onproc == idle) {
		const uint64_t since = cpufreq_bt2ns(&idle->l_stime);

		if (now > since)
			idletime += now - since;
	}
	if (cc->cc_stamp == 0 || now <= cc->cc_stamp) {
		cc->cc_stamp = now;
		cc->cc_idle_seen = idletime;
		return;
	}
	dt = now - cc->cc_stamp;
	didle = idletime > cc->cc_idle_seen ? idletime - cc->cc_idle_seen : 0;
	if (didle > dt)
		didle = dt;
	if (intr)
		didle = 0;
	cc->cc_stamp = now;
	cc->cc_idle_seen = idletime;

	atomic_store_relaxed(&cc->cc_util, cpufreq_util_step(cc->cc_util,
	    dt, dt - didle));
	cc->cc_busyrun = (didle == 0) ? cc->cc_busyrun + dt : 0;
	atomic_store_relaxed(&cc->cc_burst, cc->cc_busyrun >=
	    (uint64_t)CPUFREQ_BURST_TICKS * (1000000000ULL / hz));

	cur = atomic_load_relaxed(&cd->cd_cur);
	want = cpufreq_want(cur, cc->cc_burst ? CPUFREQ_UTIL_ONE : cc->cc_util,
	    atomic_load_relaxed(&cd->cd_headroom));
	atomic_store_relaxed(&cc->cc_want, want);

	/* The store first, then the look: see the model.  */
	policy = atomic_load_relaxed(&cd->cd_policy);
	if (policy != CPUFREQ_POLICY_AUTO)
		return;
	pick = cpufreq_pick(cd->cd_rates, cd->cd_nrates, want,
	    atomic_load_relaxed(&cd->cd_floor),
	    atomic_load_relaxed(&cd->cd_ceil));
	/*
	 * No kick where one is on its way, nor while the thread holds
	 * a raise back and looks again by itself.
	 */
	if (pick > cur && !atomic_load_relaxed(&cd->cd_kick) &&
	    !atomic_load_relaxed(&cd->cd_holdoff))
		softint_schedule(cd->cd_sih);
}

/*
 * What the domain's CPUs want: the most any of them does.  A CPU
 * whose last tick is long past (it sleeps without ticks) wants what
 * is left of its share by now.
 */
static u_int
cpufreq_domain_want(struct cpufreq_domain *cd, bool *burstp)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	const u_int ticks = (u_int)getticks();
	u_int want = 0, w, late;

	*burstp = false;
	for (CPU_INFO_FOREACH(cii, ci)) {
		struct cpufreq_cpu *cc = &cpufreq_cpus[cpu_index(ci)];

		if (cc->cc_domain != cd)
			continue;
		w = atomic_load_relaxed(&cc->cc_want);
		late = ticks - atomic_load_relaxed(&cc->cc_ticks);
		if (late > 4 && late < INT_MAX) {
			w = cpufreq_want(cd->cd_cur, cpufreq_util_step(
			    atomic_load_relaxed(&cc->cc_util),
			    (uint64_t)late * (1000000000ULL / hz), 0),
			    cd->cd_headroom);
		} else if (atomic_load_relaxed(&cc->cc_burst))
			*burstp = true;
		if (w > want)
			want = w;
	}
	return want;
}

/*
 * The largest "not below" and the smallest "not above" of the requests.
 *
 * A profile only steers what the kernel chooses by itself.  Its "not above"
 * gives way to the administrator's "not below", and does not count where the
 * administrator has fixed the rate or asked for the highest or the lowest
 * one.  Every other ceiling holds whatever anybody asks for.
 */
static void
cpufreq_limits(struct cpufreq_domain *cd)
{
	struct cpufreq_req *cr;
	u_int flr = 0, ceil = UINT_MAX, fwceil = UINT_MAX;
	u_int admin = 0, profile = UINT_MAX;
	bool use;

	KASSERT(mutex_owned(&cd->cd_lock));
	/* Above the firmware's ceiling only while somebody watches. */
	KASSERT(!cd->cd_heat_ok || (cd->cd_heat_on && cd->cd_suspended == 0));
	LIST_FOREACH(cr, &cd->cd_reqs, cr_list) {
		if (cr == &cd->cd_profile_req) {
			profile = cr->cr_khz;
			continue;
		}
		if (cr->cr_firmware && cr->cr_kind == CPUFREQ_REQ_MAX) {
			fwceil = MIN(fwceil, cr->cr_khz);
			if (cd->cd_heat_ok)
				continue;
		}
		if (cr->cr_firmware && cd->cd_nofirmware)
			continue;
		if (cr->cr_kind == CPUFREQ_REQ_MIN) {
			if (cr->cr_khz > flr)
				flr = cr->cr_khz;
			if (cr->cr_admin)
				admin = cr->cr_khz;
		} else if (cr->cr_khz < ceil)
			ceil = cr->cr_khz;
	}
	cd->cd_fwceil = fwceil;
	if (cd->cd_heat_ok)
		ceil = MIN(ceil, cd->cd_therm.t_ceil);
	if (cd->cd_policy == CPUFREQ_POLICY_AUTO)
		ceil = MIN(ceil, MAX(profile, admin));
	use = cd->cd_heat_on && fwceil < cd->cd_rates[cd->cd_nrates - 1];
	if (use != cd->cd_heat_use) {
		atomic_store_relaxed(&cd->cd_heat_seen, (u_int)getticks());
		atomic_store_relaxed(&cd->cd_heat_use, use);
		cv_signal(&cd->cd_heatcv);
	}
	atomic_store_relaxed(&cd->cd_floor, flr);
	atomic_store_relaxed(&cd->cd_ceil, ceil);
}

/* The hold is never less than a multiple of what a rate change costs. */
static uint64_t
cpufreq_hold_min(const struct cpufreq_domain *cd)
{

	return MAX(CPUFREQ_HOLD_SETS * cd->cd_settime,
	    (uint64_t)2 * CPUFREQ_HALFLIFE_NS);
}

/*
 * The rate the domain is to run at, from the load, the policy and the
 * requests as they are now.  *heldp: that would be the rate a set
 * refused, whose time to be offered again has not come, and the rate
 * last set stands in for it.
 */
static u_int
cpufreq_resolve(struct cpufreq_domain *cd, uint64_t now, bool *burstp,
    bool *heldp)
{
	u_int want, t;

	KASSERT(mutex_owned(&cd->cd_lock));

	*burstp = false;
	*heldp = false;
	switch (cd->cd_policy) {
	case CPUFREQ_POLICY_FIXED:
		want = cd->cd_fixed;
		break;
	case CPUFREQ_POLICY_MAX:
		want = UINT_MAX;
		break;
	case CPUFREQ_POLICY_MIN:
		want = 0;
		break;
	default:
		want = cpufreq_domain_want(cd, burstp);
		break;
	}
	t = cpufreq_pick(cd->cd_rates, cd->cd_nrates, want, cd->cd_floor,
	    cd->cd_ceil);

	if (cd->cd_policy == CPUFREQ_POLICY_AUTO && t < cd->cd_cur) {
		/* Slowing down waits for the load to stay low.  */
		if (cd->cd_quiet_since == 0)
			cd->cd_quiet_since = now;
		if (now - cd->cd_quiet_since < MAX(cd->cd_hold,
		    cpufreq_hold_min(cd)))
			t = cpufreq_pick(cd->cd_rates, cd->cd_nrates,
			    cd->cd_cur, cd->cd_floor, cd->cd_ceil);
	} else
		cd->cd_quiet_since = 0;

	if (cd->cd_policy == CPUFREQ_POLICY_AUTO && t > cd->cd_cur) {
		/*
		 * Nor is the rate raised for a load that lasts less
		 * long than raising it takes.
		 */
		if (cd->cd_busy_since == 0)
			cd->cd_busy_since = now;
		if (now - cd->cd_busy_since < cd->cd_settime)
			t = cpufreq_pick(cd->cd_rates, cd->cd_nrates,
			    cd->cd_cur, cd->cd_floor, cd->cd_ceil);
	} else
		cd->cd_busy_since = 0;

	/* A rate the set refused is left alone for a while.  */
	if (t == cd->cd_denied && now < cd->cd_denied_until) {
		t = cd->cd_cur;
		*heldp = true;
	}
	return t;
}

/* A rate was set: what that says about the hold and the headroom.  */
static void
cpufreq_learn(struct cpufreq_domain *cd, u_int from, u_int to, bool burst,
    uint64_t now, uint64_t took)
{
	const uint64_t holdmin = cpufreq_hold_min(cd);
	u_int headroom = cd->cd_headroom;

	KASSERT(mutex_owned(&cd->cd_lock));

	cd->cd_settime = cd->cd_settime == 0 ? took :
	    (7 * cd->cd_settime + took) / 8;
	cd->cd_nsets++;
	if (cd->cd_policy != CPUFREQ_POLICY_AUTO)
		return;
	if (to > from) {
		if (cd->cd_slowed_at != 0) {
			const uint64_t since = now - cd->cd_slowed_at;

			if (since < cd->cd_hold)
				cd->cd_hold = MIN(2 * cd->cd_hold,
				    CPUFREQ_HOLD_MAX_NS);
			else if (since >= 4 * cd->cd_hold)
				cd->cd_hold = cd->cd_hold / 2;
		}
		/* The estimate was too low if a CPU had to saturate.  */
		if (burst && headroom < CPUFREQ_HEADROOM_MAX)
			headroom++;
	} else {
		cd->cd_slowed_at = now;
		if (headroom > CPUFREQ_HEADROOM_MIN)
			headroom--;
	}
	if (cd->cd_hold < holdmin)
		cd->cd_hold = holdmin;
	atomic_store_relaxed(&cd->cd_headroom, headroom);
}

static void
cpufreq_thread(void *arg)
{
	struct cpufreq_domain * const cd = arg;
	uint64_t now, t0, took;
	u_int target, from;
	bool burst, held;
	int error;

	mutex_enter(&cd->cd_lock);
	for (;;) {
		/* Resolve; sleep only if that is the rate last set.  */
		for (;;) {
			/*
			 * The flag goes down before the resolve: a
			 * tick that sees it up does not kick.
			 */
			atomic_store_relaxed(&cd->cd_kick, false);
			if (cd->cd_dying) {
				mutex_exit(&cd->cd_lock);
				kthread_exit(0);
			}
			/* Not into the driver until its devices are back.  */
			if (cd->cd_suspended != 0) {
				cv_wait(&cd->cd_cv, &cd->cd_lock);
				continue;
			}
			now = cpufreq_now();
			target = cpufreq_resolve(cd, now, &burst, &held);
			atomic_store_relaxed(&cd->cd_holdoff,
			    target == cd->cd_cur &&
			    (cd->cd_busy_since != 0 || (cd->cd_denied != 0 &&
			    now < cd->cd_denied_until)));
			/*
			 * A rate the hardware forgot, or may hold only
			 * in part after a refused set, is set again, the
			 * same one too, and at once: a limit that came
			 * down meanwhile does not wait.  Only the refused
			 * rate itself waits its time.
			 */
			if (target != cd->cd_cur || (cd->cd_stale && !held))
				break;
			/*
			 * Above the lowest rate allowed, look again by
			 * itself: slowing down is nobody's kick.  The
			 * same while a load has yet to last, and while
			 * a refused rate waits its time.
			 */
			if ((cd->cd_policy == CPUFREQ_POLICY_AUTO &&
			    cd->cd_cur > cpufreq_pick(cd->cd_rates,
			    cd->cd_nrates, 0, cd->cd_floor, cd->cd_ceil)) ||
			    cd->cd_busy_since != 0 || cd->cd_stale ||
			    (cd->cd_denied != 0 &&
			    now < cd->cd_denied_until)) {
				(void)cv_timedwait(&cd->cd_cv, &cd->cd_lock,
				    MAX(1, mstohz(CPUFREQ_HALFLIFE_NS /
				    1000000)));
			} else {
				while (!cd->cd_kick)
					cv_wait(&cd->cd_cv, &cd->cd_lock);
			}
		}
		from = cd->cd_cur;
		cd->cd_stale = false;
		cd->cd_busy++;
		mutex_exit(&cd->cd_lock);

		t0 = cpufreq_now();
		error = (*cd->cd_set)(cd->cd_cookie, target);
		now = cpufreq_now();
		took = now - t0;

		mutex_enter(&cd->cd_lock);
		if (--cd->cd_busy == 0)
			cv_broadcast(&cd->cd_idlecv);
		if (error == 0) {
			atomic_store_relaxed(&cd->cd_cur, target);
			cd->cd_denied = 0;
			cd->cd_deny_wait = 0;
			/* The same rate again says nothing about the load. */
			if (target != from)
				cpufreq_learn(cd, from, target, burst, now,
				    took);
		} else {
			/*
			 * Refused, but perhaps after some of the CPUs took
			 * it: what the hardware holds is not known, so a
			 * rate is handed down again whatever is wanted
			 * next, the old one too.
			 */
			cd->cd_stale = true;
			/* Refused: not again until twice as long has passed. */
			cd->cd_deny_wait = cd->cd_deny_wait == 0 ?
			    CPUFREQ_DENY_MIN_NS :
			    MIN(2 * cd->cd_deny_wait, CPUFREQ_DENY_MAX_NS);
			cd->cd_denied = target;
			cd->cd_denied_until = now + cd->cd_deny_wait;
		}
	}
}

/*
 * The thread of a domain whose hardware follows the load itself: it
 * hands the range on whenever the policy, a request or the preference
 * changes it.  A range the hardware refused is offered again after a
 * wait that doubles.
 */
static void
cpufreq_range_thread(void *arg)
{
	struct cpufreq_domain * const cd = arg;
	uint64_t now;
	u_int lo, hi, pref;
	int error;

	mutex_enter(&cd->cd_lock);
	for (;;) {
		for (;;) {
			/* Down before the look, as in cpufreq_thread.  */
			atomic_store_relaxed(&cd->cd_kick, false);
			if (cd->cd_dying) {
				mutex_exit(&cd->cd_lock);
				kthread_exit(0);
			}
			/* Not into the driver until its devices are back.  */
			if (cd->cd_suspended != 0) {
				cv_wait(&cd->cd_cv, &cd->cd_lock);
				continue;
			}
			cpufreq_range(cd->cd_rates[0],
			    cd->cd_rates[cd->cd_nrates - 1], cd->cd_policy,
			    cd->cd_fixed, cd->cd_floor, cd->cd_ceil, &lo, &hi);
			pref = cd->cd_pref;
			if (cd->cd_range_set && lo == cd->cd_lo &&
			    hi == cd->cd_hi && pref == cd->cd_pref_set) {
				while (!cd->cd_kick)
					cv_wait(&cd->cd_cv, &cd->cd_lock);
				continue;
			}
			/* A refused range waits its time; another does not.  */
			now = cpufreq_now();
			if (cd->cd_deny_wait == 0 ||
			    now >= cd->cd_denied_until ||
			    lo != cd->cd_denied_lo || hi != cd->cd_denied_hi ||
			    pref != cd->cd_denied_pref)
				break;
			(void)cv_timedwait(&cd->cd_cv, &cd->cd_lock,
			    MAX(1, mstohz((cd->cd_denied_until - now) /
			    1000000)));
		}
		cd->cd_busy++;
		mutex_exit(&cd->cd_lock);

		error = (*cd->cd_range)(cd->cd_cookie, lo, hi, pref);

		mutex_enter(&cd->cd_lock);
		if (--cd->cd_busy == 0)
			cv_broadcast(&cd->cd_idlecv);
		if (error == 0) {
			cd->cd_lo = lo;
			cd->cd_hi = hi;
			cd->cd_pref_set = pref;
			cd->cd_range_set = true;
			cd->cd_deny_wait = 0;
			cd->cd_nsets++;
			atomic_store_relaxed(&cd->cd_cur, hi);
		} else {
			/*
			 * Refused, perhaps after some of the CPUs took
			 * it: the range last set is not what they hold,
			 * so any other range is handed down at once, the
			 * old one too.  Only this one waits its time.
			 */
			cd->cd_range_set = false;
			cd->cd_deny_wait = cd->cd_deny_wait == 0 ?
			    CPUFREQ_DENY_MIN_NS :
			    MIN(2 * cd->cd_deny_wait, CPUFREQ_DENY_MAX_NS);
			cd->cd_denied_until = cpufreq_now() +
			    cd->cd_deny_wait;
			cd->cd_denied_lo = lo;
			cd->cd_denied_hi = hi;
			cd->cd_denied_pref = pref;
		}
	}
}

/* The hottest of the CPUs that have looked lately; false: all idle. */
static bool
cpufreq_heat_hottest(struct cpufreq_domain *cd, u_int *tempp, u_int *khzp)
{
	const u_int now = getticks();
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	bool any = false;

	for (CPU_INFO_FOREACH(cii, ci)) {
		const struct cpufreq_cpu * const cc =
		    &cpufreq_cpus[cpu_index(ci)];
		u_int when, temp;

		if (!kcpuset_isset(cd->cd_cpus, cpu_index(ci)) ||
		    atomic_load_relaxed(&cc->cc_sensor) == NULL)
			continue;
		when = atomic_load_acquire(&cc->cc_sampled);
		if (when == 0 || now - when > 2 * mstohz(CPUFREQ_HEAT_MS))
			continue;
		temp = atomic_load_relaxed(&cc->cc_temp);
		if (temp == 0)
			continue;
		if (any && temp <= *tempp)
			continue;
		any = true;
		*tempp = temp;
		*khzp = atomic_load_relaxed(&cc->cc_khz);
	}
	return any;
}

/*
 * The lowest temperature at which a CPU of the domain protects itself.
 * UINT_MAX: some CPU has no sensor, and nobody would notice its heat.
 */
static u_int
cpufreq_heat_limit(struct cpufreq_domain *cd)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	u_int limit = UINT_MAX;

	KASSERT(mutex_owned(&cpufreq_list_lock));
	for (CPU_INFO_FOREACH(cii, ci)) {
		const struct cpufreq_sensor * const cs =
		    cpufreq_cpus[cpu_index(ci)].cc_sensor;

		if (!kcpuset_isset(cd->cd_cpus, cpu_index(ci)))
			continue;
		if (cs == NULL)
			return UINT_MAX;
		limit = MIN(limit, cs->cs_limit);
	}
	return limit;
}

/* The firmware's ceiling holds again. */
static void
cpufreq_heat_giveup(struct cpufreq_domain *cd)
{

	KASSERT(mutex_owned(&cd->cd_lock));
	if (cd->cd_heat_ok) {
		cd->cd_heat_ok = false;
		cpufreq_limits(cd);
		cpufreq_kick_locked(cd);
	}
}

/* Why the domain is slower than its profile allows, -1: it is not. */
static void
cpufreq_heat_degraded(struct cpufreq_domain *cd, int reason)
{

	KASSERT(mutex_owned(&cd->cd_lock));
	if (cd->cd_degraded == reason)
		return;
	if (reason >= 0)
		power_degraded(reason, true);
	if (cd->cd_degraded >= 0)
		power_degraded(cd->cd_degraded, false);
	cd->cd_degraded = reason;
}

static void
cpufreq_heat_switch(struct cpufreq_domain *cd, bool on)
{

	KASSERT(mutex_owned(&cd->cd_lock));
	cd->cd_heat_on = on;
	if (!on)
		cd->cd_heat_ok = false;
	atomic_store_relaxed(&cd->cd_heat_asleep, false);
	cpufreq_limits(cd);
	cpufreq_kick_locked(cd);
	cv_signal(&cd->cd_heatcv);
}

/*
 * The thread that turns temperatures into a ceiling.  It looks every
 * CPUFREQ_HEAT_MS as long as some CPU is busy.
 */
static void
cpufreq_heat_thread(void *arg)
{
	struct cpufreq_domain * const cd = arg;
	struct therm * const t = &cd->cd_therm;
	uint64_t now, last = 0;
	u_int temp = 0, khz = 0, quiet = 0, was;

	mutex_enter(&cd->cd_lock);
	while (!cd->cd_dying) {
		if (!cd->cd_heat_use || cd->cd_suspended != 0) {
			/* Switched off, or there is nothing to gain. */
			cpufreq_heat_giveup(cd);
			cpufreq_heat_degraded(cd, -1);
			cv_wait(&cd->cd_heatcv, &cd->cd_lock);
			continue;
		}
		if (cpufreq_heat_isbad(cd)) {
			quiet = 0;
			cpufreq_heat_giveup(cd);
			cpufreq_heat_degraded(cd, POWER_DEGRADED_SENSOR);
		} else if (cpufreq_heat_hottest(cd, &temp, &khz)) {
			quiet = 0;
			now = cpufreq_now();
			t->t_safe = MAX(cd->cd_fwceil, cd->cd_rates[0]);
			t->t_top = cd->cd_rates[cd->cd_nrates - 1];
			if (!cd->cd_heat_ok) {
				/* What was learned stays. */
				if (t->t_cool == 0)
					therm_start(t, temp);
				t->t_ceil = t->t_safe;
				t->t_age = 0;
				last = now;
			}
			was = cd->cd_heat_ok ? t->t_ceil : 0;
			t->t_ceil = MAX(t->t_ceil, t->t_safe);
			(void)therm_step(t, temp, khz != 0 ? khz : t->t_ceil,
			    (uint32_t)MIN((now - last) / 1000000, 1000));
			last = now;
			cd->cd_heat_ok = true;
			if (temp >= t->t_hard) {
				cd->cd_hot = now;
				cpufreq_heat_degraded(cd, POWER_DEGRADED_HEAT);
			} else if (cd->cd_degraded == POWER_DEGRADED_SENSOR)
				cpufreq_heat_degraded(cd, -1);
			if (t->t_ceil != was) {
				cpufreq_limits(cd);
				cpufreq_kick_locked(cd);
			}
		} else
			quiet++;
		if (cd->cd_degraded == POWER_DEGRADED_HEAT &&
		    cpufreq_now() - cd->cd_hot >= CPUFREQ_HEAT_HOT_NS)
			cpufreq_heat_degraded(cd, -1);
		atomic_store_relaxed(&cd->cd_heat_seen, (u_int)getticks());
		/* Not to bed before the last word about the heat is said. */
		if (quiet * CPUFREQ_HEAT_MS >= 1000 &&
		    cd->cd_degraded != POWER_DEGRADED_HEAT) {
			quiet = 0;
			atomic_store_relaxed(&cd->cd_heat_asleep, true);
			while (cd->cd_heat_asleep && cd->cd_heat_use &&
			    cd->cd_suspended == 0 && !cd->cd_dying)
				cv_wait(&cd->cd_heatcv, &cd->cd_lock);
			last = cpufreq_now();
		} else
			(void)cv_timedwait(&cd->cd_heatcv, &cd->cd_lock,
			    mstohz(CPUFREQ_HEAT_MS));
	}
	cpufreq_heat_degraded(cd, -1);
	mutex_exit(&cd->cd_lock);
	kthread_exit(0);
}

/*
 * Whether the ceiling is to come from the temperature: as the administrator
 * says, or else as the profile does.  Not by the profile where the
 * administrator has set the firmware's limits aside: there is no ceiling to
 * replace, and one from here would be a new one.
 */
static int
cpufreq_heat_decide(struct cpufreq_domain *cd)
{
	const struct cpufreq_profile * const cp =
	    &cpufreq_profiles[power_profile()];
	const u_int limit = cpufreq_heat_limit(cd);
	int error = 0;
	bool on;

	KASSERT(mutex_owned(&cpufreq_list_lock));

	mutex_enter(&cd->cd_lock);
	on = limit != UINT_MAX && (cd->cd_heat_admin > 0 ||
	    (cd->cd_heat_admin < 0 && cp->cp_heat && !cd->cd_nofirmware));
	mutex_exit(&cd->cd_lock);
	if (on && cd->cd_heatlwp == NULL) {
		error = kthread_create(PRI_NONE, KTHREAD_MPSAFE |
		    KTHREAD_MUSTJOIN, NULL, cpufreq_heat_thread, cd,
		    &cd->cd_heatlwp, "cpuheat/%s", cd->cd_name);
		if (error != 0) {
			cd->cd_heatlwp = NULL;
			on = false;
		}
	}
	mutex_enter(&cd->cd_lock);
	if (on) {
		cd->cd_therm.t_step = CPUFREQ_HEAT_STEP;
		cd->cd_therm.t_target = limit - cp->cp_margin;
		cd->cd_therm.t_hard = limit - CPUFREQ_HEAT_HARD;
		atomic_store_relaxed(&cd->cd_heat_hard,
		    limit - CPUFREQ_HEAT_HARD);
	}
	if (on || cd->cd_heat_on)
		cpufreq_heat_switch(cd, on);
	mutex_exit(&cd->cd_lock);
	return error;
}

/* The profile, or what a domain makes of it, is another. */
static void
cpufreq_profile_apply(struct cpufreq_domain *cd)
{
	const struct cpufreq_profile * const cp =
	    &cpufreq_profiles[power_profile()];
	struct cpufreq_req * const cr = &cd->cd_profile_req;

	KASSERT(mutex_owned(&cpufreq_list_lock));

	mutex_enter(&cd->cd_lock);
	atomic_store_relaxed(&cd->cd_pref, cd->cd_pref_admin >= 0 ?
	    (u_int)cd->cd_pref_admin : cp->cp_pref);
	if (cd->cd_profile_listed)
		LIST_REMOVE(cr, cr_list);
	cd->cd_profile_listed = cp->cp_sustained && cd->cd_sustained != 0;
	if (cd->cd_profile_listed) {
		cr->cr_domain = cd;
		cr->cr_kind = CPUFREQ_REQ_MAX;
		cr->cr_khz = cd->cd_sustained;
		cr->cr_who = power_profile_name(POWER_PROFILE_SAVER);
		LIST_INSERT_HEAD(&cd->cd_reqs, cr, cr_list);
	}
	cpufreq_limits(cd);
	cpufreq_kick_locked(cd);
	mutex_exit(&cd->cd_lock);
	if (cpufreq_heat_decide(cd) != 0)
		log(LOG_WARNING, "cpufreq: %s: no thread to watch the "
		    "temperature, the firmware's ceiling stays\n",
		    cd->cd_name);
}

/* From power_profile(9), in a thread. */
static void
cpufreq_profile_changed(void *arg)
{
	struct cpufreq_domain *cd;

	mutex_enter(&cpufreq_list_lock);
	LIST_FOREACH(cd, &cpufreq_domains, cd_list)
		cpufreq_profile_apply(cd);
	mutex_exit(&cpufreq_list_lock);
}

/* A rate that no CPU goes above anyway is no news, nor one below all. */
static u_int
cpufreq_sustained(const struct cpufreq_domain *cd, u_int khz)
{

	return khz >= cd->cd_rates[0] && khz < cd->cd_rates[cd->cd_nrates - 1] ?
	    khz : 0;
}

void
cpufreq_domain_sustained(struct cpufreq_domain *cd, u_int khz)
{

	mutex_enter(&cpufreq_list_lock);
	khz = cpufreq_sustained(cd, khz);
	if (khz != cd->cd_sustained) {
		cd->cd_sustained = khz;
		cpufreq_profile_apply(cd);
	}
	mutex_exit(&cpufreq_list_lock);
}

static struct cpufreq_cpu *
cpufreq_cpus_get(void)
{

	KASSERT(mutex_owned(&cpufreq_list_lock));
	if (cpufreq_cpus == NULL)
		atomic_store_release(&cpufreq_cpus, (struct cpufreq_cpu *)
		    kmem_zalloc(maxcpus * sizeof(struct cpufreq_cpu),
		    KM_SLEEP));
	return cpufreq_cpus;
}

void
cpufreq_sensor_attach(struct cpu_info *ci, const struct cpufreq_sensor *cs)
{
	struct cpufreq_sensor * const copy = kmem_alloc(sizeof(*copy),
	    KM_SLEEP);
	struct cpufreq_domain *cd;
	struct cpufreq_cpu *cc;

	RUN_ONCE(&cpufreq_once, cpufreq_domain_init);
	*copy = *cs;
	mutex_enter(&cpufreq_list_lock);
	cc = &cpufreq_cpus_get()[cpu_index(ci)];
	KASSERT(cc->cc_sensor == NULL);
	atomic_store_release(&cc->cc_sensor, copy);
	/* It may be the last one that a domain has waited for. */
	LIST_FOREACH(cd, &cpufreq_domains, cd_list) {
		if (kcpuset_isset(cd->cd_cpus, cpu_index(ci)))
			(void)cpufreq_heat_decide(cd);
	}
	mutex_exit(&cpufreq_list_lock);
}

void
cpufreq_sensor_detach(struct cpu_info *ci)
{
	struct cpufreq_cpu *cc;
	struct cpufreq_sensor *cs;
	struct cpufreq_domain *cd;

	mutex_enter(&cpufreq_list_lock);
	LIST_FOREACH(cd, &cpufreq_domains, cd_list) {
		if (!kcpuset_isset(cd->cd_cpus, cpu_index(ci)))
			continue;
		mutex_enter(&cd->cd_lock);
		cpufreq_heat_switch(cd, false);
		mutex_exit(&cd->cd_lock);
	}
	cc = &cpufreq_cpus[cpu_index(ci)];
	cs = cc->cc_sensor;
	atomic_store_relaxed(&cc->cc_sensor, NULL);
	mutex_exit(&cpufreq_list_lock);
	/* A tick that has it is over when the CPU has run something else. */
	xc_barrier(0);
	kmem_free(cs, sizeof(*cs));
}

/*
 * Requests: not below, or not above, a rate, for as long as they
 * stand.
 */
static struct cpufreq_req *
cpufreq_req_alloc(int kind, u_int khz, const char *who)
{
	const bool firmware = (kind & CPUFREQ_REQ_FIRMWARE) != 0;
	const bool admin = (kind & CPUFREQ_REQ_ADMIN) != 0;
	struct cpufreq_req *cr;

	kind &= ~(CPUFREQ_REQ_FIRMWARE | CPUFREQ_REQ_ADMIN);
	KASSERT(kind == CPUFREQ_REQ_MIN || kind == CPUFREQ_REQ_MAX);

	cr = kmem_zalloc(sizeof(*cr), KM_SLEEP);
	cr->cr_kind = kind;
	cr->cr_firmware = firmware;
	cr->cr_admin = admin;
	cr->cr_khz = khz;
	cr->cr_who = who;
	return cr;
}

static void
cpufreq_req_enlist(struct cpufreq_domain *cd, struct cpufreq_req *cr)
{

	cr->cr_domain = cd;
	mutex_enter(&cd->cd_lock);
	LIST_INSERT_HEAD(&cd->cd_reqs, cr, cr_list);
	cpufreq_limits(cd);
	cpufreq_kick_locked(cd);
	mutex_exit(&cd->cd_lock);
}

struct cpufreq_req *
cpufreq_req_add(struct cpufreq_domain *cd, int kind, u_int khz,
    const char *who)
{
	struct cpufreq_req * const cr = cpufreq_req_alloc(kind, khz, who);

	cpufreq_req_enlist(cd, cr);
	return cr;
}

/*
 * The same for the domain of a CPU, whichever that is.  If the CPU
 * has none yet, the request waits for one.
 */
struct cpufreq_req *
cpufreq_req_add_cpu(struct cpu_info *ci, int kind, u_int khz,
    const char *who)
{
	struct cpufreq_req * const cr = cpufreq_req_alloc(kind, khz, who);
	struct cpufreq_domain *cd;

	RUN_ONCE(&cpufreq_once, cpufreq_domain_init);
	cr->cr_bycpu = true;
	cr->cr_cpu = cpu_index(ci);

	mutex_enter(&cpufreq_list_lock);
	cd = cpufreq_domain_of(ci);
	if (cd == NULL)
		cd = cpufreq_all;
	if (cd != NULL) {
		cpufreq_req_enlist(cd, cr);
	} else {
		LIST_INSERT_HEAD(&cpufreq_waiting, cr, cr_list);
	}
	mutex_exit(&cpufreq_list_lock);
	return cr;
}

/* Not from an interrupt: a request that waits is under a sleep lock.  */
void
cpufreq_req_update(struct cpufreq_req *cr, u_int khz)
{
	struct cpufreq_domain *cd;

	KASSERT(!cpu_intr_p());

	mutex_enter(&cpufreq_list_lock);
	cd = cr->cr_domain;
	if (cd == NULL) {
		cr->cr_khz = khz;
	} else {
		mutex_enter(&cd->cd_lock);
		cr->cr_khz = khz;
		cpufreq_limits(cd);
		cpufreq_kick_locked(cd);
		mutex_exit(&cd->cd_lock);
	}
	mutex_exit(&cpufreq_list_lock);
}

void
cpufreq_req_remove(struct cpufreq_req *cr)
{
	struct cpufreq_domain *cd;

	KASSERT(!cpu_intr_p());

	mutex_enter(&cpufreq_list_lock);
	cd = cr->cr_domain;
	if (cd == NULL) {
		LIST_REMOVE(cr, cr_list);
	} else {
		mutex_enter(&cd->cd_lock);
		LIST_REMOVE(cr, cr_list);
		cpufreq_limits(cd);
		cpufreq_kick_locked(cd);
		mutex_exit(&cd->cd_lock);
	}
	mutex_exit(&cpufreq_list_lock);
	kmem_free(cr, sizeof(*cr));
}

/* The policy; for CPUFREQ_POLICY_FIXED, the rate.  */
void
cpufreq_domain_policy(struct cpufreq_domain *cd, int policy, u_int khz)
{

	mutex_enter(&cd->cd_lock);
	if (policy == CPUFREQ_POLICY_FIXED)
		cd->cd_fixed = khz;
	atomic_store_relaxed(&cd->cd_policy, policy);
	cd->cd_quiet_since = 0;
	cd->cd_busy_since = 0;
	cpufreq_limits(cd);		/* the profile's request */
	cpufreq_kick_locked(cd);
	mutex_exit(&cd->cd_lock);
}

/*
 * The rate now.  Where the hardware chooses it, that is what the
 * driver measures, which may sleep, or else the highest rate allowed.
 */
u_int
cpufreq_domain_rate(struct cpufreq_domain *cd)
{
	u_int khz;

	if (cd->cd_get == NULL)
		return atomic_load_relaxed(&cd->cd_cur);

	/* Nothing is asked of hardware that is not back.  */
	mutex_enter(&cd->cd_lock);
	if (cd->cd_suspended != 0) {
		khz = cd->cd_cur;
		mutex_exit(&cd->cd_lock);
		return khz;
	}
	cd->cd_busy++;
	mutex_exit(&cd->cd_lock);

	khz = (*cd->cd_get)(cd->cd_cookie);

	mutex_enter(&cd->cd_lock);
	if (--cd->cd_busy == 0)
		cv_broadcast(&cd->cd_idlecv);
	mutex_exit(&cd->cd_lock);
	return khz;
}

/*
 * A device of the domain's driver is about to lose its state: the
 * machine suspends.  Called from the device's suspend handler, once
 * for each device.  On return nobody is in the driver, and nobody
 * goes in before every device that came here has been through
 * cpufreq_domain_resume.
 */
void
cpufreq_domain_suspend(struct cpufreq_domain *cd)
{

	mutex_enter(&cd->cd_lock);
	cd->cd_suspended++;
	cpufreq_heat_giveup(cd);
	while (cd->cd_busy != 0)
		cv_wait(&cd->cd_idlecv, &cd->cd_lock);
	mutex_exit(&cd->cd_lock);
}

/*
 * The device is back, and its hardware as the driver's resume handler
 * left it: without the rate or the range it had.  When the last
 * device is back the thread hands that down again.
 */
void
cpufreq_domain_resume(struct cpufreq_domain *cd)
{

	mutex_enter(&cd->cd_lock);
	KASSERT(cd->cd_suspended != 0);
	if (cd->cd_range != NULL)
		cd->cd_range_set = false;
	else
		cd->cd_stale = true;
	if (--cd->cd_suspended == 0) {
		cpufreq_kick_locked(cd);
		cv_signal(&cd->cd_heatcv);
	}
	mutex_exit(&cd->cd_lock);
}

struct cpufreq_domain *
cpufreq_domain_of(struct cpu_info *ci)
{

	if (cpufreq_cpus == NULL)
		return NULL;
	return atomic_load_relaxed(&cpufreq_cpus[cpu_index(ci)].cc_domain);
}

static const char * const cpufreq_policy_names[] = {
	[CPUFREQ_POLICY_AUTO] = "auto",
	[CPUFREQ_POLICY_FIXED] = "fixed",
	[CPUFREQ_POLICY_MAX] = "max",
	[CPUFREQ_POLICY_MIN] = "min",
};

static int
cpufreq_sysctl_policy(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct cpufreq_domain * const cd = node.sysctl_data;
	char buf[8];
	int error;
	u_int i;

	strlcpy(buf, cpufreq_policy_names[atomic_load_relaxed(&cd->cd_policy)],
	    sizeof(buf));
	node.sysctl_data = buf;
	node.sysctl_size = sizeof(buf);
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	for (i = 0; i < __arraycount(cpufreq_policy_names); i++) {
		if (strcmp(buf, cpufreq_policy_names[i]) == 0) {
			/*
			 * Fixed, with no rate given: the rate last
			 * set, which for hardware that chooses its
			 * own is the top of its range, not whatever
			 * it happens to run at.
			 */
			cpufreq_domain_policy(cd, i, i == CPUFREQ_POLICY_FIXED ?
			    atomic_load_relaxed(&cd->cd_cur) : 0);
			return 0;
		}
	}
	return EINVAL;
}

/* The rate: reading it tells; writing it fixes it.  */
static int
cpufreq_sysctl_rate(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct cpufreq_domain * const cd = node.sysctl_data;
	int khz = cpufreq_domain_rate(cd), error;

	node.sysctl_data = &khz;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (khz <= 0)
		return EINVAL;
	cpufreq_domain_policy(cd, CPUFREQ_POLICY_FIXED, khz);
	return 0;
}

/* The administrator's own "not below" and "not above"; 0 lifts one.  */
static int
cpufreq_sysctl_limit(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct cpufreq_domain * const cd = node.sysctl_data;
	const int kind = (strcmp(rnode->sysctl_name, "min") == 0) ?
	    CPUFREQ_REQ_MIN : CPUFREQ_REQ_MAX;
	struct cpufreq_req **crp = (kind == CPUFREQ_REQ_MIN) ?
	    &cd->cd_admin_min : &cd->cd_admin_max;
	struct cpufreq_req *cr;
	int khz, error;

	mutex_enter(&cd->cd_lock);
	khz = *crp != NULL ? (*crp)->cr_khz : 0;
	mutex_exit(&cd->cd_lock);

	node.sysctl_data = &khz;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (khz < 0)
		return EINVAL;

	/* One writer at a time: sysctl's own lock is held.  */
	cr = *crp;
	if (khz == 0) {
		if (cr != NULL) {
			*crp = NULL;
			cpufreq_req_remove(cr);
		}
	} else if (cr != NULL)
		cpufreq_req_update(cr, khz);
	else
		*crp = cpufreq_req_add(cd, kind | CPUFREQ_REQ_ADMIN, khz,
		    "sysctl");
	return 0;
}

/* Who asks for which limit, one to a line.  */
static int
cpufreq_sysctl_requests(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct cpufreq_domain * const cd = node.sysctl_data;
	struct cpufreq_req *cr;
	const size_t len = 1024;
	const char *note;
	size_t off = 0;
	char *buf;
	int error;

	buf = kmem_zalloc(len, KM_SLEEP);
	mutex_enter(&cd->cd_lock);
	LIST_FOREACH(cr, &cd->cd_reqs, cr_list) {
		if (off >= len - 1)
			break;
		note = "";
		if (cr->cr_firmware)
			note = cd->cd_nofirmware ? " (firmware, ignored)" :
			    cd->cd_heat_ok && cr->cr_kind == CPUFREQ_REQ_MAX ?
			    " (firmware, replaced)" : " (firmware)";
		else if (cr == &cd->cd_profile_req) {
			/* Set aside where the administrator wants more. */
			if (cd->cd_policy != CPUFREQ_POLICY_AUTO ||
			    (cd->cd_admin_min != NULL &&
			    cd->cd_admin_min->cr_khz > cr->cr_khz))
				note = " (set aside)";
		}
		off += snprintf(buf + off, len - off, "%s%s %u %s%s",
		    off ? "\n" : "",
		    cr->cr_kind == CPUFREQ_REQ_MIN ? "min" : "max",
		    cr->cr_khz, cr->cr_who, note);
	}
	if (cd->cd_heat_ok && off < len - 1)
		off += snprintf(buf + off, len - off, "%smax %u temperature",
		    off ? "\n" : "", cd->cd_therm.t_ceil);
	mutex_exit(&cd->cd_lock);
	node.sysctl_data = buf;
	node.sysctl_size = MIN(off, len - 1) + 1;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	kmem_free(buf, len);
	return error;
}

/*
 * Whether the firmware's limits are kept.  They are unless the
 * administrator says otherwise, and that is said in the log.
 */
static int
cpufreq_sysctl_firmware(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct cpufreq_domain * const cd = node.sysctl_data;
	int heard = !cd->cd_nofirmware, error;
	bool change;

	node.sysctl_data = &heard;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (heard != 0 && heard != 1)
		return EINVAL;
	mutex_enter(&cd->cd_lock);
	change = cd->cd_nofirmware != !heard;
	cd->cd_nofirmware = !heard;
	cpufreq_limits(cd);
	cpufreq_kick_locked(cd);
	mutex_exit(&cd->cd_lock);
	mutex_enter(&cpufreq_list_lock);
	(void)cpufreq_heat_decide(cd);
	mutex_exit(&cpufreq_list_lock);
	if (change)
		log(LOG_NOTICE, "cpufreq: %s: the firmware's limits are %s\n",
		    cd->cd_name, heard ? "kept again" :
		    "ignored, as the administrator asked");
	return 0;
}

static int
cpufreq_sysctl_thermal(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct cpufreq_domain * const cd = node.sysctl_data;
	int on = cd->cd_heat_admin, error = 0;

	node.sysctl_data = &on;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (on < -1 || on > 1)
		return EINVAL;

	mutex_enter(&cpufreq_list_lock);
	if (on == 1 && cpufreq_heat_limit(cd) == UINT_MAX)
		error = EOPNOTSUPP;		/* no sensor */
	else {
		mutex_enter(&cd->cd_lock);
		cd->cd_heat_admin = on;
		mutex_exit(&cd->cd_lock);
		error = cpufreq_heat_decide(cd);
	}
	mutex_exit(&cpufreq_list_lock);
	return error;
}

static int
cpufreq_sysctl_ceiling(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct cpufreq_domain * const cd = node.sysctl_data;
	const u_int ceil = atomic_load_relaxed(&cd->cd_ceil);
	int val = ceil == UINT_MAX ? 0 : (int)ceil;

	node.sysctl_data = &val;
	return sysctl_lookup(SYSCTLFN_CALL(&node));
}

/* What the hardware is to prefer where it chooses the rate.  */
static int
cpufreq_sysctl_pref(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct cpufreq_domain * const cd = node.sysctl_data;
	int pref = atomic_load_relaxed(&cd->cd_pref), error;

	node.sysctl_data = &pref;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (pref < -1 || pref > CPUFREQ_PREF_SAVING)
		return EINVAL;
	mutex_enter(&cpufreq_list_lock);
	mutex_enter(&cd->cd_lock);
	cd->cd_pref_admin = pref;
	mutex_exit(&cd->cd_lock);
	cpufreq_profile_apply(cd);
	mutex_exit(&cpufreq_list_lock);
	return 0;
}

static void
cpufreq_sysctl_setup(struct cpufreq_domain *cd)
{
	const struct sysctlnode *root, *node;
	char *avail;
	size_t len, off = 0;
	u_int i;

	len = cd->cd_nrates * 12;
	avail = kmem_zalloc(len, KM_SLEEP);
	cd->cd_avail = avail;
	cd->cd_availlen = len;
	for (i = 0; i < cd->cd_nrates; i++)
		off += snprintf(avail + off, len - off, "%s%u",
		    i ? " " : "", cd->cd_rates[i]);

	if (sysctl_createv(&cd->cd_log, 0, NULL, &root, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "cpufreq", SYSCTL_DESCR("CPU clock rates"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL) != 0 ||
	    sysctl_createv(&cd->cd_log, 0, &root, &node, 0,
	    CTLTYPE_NODE, cd->cd_name, NULL,
	    NULL, 0, NULL, 0, CTL_CREATE, CTL_EOL) != 0)
		return;

	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_STRING, "policy",
	    SYSCTL_DESCR("auto, max, min or fixed"),
	    cpufreq_sysctl_policy, 0, (void *)cd, 8, CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_INT, "rate",
	    SYSCTL_DESCR("The rate, kHz; writing fixes it at the lowest "
	    "rate that is enough"),
	    cpufreq_sysctl_rate, 0, (void *)cd, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_INT, "min", SYSCTL_DESCR("Not below, kHz; 0 for none"),
	    cpufreq_sysctl_limit, 0, (void *)cd, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_INT, "max", SYSCTL_DESCR("Not above, kHz; 0 for none"),
	    cpufreq_sysctl_limit, 0, (void *)cd, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "requests",
	    SYSCTL_DESCR("Limits asked for: kind, kHz, by whom"),
	    cpufreq_sysctl_requests, 0, (void *)cd, 1024,
	    CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_INT, "firmware",
	    SYSCTL_DESCR("Keep the limits the firmware asks for: 1 or 0"),
	    cpufreq_sysctl_firmware, 0, (void *)cd, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_INT, "thermal",
	    SYSCTL_DESCR("Take the ceiling from the temperature rather than "
	    "from the firmware: 1, 0, or -1 for as the power profile says"),
	    cpufreq_sysctl_thermal, 0, (void *)cd, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_INT, "ceiling",
	    SYSCTL_DESCR("The highest rate allowed now, kHz; 0 for any"),
	    cpufreq_sysctl_ceiling, 0, (void *)cd, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_STRING, "available", SYSCTL_DESCR("The rates, kHz"),
	    NULL, 0, avail, off + 1, CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_QUAD, "changes", SYSCTL_DESCR("Rate changes made"),
	    NULL, 0, &cd->cd_nsets, 0, CTL_CREATE, CTL_EOL);
	if (cd->cd_range != NULL) {
		sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_READWRITE,
		    CTLTYPE_INT, "preference",
		    SYSCTL_DESCR("What the hardware favours: 0 speed, "
		    "255 saving; -1 for as the power profile says"),
		    cpufreq_sysctl_pref, 0, (void *)cd, 0,
		    CTL_CREATE, CTL_EOL);
		return;
	}
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_QUAD, "hold",
	    SYSCTL_DESCR("Wait before slowing down, ns"),
	    NULL, 0, &cd->cd_hold, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_QUAD, "cost",
	    SYSCTL_DESCR("Time a rate change takes, ns, average"),
	    NULL, 0, &cd->cd_settime, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(&cd->cd_log, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_INT, "headroom", SYSCTL_DESCR("Headroom, eighths"),
	    NULL, 0, &cd->cd_headroom, 0, CTL_CREATE, CTL_EOL);
}

/*
 * A clock domain.  A domain of every CPU takes in the CPUs attached
 * later too.  Returns NULL if one of its CPUs has a domain already or
 * the thread cannot be made.
 */
struct cpufreq_domain *
cpufreq_domain_register(const struct cpufreq_attach_args *ca)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	struct cpufreq_domain *cd;
	struct cpufreq_req *cr, *ncr;
	bool taken = false;
	u_int i;

	KASSERT(ca->ca_nrates >= 1);
	for (i = 1; i < ca->ca_nrates; i++)
		KASSERT(ca->ca_rates[i - 1] < ca->ca_rates[i]);
	KASSERT((ca->ca_set != NULL) != (ca->ca_range != NULL));
	if (ca->ca_range == NULL) {
		for (i = 0; i < ca->ca_nrates; i++) {
			if (ca->ca_rates[i] == ca->ca_current)
				break;
		}
		KASSERT(i < ca->ca_nrates);
	}

	RUN_ONCE(&cpufreq_once, cpufreq_domain_init);

	cd = kmem_zalloc(sizeof(*cd), KM_SLEEP);
	cd->cd_name = ca->ca_name;
	cd->cd_nrates = ca->ca_nrates;
	cd->cd_rates = kmem_alloc(ca->ca_nrates * sizeof(u_int), KM_SLEEP);
	memcpy(cd->cd_rates, ca->ca_rates, ca->ca_nrates * sizeof(u_int));
	cd->cd_set = ca->ca_set;
	cd->cd_range = ca->ca_range;
	cd->cd_get = ca->ca_get;
	cd->cd_cookie = ca->ca_cookie;
	cd->cd_cur = ca->ca_range != NULL ?
	    ca->ca_rates[ca->ca_nrates - 1] : ca->ca_current;
	cd->cd_pref = CPUFREQ_PREF_BALANCED;
	cd->cd_pref_admin = -1;
	cd->cd_heat_admin = -1;
	cd->cd_degraded = -1;
	cd->cd_sustained = cpufreq_sustained(cd, ca->ca_sustained);
	cd->cd_policy = CPUFREQ_POLICY_AUTO;
	cd->cd_ceil = UINT_MAX;
	cd->cd_fwceil = UINT_MAX;
	cd->cd_headroom = 10;			/* 1.25 */
	cd->cd_hold = 2 * CPUFREQ_HALFLIFE_NS;
	LIST_INIT(&cd->cd_reqs);
	mutex_init(&cd->cd_lock, MUTEX_DEFAULT, IPL_SOFTCLOCK);
	cv_init(&cd->cd_cv, "cpufreq");
	cv_init(&cd->cd_idlecv, "cpufreqi");
	cv_init(&cd->cd_heatcv, "cpuheat");
	kcpuset_create(&cd->cd_cpus, true);
	for (CPU_INFO_FOREACH(cii, ci)) {
		if (ca->ca_cpus == NULL ||
		    kcpuset_isset(ca->ca_cpus, cpu_index(ci)))
			kcpuset_set(cd->cd_cpus, cpu_index(ci));
	}
	cd->cd_sih = softint_establish(SOFTINT_CLOCK | SOFTINT_MPSAFE,
	    cpufreq_kick, cd);

	mutex_enter(&cpufreq_list_lock);
	(void)cpufreq_cpus_get();
	for (CPU_INFO_FOREACH(cii, ci)) {
		if (kcpuset_isset(cd->cd_cpus, cpu_index(ci)) &&
		    cpufreq_cpus[cpu_index(ci)].cc_domain != NULL)
			taken = true;
	}
	if (taken || cpufreq_all != NULL || cd->cd_sih == NULL ||
	    kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN, NULL,
	    cd->cd_range != NULL ? cpufreq_range_thread : cpufreq_thread, cd,
	    &cd->cd_lwp, "cpufreq/%s", cd->cd_name) != 0) {
		mutex_exit(&cpufreq_list_lock);
		if (cd->cd_sih != NULL)
			softint_disestablish(cd->cd_sih);
		kcpuset_destroy(cd->cd_cpus);
		cv_destroy(&cd->cd_cv);
		cv_destroy(&cd->cd_idlecv);
		cv_destroy(&cd->cd_heatcv);
		mutex_destroy(&cd->cd_lock);
		kmem_free(cd->cd_rates, cd->cd_nrates * sizeof(u_int));
		kmem_free(cd, sizeof(*cd));
		return NULL;
	}
	LIST_INSERT_HEAD(&cpufreq_domains, cd, cd_list);
	if (ca->ca_cpus == NULL)
		atomic_store_release(&cpufreq_all, cd);
	for (CPU_INFO_FOREACH(cii, ci)) {
		if (kcpuset_isset(cd->cd_cpus, cpu_index(ci)))
			atomic_store_release(
			    &cpufreq_cpus[cpu_index(ci)].cc_domain, cd);
	}
	/* The requests that waited for a domain of these CPUs.  */
	LIST_FOREACH_SAFE(cr, &cpufreq_waiting, cr_list, ncr) {
		if (kcpuset_isset(cd->cd_cpus, cr->cr_cpu)) {
			LIST_REMOVE(cr, cr_list);
			cpufreq_req_enlist(cd, cr);
		}
	}
	/* A profile that changes from here on finds the domain listed. */
	cpufreq_profile_apply(cd);
	mutex_exit(&cpufreq_list_lock);

	cpufreq_sysctl_setup(cd);
	return cd;
}

/*
 * The domain goes away: its driver detaches.  The driver has removed
 * the requests it made with cpufreq_req_add; those made for a CPU
 * wait for the CPU's next domain.  The rate stays as it was last set.
 */
void
cpufreq_domain_unregister(struct cpufreq_domain *cd)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	struct cpufreq_req *cr, *ncr;

	/* No new readers of the settings, and the running ones finish.  */
	sysctl_teardown(&cd->cd_log);

	mutex_enter(&cpufreq_list_lock);
	LIST_REMOVE(cd, cd_list);
	if (cpufreq_all == cd)
		atomic_store_release(&cpufreq_all, NULL);
	for (CPU_INFO_FOREACH(cii, ci)) {
		struct cpufreq_cpu * const cc = &cpufreq_cpus[cpu_index(ci)];

		if (cc->cc_domain == cd)
			atomic_store_release(&cc->cc_domain, NULL);
	}
	mutex_enter(&cd->cd_lock);
	LIST_FOREACH_SAFE(cr, &cd->cd_reqs, cr_list, ncr) {
		LIST_REMOVE(cr, cr_list);
		if (cr->cr_bycpu) {
			cr->cr_domain = NULL;
			LIST_INSERT_HEAD(&cpufreq_waiting, cr, cr_list);
		} else if (cr != &cd->cd_profile_req) {
			KASSERT(cr == cd->cd_admin_min ||
			    cr == cd->cd_admin_max);
			kmem_free(cr, sizeof(*cr));
		}
	}
	cd->cd_dying = true;
	cpufreq_kick_locked(cd);
	cv_signal(&cd->cd_heatcv);
	mutex_exit(&cd->cd_lock);
	mutex_exit(&cpufreq_list_lock);

	/*
	 * A tick that read the domain before it was taken away has
	 * finished once every CPU has run something else, and the
	 * soft interrupt it may have asked for once that is gone.
	 */
	xc_barrier(0);
	softint_disestablish(cd->cd_sih);
	(void)kthread_join(cd->cd_lwp);
	if (cd->cd_heatlwp != NULL)
		(void)kthread_join(cd->cd_heatlwp);

	kcpuset_destroy(cd->cd_cpus);
	cv_destroy(&cd->cd_cv);
	cv_destroy(&cd->cd_idlecv);
	cv_destroy(&cd->cd_heatcv);
	mutex_destroy(&cd->cd_lock);
	if (cd->cd_avail != NULL)
		kmem_free(cd->cd_avail, cd->cd_availlen);
	kmem_free(cd->cd_rates, cd->cd_nrates * sizeof(u_int));
	kmem_free(cd, sizeof(*cd));
}
