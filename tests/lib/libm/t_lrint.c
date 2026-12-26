/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * lrint(3), llrint(3), lround(3), llround(3) and round(3): values and
 * exceptions in every rounding mode, up to the ends of the integers.
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <fenv.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

/* x87 has one more, for subnormal operands. */
#define	IEEE_FLAGS	(FE_INVALID | FE_DIVBYZERO | FE_OVERFLOW |	\
			 FE_UNDERFLOW | FE_INEXACT)

static const struct {
	int		m;
	const char	*name;
} modes[] = {
#ifdef FE_TONEAREST
	{ FE_TONEAREST, "to nearest" },
#endif
#ifdef FE_DOWNWARD
	{ FE_DOWNWARD, "down" },
#endif
#ifdef FE_UPWARD
	{ FE_UPWARD, "up" },
#endif
#ifdef FE_TOWARDZERO
	{ FE_TOWARDZERO, "to zero" },
#endif
};

/* What x = n + q/4 rounds to: 0 <= q < 4.  Only integers are used. */
static long long
expect(long long n, int q, int mode)
{

	if (q == 0)
		return n;
	switch (mode) {
#ifdef FE_DOWNWARD
	case FE_DOWNWARD:
		return n;
#endif
#ifdef FE_UPWARD
	case FE_UPWARD:
		return n + 1;
#endif
#ifdef FE_TOWARDZERO
	case FE_TOWARDZERO:
		return n < 0 ? n + 1 : n;
#endif
	default:
		return q < 2 ? n : q > 2 ? n + 1 : n + (n & 1);
	}
}

static int bad;

static void
result(const char *fn, double x, const char *mode, long long got, int gotex,
    long long want, int wantex, bool any)
{

	gotex &= IEEE_FLAGS;
	if ((any || got == want) && gotex == wantex)
		return;
	if (bad++ < 20)
		printf("%s(%a) %s: %lld, exceptions %#x; want %lld, %#x\n",
		    fn, x, mode, got, gotex, want, wantex);
}

#define	TRY(fn, type, x, mode, want, wantex, any) do {			\
	volatile type _x = (type)(x);					\
	long long _r;							\
									\
	fesetround(modes[mode].m);					\
	feclearexcept(FE_ALL_EXCEPT);					\
	_r = fn(_x);							\
	const int _ex = fetestexcept(FE_ALL_EXCEPT);			\
	fesetround(FE_TONEAREST);					\
	result(#fn, (double)_x, modes[mode].name, _r, _ex, want,	\
	    wantex, any);						\
} while (0)

ATF_TC(fractions);
ATF_TC_HEAD(fractions, tc)
{
	atf_tc_set_md_var(tc, "descr", "lrint and llrint round quarters as "
	    "the mode says, and tell of them");
}
ATF_TC_BODY(fractions, tc)
{
	static const long long ints[] = { 0, 1, 2, 3, 4, 5, 1000, 1001,
	    0x1ffffe, 0x1fffff, -1, -2, -3, -4, -5, -1000, -1001, -0x1fffff };
	size_t i, m;
	int q;

	for (i = 0; i < __arraycount(ints); i++)
		for (q = 0; q < 4; q++)
			for (m = 0; m < __arraycount(modes); m++) {
				const double x = ints[i] + q / 4.0;
				const long long w =
				    expect(ints[i], q, modes[m].m);
				const int e = q ? FE_INEXACT : 0;

				TRY(lrintf, float, x, m, w, e, false);
				TRY(lrint, double, x, m, w, e, false);
				TRY(lrintl, long double, x, m, w, e, false);
				TRY(llrintf, float, x, m, w, e, false);
				TRY(llrint, double, x, m, w, e, false);
				TRY(llrintl, long double, x, m, w, e, false);
			}
	ATF_CHECK_EQ_MSG(bad, 0, "%d wrong; see output", bad);
}

ATF_TC(range);
ATF_TC_HEAD(range, tc)
{
	atf_tc_set_md_var(tc, "descr", "What does not fit raises \"invalid\" "
	    "only; the largest that fits does not");
}
ATF_TC_BODY(range, tc)
{
	static const double out[] = { 0x1p63, 0x1p64, -0x1.0000000000001p63,
	    0x1p1000, -0x1p1000, INFINITY, -INFINITY, NAN };
	size_t i, m;

	for (m = 0; m < __arraycount(modes); m++) {
		for (i = 0; i < __arraycount(out); i++) {
			TRY(llrint, double, out[i], m, 0, FE_INVALID, true);
			TRY(llrintl, long double, out[i], m, 0, FE_INVALID,
			    true);
			TRY(lrint, double, out[i], m, 0, FE_INVALID, true);
			TRY(llround, double, out[i], m, 0, FE_INVALID, true);
			TRY(lround, double, out[i], m, 0, FE_INVALID, true);
			if (i == 2)	/* a float would be -2^63 */
				continue;
			TRY(llrintf, float, out[i], m, 0,
			    FE_INVALID, true);
			TRY(lrintf, float, out[i], m, 0,
			    FE_INVALID, true);
		}
		TRY(llrint, double, -0x1p63, m, LLONG_MIN, 0, false);
		TRY(llrintf, float, -0x1p63, m, LLONG_MIN, 0, false);
		TRY(llround, double, -0x1p63, m, LLONG_MIN, 0, false);
		TRY(llrint, double, 0x1.fffffffffffffp62, m,
		    0x7ffffffffffffc00LL, 0, false);
		TRY(llround, double, 0x1.fffffffffffffp62, m,
		    0x7ffffffffffffc00LL, 0, false);
#if LONG_MAX == INT32_MAX
		const long long up = expect(0x7fffffffLL, 1, modes[m].m);
		const long long half = expect(0x7fffffffLL, 2, modes[m].m);
		const long long low = expect(-0x80000001LL, 3, modes[m].m);

		TRY(lrint, double, 0x7fffffff.4p0, m, up,
		    up > INT32_MAX ? FE_INVALID : FE_INEXACT, up > INT32_MAX);
		TRY(lrint, double, 0x7fffffff.8p0, m, half,
		    half > INT32_MAX ? FE_INVALID : FE_INEXACT,
		    half > INT32_MAX);
		TRY(lrint, double, -0x80000000.4p0, m, low,
		    low < INT32_MIN ? FE_INVALID : FE_INEXACT,
		    low < INT32_MIN);
#endif
	}
	ATF_CHECK_EQ_MSG(bad, 0, "%d wrong; see output", bad);
}

ATF_TC(away);
ATF_TC_HEAD(away, tc)
{
	atf_tc_set_md_var(tc, "descr", "round and lround take halves away "
	    "from zero in every rounding mode");
}
ATF_TC_BODY(away, tc)
{
	static const struct {
		double	x;
		long	r;
	} t[] = {
		{ 0.0, 0 }, { 0.25, 0 }, { 0x1.fffffffffffffp-2, 0 },
		{ 0.5, 1 }, { 0.75, 1 }, { 1.0, 1 }, { 1.5, 2 },
		{ 0x1.7ffffffffffffp0, 1 }, { 2.5, 3 }, { 3.5, 4 },
		{ 0x1.fffffffffffffp0, 2 }, { 1023.5, 1024 },
		{ 0x1p-1074, 0 },
		{ 1000000.5, 1000001 }, { 2147483646.5, 2147483647 },
	};
	size_t i, m;
	int s;

	for (m = 0; m < __arraycount(modes); m++)
		for (i = 0; i < __arraycount(t); i++)
			for (s = -1; s <= 1; s += 2) {
				volatile double x = copysign(t[i].x, s), r;

				fesetround(modes[m].m);
				feclearexcept(FE_ALL_EXCEPT);
				r = round(x);
				const int e = fetestexcept(IEEE_FLAGS);
				fesetround(FE_TONEAREST);
				if (r != s * (double)t[i].r || e != 0 ||
				    (signbit(r) != 0) != (s < 0)) {
					bad++;
					printf("round(%a) %s: %a, exceptions "
					    "%#x\n", x, modes[m].name, r, e);
				}
				TRY(lround, double, x, m, s * t[i].r, 0,
				    false);
				TRY(llround, double, x, m,
				    s * (long long)t[i].r, 0, false);
			}
	ATF_CHECK_EQ_MSG(bad, 0, "%d wrong; see output", bad);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fractions);
	ATF_TP_ADD_TC(tp, range);
	ATF_TP_ADD_TC(tp, away);
	return atf_no_error();
}
