/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * This file is compiled with -ffast-math, which lets a compiler assume that
 * there are neither infinities nor NaNs.  Who asks still wants an answer.
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

static double
frombits(uint64_t u)
{
	volatile uint64_t v = u;
	double d;

	u = v;
	memcpy(&d, &u, sizeof(d));
	return d;
}

static float
frombitsf(uint32_t u)
{
	volatile uint32_t v = u;
	float f;

	u = v;
	memcpy(&f, &u, sizeof(f));
	return f;
}

ATF_TC(classify);
ATF_TC_HEAD(classify, tc)
{
	atf_tc_set_md_var(tc, "descr", "Classification under -ffast-math");
}
ATF_TC_BODY(classify, tc)
{
	static const struct {
		uint64_t	d;
		uint32_t	f;
		int		class;
	} t[] = {
		{ 0x7ff8000000000000ULL, 0x7fc00000, FP_NAN },
		{ 0xfff0000000000001ULL, 0xff800001, FP_NAN },
		{ 0x7ff0000000000000ULL, 0x7f800000, FP_INFINITE },
		{ 0xfff0000000000000ULL, 0xff800000, FP_INFINITE },
		{ 0x7fefffffffffffffULL, 0x7f7fffff, FP_NORMAL },
		{ 0x8010000000000000ULL, 0x80800000, FP_NORMAL },
		{ 0x000fffffffffffffULL, 0x007fffff, FP_SUBNORMAL },
		{ 0x8000000000000001ULL, 0x80000001, FP_SUBNORMAL },
		{ 0x0000000000000000ULL, 0x00000000, FP_ZERO },
		{ 0x8000000000000000ULL, 0x80000000, FP_ZERO },
	};
	size_t i;

	for (i = 0; i < __arraycount(t); i++) {
		const double d = frombits(t[i].d);
		const float f = frombitsf(t[i].f);
		const int c = t[i].class;

#define	CHECK(x) do {							\
	ATF_CHECK_EQ_MSG(fpclassify(x), c, "%zu " #x, i);		\
	ATF_CHECK_EQ_MSG(isnan(x) != 0, c == FP_NAN, "%zu " #x, i);	\
	ATF_CHECK_EQ_MSG(isinf(x) != 0, c == FP_INFINITE, "%zu " #x, i); \
	ATF_CHECK_EQ_MSG(isfinite(x) != 0,				\
	    c != FP_NAN && c != FP_INFINITE, "%zu " #x, i);		\
	ATF_CHECK_EQ_MSG(isnormal(x) != 0, c == FP_NORMAL, "%zu " #x, i); \
	ATF_CHECK_EQ_MSG(signbit(x) != 0, (t[i].x >> (sizeof(x) * 8 - 1)) \
	    != 0, "%zu " #x, i);					\
} while (0)
		CHECK(d);
		CHECK(f);
#undef CHECK
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, classify);
	return atf_no_error();
}
