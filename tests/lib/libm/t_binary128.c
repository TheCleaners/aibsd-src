/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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

/*
 * binary128 arithmetic done in software (long double on aarch64 and
 * riscv64, __float128 on x86_64): results in every rounding mode and
 * the IEEE flags, as hardware arithmetic gives them.
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <stdint.h>
#include <string.h>

#if LDBL_MANT_DIG == 113
typedef long double q_t;
#define	HAVE_Q	1
#elif defined(__x86_64__)
typedef __float128 q_t;
#define	HAVE_Q	1
#endif

#define	EXC	(FE_DIVBYZERO | FE_INEXACT | FE_INVALID | FE_OVERFLOW | \
		 FE_UNDERFLOW)

#ifdef HAVE_Q
static const int modes[] = { FE_TONEAREST, FE_TOWARDZERO, FE_DOWNWARD,
    FE_UPWARD };
static const char *const mname[] = { "nearest", "towardzero", "downward",
    "upward" };

/* Bits as (high, low) 64-bit halves; both ports are little-endian. */
static q_t
mk(uint64_t hi, uint64_t lo)
{
	uint64_t w[2] = { lo, hi };
	q_t x;

	memcpy(&x, w, sizeof(x));
	return x;
}

static void
bits(q_t x, uint64_t *hi, uint64_t *lo)
{
	uint64_t w[2];

	memcpy(w, &x, sizeof(w));
	*lo = w[0];
	*hi = w[1];
}

#define	CHECKQ(what, m, got, ehi, elo, eflags) do {			\
	uint64_t h_, l_;						\
	int f_ = fetestexcept(EXC);					\
	bits(got, &h_, &l_);						\
	ATF_CHECK_MSG(h_ == (ehi) && l_ == (elo) && f_ == (eflags),	\
	    "%s %s: got %016jx%016jx flags %#x, want %016jx%016jx "	\
	    "flags %#x", what, mname[m], (uintmax_t)h_, (uintmax_t)l_,	\
	    f_, (uintmax_t)(ehi), (uintmax_t)(elo), (eflags));		\
} while (0)

#define	SET(m)	do {							\
	ATF_REQUIRE(fesetround(modes[m]) == 0);				\
	feclearexcept(EXC);						\
} while (0)

#define	ONE	0x3fff000000000000ULL
#define	MAXHI	0x7ffeffffffffffffULL
#define	INFHI	0x7fff000000000000ULL
#endif

ATF_TC(arith_modes);
ATF_TC_HEAD(arith_modes, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "binary128 +, -, *, / round in the current mode and raise inexact");
}
ATF_TC_BODY(arith_modes, tc)
{
#ifndef HAVE_Q
	atf_tc_skip("no software binary128 type");
#else
	volatile q_t one = mk(ONE, 0), three = mk(0x4000800000000000ULL, 0);
	volatile q_t e = mk(ONE, 1);		/* 1 + 2^-112 */
	volatile q_t t = mk(0x3f8f000000000000ULL, 0);	/* 2^-112 */
	volatile q_t r;
	/* 1/3: 0x3ffd5555...5 rounded down, ...55 + 1 up. */
	static const uint64_t third_lo[] = { 0x5555555555555555ULL,
	    0x5555555555555555ULL, 0x5555555555555555ULL,
	    0x5555555555555556ULL };
	/* (1 + 2^-112)^2 = 1 + 2^-111 + 2^-224 */
	static const uint64_t sq_lo[] = { 2, 2, 2, 3 };
	/* 1 - 2^-112/4: nearest/upward 1, else the predecessor of 1 */
	static const uint64_t sub_hi[] = { ONE, 0x3ffeffffffffffffULL,
	    0x3ffeffffffffffffULL, ONE };
	static const uint64_t sub_lo[] = { 0, ~0ULL, ~0ULL, 0 };
	size_t m;

	for (m = 0; m < __arraycount(modes); m++) {
		SET(m);
		r = one / three;
		CHECKQ("1/3", m, r, 0x3ffd555555555555ULL, third_lo[m],
		    FE_INEXACT);
		SET(m);
		r = e * e;
		CHECKQ("(1+2^-112)^2", m, r, ONE, sq_lo[m], FE_INEXACT);
		SET(m);
		r = one - t * 0.25;
		CHECKQ("1-2^-114", m, r, sub_hi[m], sub_lo[m], FE_INEXACT);
		SET(m);
		r = one + t;
		CHECKQ("1+2^-112", m, r, ONE, 1, 0);
	}
	fesetround(FE_TONEAREST);
#ifdef __x86_64__
	{
		/* SSE's mode alone (MXCSR) governs __float128 too. */
		unsigned csr = __builtin_ia32_stmxcsr();

		feclearexcept(EXC);
		__builtin_ia32_ldmxcsr((csr & ~0x6000U) | 0x4000U);
		r = one / three;
		/* back to the old mode, keeping the flags just raised */
		__builtin_ia32_ldmxcsr((__builtin_ia32_stmxcsr() & ~0x6000U) |
		    (csr & 0x6000U));
		CHECKQ("1/3 MXCSR upward", 3, r, 0x3ffd555555555555ULL,
		    third_lo[3], FE_INEXACT);
	}
#endif
#endif
}

ATF_TC(arith_exceptions);
ATF_TC_HEAD(arith_exceptions, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "binary128 overflow, underflow, invalid and divide-by-zero");
}
ATF_TC_BODY(arith_exceptions, tc)
{
#ifndef HAVE_Q
	atf_tc_skip("no software binary128 type");
#else
	volatile q_t max = mk(MAXHI, ~0ULL), two = mk(0x4000000000000000ULL, 0);
	volatile q_t half = mk(0x3ffe000000000000ULL, 0);
	volatile q_t minn = mk(0x0001000000000000ULL, 1);  /* 2^-16382 (1+2^-112) */
	volatile q_t zero = 0, one = mk(ONE, 0), inf = mk(INFHI, 0), nan, r;
	/* max * 2: to infinity or to max */
	static const uint64_t ovf_hi[] = { INFHI, MAXHI, MAXHI, INFHI };
	static const uint64_t ovf_lo[] = { 0, ~0ULL, ~0ULL, 0 };
	/* (2^-16382 (1+2^-112)) / 2: a subnormal ending in a half */
	static const uint64_t unf_lo[] = { 0, 0, 0, 1 };
	size_t m;
	uint64_t h, l;

	for (m = 0; m < __arraycount(modes); m++) {
		SET(m);
		r = max * two;
		CHECKQ("max*2", m, r, ovf_hi[m], ovf_lo[m],
		    FE_OVERFLOW | FE_INEXACT);
		SET(m);
		r = minn * half;
		CHECKQ("min*0.5", m, r, 0x0000800000000000ULL, unf_lo[m],
		    FE_UNDERFLOW | FE_INEXACT);
	}
	fesetround(FE_TONEAREST);

	feclearexcept(EXC);
	r = inf - inf;
	bits(r, &h, &l);
	ATF_CHECK_MSG((h & 0x7fff800000000000ULL) == 0x7fff800000000000ULL &&
	    fetestexcept(EXC) == FE_INVALID, "inf-inf: %016jx%016jx flags %#x",
	    (uintmax_t)h, (uintmax_t)l, fetestexcept(EXC));
	feclearexcept(EXC);
	r = one / zero;
	CHECKQ("1/0", 0, r, INFHI, 0, FE_DIVBYZERO);
	/* < signals on a NaN operand, == stays quiet */
	nan = inf - inf;
	feclearexcept(EXC);
	ATF_CHECK_MSG(!(zero < nan) && fetestexcept(EXC) == FE_INVALID,
	    "0 < NaN: flags %#x", fetestexcept(EXC));
	feclearexcept(EXC);
	ATF_CHECK_MSG(!(zero == nan) && fetestexcept(EXC) == 0,
	    "0 == NaN: flags %#x", fetestexcept(EXC));
#endif
}

ATF_TC(conversions);
ATF_TC_HEAD(conversions, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "binary128 conversions round in the current mode");
}
ATF_TC_BODY(conversions, tc)
{
#ifndef HAVE_Q
	atf_tc_skip("no software binary128 type");
#else
	volatile q_t x = mk(ONE, 1ULL << 50), big = mk(0x4080000000000000ULL, 0);
	volatile unsigned __int128 u = ((unsigned __int128)1 << 115) | 1;
	volatile long long ll = (1LL << 62) + 1;
	volatile double d;
	volatile q_t r;
	volatile int i;
	/* 1 + 2^-62 as double: 1, or its successor upward */
	static const double dw[] = { 1, 1, 1, 0x1.0000000000001p0 };
	/* 2^115 + 1: the lowest bit kept is 2^3 */
	static const uint64_t uw_lo[] = { 0, 0, 0, 1 };
	size_t m;

	for (m = 0; m < __arraycount(modes); m++) {
		SET(m);
		d = (double)x;
		ATF_CHECK_MSG(d == dw[m] && fetestexcept(EXC) == FE_INEXACT,
		    "(double)(1+2^-62) %s: %a flags %#x", mname[m], d,
		    fetestexcept(EXC));
		SET(m);
		r = (q_t)u;
		CHECKQ("(q)(2^115+1)", m, r, 0x4072000000000000ULL, uw_lo[m],
		    FE_INEXACT);
		SET(m);
		r = (q_t)ll;
		CHECKQ("(q)(2^62+1)", m, r, 0x403d000000000000ULL,
		    1ULL << 50, 0);
	}
	fesetround(FE_TONEAREST);

	/* 2^129 does not fit an int */
	feclearexcept(EXC);
	i = (int)big;
	(void)i;
	ATF_CHECK_MSG(fetestexcept(FE_INVALID), "(int)2^129: no invalid");
#if defined(__x86_64__) && (defined(__BFLT16_MANT_DIG__) || defined(__clang__))
	{
		/* Just below 2^-126, rounds up to the smallest normal:
		 * not tiny after rounding, so no underflow. */
		volatile q_t s = mk(0x3f80fffffff00000ULL, 0);
		__bf16 b;
		uint16_t bb;

		feclearexcept(EXC);
		b = (__bf16)s;
		memcpy(&bb, &b, 2);
		ATF_CHECK_MSG(bb == 0x0080 && fetestexcept(EXC) == FE_INEXACT,
		    "(__bf16)(2^-126 - ...): %#x flags %#x", bb,
		    fetestexcept(EXC));
	}
#endif
#endif
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, arith_modes);
	ATF_TP_ADD_TC(tp, arith_exceptions);
	ATF_TP_ADD_TC(tp, conversions);

	return atf_no_error();
}
