/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The arithmetic of the CPU clock rates (cpufreq_pick,
 * cpufreq_util_step and cpufreq_want in sys/kern/kern_cpufreq.c,
 * copied here), for every input.
 *
 * cpufreq_pick, for any four ascending rates and any want, floor and
 * ceiling: the result is one of the rates; it is not above the
 * ceiling if any rate is that low; it is enough for what is wanted
 * and for the floor, as far as the ceiling and the rates allow; and
 * no lower rate would do.
 *
 * cpufreq_util_step, for any share up to one, any time and any busy
 * time: the share stays at most one; a fully busy interval does not
 * lower it and an idle one does not raise it; an interval of a tenth
 * of a millisecond or more moves it, down when idle and up when
 * busy; the division is of small numbers.
 *
 * cpufreq_want: a CPU busy all the time wants at least the rate it
 * has, an idle one nothing.
 *
 * With -DNO_BARRIER cpufreq_pick does not stop at the ceiling, and
 * the check fails.
 */

typedef unsigned int u_int;
typedef unsigned long long uint64_t;
typedef unsigned int uint32_t;
#define	UINT_MAX		0xffffffffU
#define	CPUFREQ_UTIL_ONE	1024U
#define	CPUFREQ_HALFLIFE_NS	32000000U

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
#ifndef NO_BARRIER
		if (rates[i] > ceil)
			break;
#endif
		r = rates[i];
		if (rates[i] >= want)
			break;
	}
	return r;
}

/* 2^(-k/8) in 1/65536ths.  */
static const uint32_t cpufreq_decay8[8] = {
	65536, 60097, 55109, 50535, 46341, 42495, 38968, 35734
};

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
	__CPROVER_assert(dt <= 2048 && busy <= dt, "small enough");
	share = (u_int)busy * CPUFREQ_UTIL_ONE / (u_int)dt;
	__CPROVER_assert(y <= 65536 && share <= CPUFREQ_UTIL_ONE, "weights");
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

u_int nondet_uint(void);
uint64_t nondet_u64(void);

#define	N	4

int
main(void)
{
	u_int rates[N], n, i, want, flr, ceil, r, need;
	_Bool israte = 0, lower_would_do = 0, higher_allowed = 0;

	/* cpufreq_pick */
	n = nondet_uint();
	__CPROVER_assume(n >= 1 && n <= N);
	for (i = 0; i < N; i++) {
		rates[i] = nondet_uint();
		if (i > 0 && i < n)
			__CPROVER_assume(rates[i - 1] < rates[i]);
	}
	want = nondet_uint();
	flr = nondet_uint();
	ceil = nondet_uint();
	/* A loop for each number of rates: the checker unwinds each.  */
	switch (n) {
	case 1:	 r = cpufreq_pick(rates, 1, want, flr, ceil); break;
	case 2:	 r = cpufreq_pick(rates, 2, want, flr, ceil); break;
	case 3:	 r = cpufreq_pick(rates, 3, want, flr, ceil); break;
	default: r = cpufreq_pick(rates, 4, want, flr, ceil); break;
	}

	need = want > flr ? want : flr;
	if (need > ceil)
		need = ceil;
	for (i = 0; i < N; i++) {
		if (i >= n)
			continue;
		if (rates[i] == r)
			israte = 1;
		if (rates[i] < r && rates[i] >= need)
			lower_would_do = 1;
		if (rates[i] > r && rates[i] <= ceil)
			higher_allowed = 1;
	}
	__CPROVER_assert(israte, "one of the rates");
	__CPROVER_assert(rates[0] > ceil || r <= ceil, "not above the ceiling");
	__CPROVER_assert(r >= need || !higher_allowed,
	    "enough, as far as the ceiling and the rates allow");
	__CPROVER_assert(!lower_would_do, "the lowest that is enough");
	__CPROVER_assert(rates[0] <= ceil || r == rates[0],
	    "the lowest when none is under the ceiling");

	/* cpufreq_util_step */
	{
		u_int util = nondet_uint(), u1;
		uint64_t dt = nondet_u64(), busy = nondet_u64();

		__CPROVER_assume(util <= CPUFREQ_UTIL_ONE);
		u1 = cpufreq_util_step(util, dt, busy);
		__CPROVER_assert(u1 <= CPUFREQ_UTIL_ONE, "at most one");
		if (busy >= dt)
			__CPROVER_assert(u1 >= util, "busy does not lower");
		if (busy == 0)
			__CPROVER_assert(u1 <= util, "idle does not raise");
		/* From a tenth of a millisecond on, an interval tells.  */
		if (dt >= 100000 && busy == 0 && util > 0)
			__CPROVER_assert(u1 < util, "idle lowers");
		if (dt >= 100000 && busy >= dt && util < CPUFREQ_UTIL_ONE)
			__CPROVER_assert(u1 > util, "busy raises");
	}

	/* cpufreq_want */
	{
		u_int cur = nondet_uint(), util = nondet_uint();
		u_int h = nondet_uint(), w;

		__CPROVER_assume(util <= CPUFREQ_UTIL_ONE && h >= 8 && h <= 16);
		w = cpufreq_want(cur, util, h);
		if (util == CPUFREQ_UTIL_ONE)
			__CPROVER_assert(w >= cur, "busy: at least the rate");
		if (util == 0)
			__CPROVER_assert(w == 0, "idle: nothing");
	}
	return 0;
}
