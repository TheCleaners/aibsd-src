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
 * Conversions of half precision, bfloat16 and _BitInt values.  Few
 * processors have instructions for all of these, so the compiler calls
 * functions of its run-time library.  Where the library lacks one, this
 * does not link; where one rounds twice, the values here show it.
 */

#include <atf-c.h>
#include <float.h>
#include <math.h>
#include <stdint.h>

/* Convert at run time, through a variable the compiler cannot see into. */
#define	CONVERT(to, from, value) __extension__ ({			\
	volatile from from_ = (value);					\
	volatile to to_ = (to)from_;					\
	to_;								\
})
#define	CHECK(to, from, value, want)					\
	ATF_CHECK_MSG(CONVERT(to, from, value) == (want),		\
	    #from " " #value " to " #to " is not " #want)

/*
 * 32-bit x86 has _Float16 and __bf16 only with SSE2, and 32-bit arm has
 * only a storage type, __fp16.
 */
#if defined(__FLT16_MANT_DIG__) && !defined(__arm__) && \
    (!defined(__i386__) || defined(__SSE2__))
#define	SMALL_FLOAT
#define	HALF	_Float16
#elif defined(__ARM_FP16_FORMAT_IEEE)
#define	HALF	__fp16
#endif

ATF_TC_WITHOUT_HEAD(half);
ATF_TC_BODY(half, tc)
{
#ifdef HALF
	CHECK(HALF, float, 1.5F, 1.5F);
	CHECK(HALF, float, 65504.0F, 65504.0F);
	CHECK(HALF, float, 65519.0F, 65504.0F);
	CHECK(HALF, float, 65520.0F, INFINITY);
	CHECK(HALF, float, 0x1p-24F, 0x1p-24F);
	CHECK(HALF, float, 0x1p-25F, 0.0F);
	CHECK(HALF, float, 0x1.8p-25F, 0x1p-24F);
	CHECK(HALF, float, 0x1.002p0F, 1.0F);
	CHECK(HALF, float, 0x1.006p0F, 0x1.008p0F);
	/* Rounded to float on the way, this would become 1. */
	CHECK(HALF, double, 0x1.0020000001p0, 0x1.004p0F);
	CHECK(HALF, double, -0x1.0020000001p0, -0x1.004p0F);
	CHECK(float, HALF, 0x1.ff8p-15F, 0x1.ff8p-15F);
	CHECK(double, HALF, 0x1p-24F, 0x1p-24);
	ATF_CHECK(isnan(CONVERT(HALF, float, NAN)));
	ATF_CHECK(isnan(CONVERT(HALF, double, (double)NAN)));
#ifdef SMALL_FLOAT
	CHECK(HALF, long double, 0x1.0020000001p0L, 0x1.004p0F);
	CHECK(long double, HALF, 0x1p-24F, 0x1p-24L);
#endif
	CHECK(HALF, int64_t, 2049, 2048.0F);
	CHECK(HALF, int64_t, 2051, 2052.0F);
	CHECK(HALF, uint64_t, UINT64_MAX, INFINITY);
	CHECK(int64_t, HALF, -2048.0F, -2048);
	CHECK(uint64_t, HALF, 65504.0F, 65504);
#ifdef __SIZEOF_INT128__
	CHECK(HALF, __int128, 2051, 2052.0F);
	CHECK(__int128, HALF, -65504.0F, -65504);
#endif
#else
	atf_tc_skip("no half precision type");
#endif
}

ATF_TC_WITHOUT_HEAD(bfloat16);
ATF_TC_BODY(bfloat16, tc)
{
#if defined(__BFLT16_MANT_DIG__) && defined(SMALL_FLOAT)
	CHECK(__bf16, float, 1.5F, 1.5F);
	CHECK(__bf16, float, 0x1.01p0F, 1.0F);
	CHECK(__bf16, float, 0x1.03p0F, 0x1.04p0F);
	CHECK(__bf16, float, FLT_MAX, INFINITY);
	/* Rounded to float on the way, this would become 1. */
	CHECK(__bf16, double, 0x1.0100000001p0, 0x1.02p0F);
	CHECK(float, __bf16, 0x1.fep127F, 0x1.fep127F);
	CHECK(double, __bf16, 0x1.02p-126F, 0x1.02p-126);
	ATF_CHECK(isnan(CONVERT(__bf16, float, NAN)));
#else
	atf_tc_skip("no bfloat16 arithmetic");
#endif
}

ATF_TC_WITHOUT_HEAD(bitint);
ATF_TC_BODY(bitint, tc)
{
#if defined(__BITINT_MAXWIDTH__) && __BITINT_MAXWIDTH__ >= 200
	typedef _BitInt(200) big;
	typedef unsigned _BitInt(200) ubig;
	const big one = 1;

	CHECK(float, big, one << 100, 0x1p100F);
	CHECK(float, big, (one << 100) + (one << 76), 0x1p100F);
	CHECK(float, big, (one << 100) + (one << 76) + 1, 0x1.000002p100F);
	CHECK(double, big, one << 150, 0x1p150);
	CHECK(double, big, -(one << 150), -0x1p150);
	CHECK(double, big, (one << 150) + (one << 97), 0x1p150);
	CHECK(double, big, (one << 150) + (one << 97) + 1,
	    0x1.0000000000001p150);
	CHECK(double, ubig, ~(ubig)0, 0x1p200);
	CHECK(long double, big, one << 150, 0x1p150L);
	CHECK(big, float, 0x1.8p100F, 3 * (one << 99));
	CHECK(big, double, -0x1.8p150, -3 * (one << 149));
	CHECK(ubig, double, 0x1p199, (ubig)1 << 199);
	CHECK(big, long double, 0x1.8p150L, 3 * (one << 149));
#ifdef SMALL_FLOAT
	CHECK(_Float16, big, 2051, 2052.0F);
	CHECK(_Float16, big, one << 100, INFINITY);
	CHECK(big, _Float16, -65504.0F, -65504);
#endif
#else
	atf_tc_skip("no wide _BitInt");
#endif
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, half);
	ATF_TP_ADD_TC(tp, bfloat16);
	ATF_TP_ADD_TC(tp, bitint);
	return atf_no_error();
}
