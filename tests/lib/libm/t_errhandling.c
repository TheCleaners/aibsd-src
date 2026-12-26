/*	$NetBSD: t_errhandling.c,v 1.3 2024/09/10 17:36:12 riastradh Exp $	*/

/*-
 * Copyright (c) 2024 The NetBSD Foundation, Inc.
 * All rights reserved.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#define	__TEST_FENV

#include <sys/cdefs.h>
__RCSID("$NetBSD: t_errhandling.c,v 1.3 2024/09/10 17:36:12 riastradh Exp $");

#include <atf-c.h>
#include <errno.h>
#include <fenv.h>
#include <math.h>

ATF_TC(log);
ATF_TC_HEAD(log, tc)
{
	atf_tc_set_md_var(tc, "descr", "log of invalid");
}
ATF_TC_BODY(log, tc)
{
	static const struct {
#ifdef __HAVE_FENV
		double x;
		int e;
#define	C(x, e)		{ x, e }
#else
		double x;
#define	C(x, e)		{ x }
#endif
	} cases[] = {
		C(0, FE_DIVBYZERO),
		C(-0., FE_DIVBYZERO),
		C(-1, FE_INVALID),
		C(-HUGE_VAL, FE_INVALID),
	};
	volatile double y;
#ifdef __HAVE_FENV
	int except;
#endif
	unsigned i;

	for (i = 0; i < __arraycount(cases); i++) {
		const volatile double x = cases[i].x;

#ifdef __HAVE_FENV
		feclearexcept(FE_ALL_EXCEPT);
#endif
		errno = 0;
		y = log(x);
		if (math_errhandling & MATH_ERREXCEPT) {
#ifdef __HAVE_FENV
			ATF_CHECK_MSG(((except = fetestexcept(FE_ALL_EXCEPT)) &
				cases[i].e) != 0,
			    "expected=0x%x actual=0x%x", cases[i].e, except);
#else
			atf_tc_fail_nonfatal("MATH_ERREXCEPT but no fenv.h");
#endif
		}
		if (math_errhandling & MATH_ERRNO)
			ATF_CHECK_EQ_MSG(errno, EDOM, "errno=%d", errno);
	}

	__USE(y);
}

/*
 * errno and the exceptions of the double functions at the edges.
 * math_errhandling promises less, but the manual pages do say errno.
 */
ATF_TC(edges);
ATF_TC_HEAD(edges, tc)
{
	atf_tc_set_md_var(tc, "descr", "results, errno and exceptions at "
	    "poles, overflow and outside the domain");
}
ATF_TC_BODY(edges, tc)
{
#ifndef __HAVE_FENV
	atf_tc_skip("no fenv.h");
#else
	static const struct {
		const char *name;
		double (*f1)(double);
		double (*f2)(double, double);
		double x, y, z;		/* z: the result, or NAN */
		int error, except;
	} t[] = {
#define	T1(f, x, z, e, x_)	{ #f, f, NULL, x, 0, z, e, x_ }
#define	T2(f, x, y, z, e, x_)	{ #f, NULL, f, x, y, z, e, x_ }
		T1(acos, 1.5, NAN, EDOM, FE_INVALID),
		T1(acos, HUGE_VAL, NAN, EDOM, FE_INVALID),
		T1(acos, 1, 0, 0, 0),
		T1(asin, -1.5, NAN, EDOM, FE_INVALID),
		T1(asin, -0., -0., 0, 0),
		T1(atan, HUGE_VAL, M_PI_2, 0, 0),
		T1(atan, -0., -0., 0, 0),
		T1(cosh, 1000, HUGE_VAL, ERANGE, FE_OVERFLOW),
		T1(cosh, -HUGE_VAL, HUGE_VAL, 0, 0),
		T1(exp, 1000, HUGE_VAL, ERANGE, FE_OVERFLOW),
		T1(exp, -1000, 0, ERANGE, FE_UNDERFLOW),
		T1(exp, -HUGE_VAL, 0, 0, 0),
		T1(exp, HUGE_VAL, HUGE_VAL, 0, 0),
		T1(expm1, -HUGE_VAL, -1, 0, 0),
		T1(expm1, -0., -0., 0, 0),
		T1(log, 0, -HUGE_VAL, ERANGE, FE_DIVBYZERO),
		T1(log, -0., -HUGE_VAL, ERANGE, FE_DIVBYZERO),
		T1(log, -1, NAN, EDOM, FE_INVALID),
		T1(log, -HUGE_VAL, NAN, EDOM, FE_INVALID),
		T1(log, 1, 0, 0, 0),
		T1(log, HUGE_VAL, HUGE_VAL, 0, 0),
		T1(log10, 0, -HUGE_VAL, ERANGE, FE_DIVBYZERO),
		T1(log10, -1, NAN, EDOM, FE_INVALID),
		T1(log10, 1000, 3, 0, 0),
		T1(log1p, -1, -HUGE_VAL, ERANGE, FE_DIVBYZERO),
		T1(log1p, -2, NAN, EDOM, FE_INVALID),
		T1(log1p, -0., -0., 0, 0),
		T1(log2, 0, -HUGE_VAL, ERANGE, FE_DIVBYZERO),
		T1(log2, -1, NAN, EDOM, FE_INVALID),
		T1(log2, 8, 3, 0, 0),
		T1(sinh, 1000, HUGE_VAL, ERANGE, FE_OVERFLOW),
		T1(sinh, -1000, -HUGE_VAL, ERANGE, FE_OVERFLOW),
		T1(sinh, -HUGE_VAL, -HUGE_VAL, 0, 0),
		T2(atan2, 0, 0, 0, 0, 0),
		T2(atan2, -0., 1, -0., 0, 0),
		T2(atan2, 0, -0., M_PI, 0, 0),
		T2(atan2, HUGE_VAL, -HUGE_VAL, 3 * M_PI_4, 0, 0),
		T2(pow, 0, 0, 1, 0, 0),
		T2(pow, NAN, 0, 1, 0, 0),
		T2(pow, 1, NAN, 1, 0, 0),
		T2(pow, -1, HUGE_VAL, 1, 0, 0),
		T2(pow, 0, -1, HUGE_VAL, ERANGE, FE_DIVBYZERO),
		T2(pow, -0., -3, -HUGE_VAL, ERANGE, FE_DIVBYZERO),
		T2(pow, -2, 0.5, NAN, EDOM, FE_INVALID),
		T2(pow, 10, 1000, HUGE_VAL, ERANGE, FE_OVERFLOW),
		T2(pow, -10, 1001, -HUGE_VAL, ERANGE, FE_OVERFLOW),
		T2(pow, 10, -1000, 0, ERANGE, FE_UNDERFLOW),
		T2(pow, 2, 10, 1024, 0, 0),
		T2(pow, 0, 3, 0, 0, 0),
	};
	const int all = FE_DIVBYZERO | FE_INVALID | FE_OVERFLOW |
	    FE_UNDERFLOW;

	for (size_t i = 0; i < __arraycount(t); i++) {
		const volatile double x = t[i].x, y = t[i].y;

		errno = 0;
		feclearexcept(FE_ALL_EXCEPT);
		const volatile double z = t[i].f1 ? t[i].f1(x) : t[i].f2(x, y);
		const int except = fetestexcept(all), error = errno;

		if (isnan(t[i].z)) {
			ATF_CHECK_MSG(isnan(z), "%s(%g, %g) = %g",
			    t[i].name, x, y, z);
		} else {
			ATF_CHECK_MSG(z == t[i].z &&
			    !signbit(z) == !signbit(t[i].z),
			    "%s(%g, %g) = %a, not %a", t[i].name, x, y, z,
			    t[i].z);
		}
		ATF_CHECK_MSG(error == t[i].error, "%s(%g, %g): errno %d, "
		    "not %d", t[i].name, x, y, error, t[i].error);
		ATF_CHECK_MSG(except == t[i].except, "%s(%g, %g): exceptions "
		    "%#x, not %#x", t[i].name, x, y, except, t[i].except);
	}
#endif
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, log);
	ATF_TP_ADD_TC(tp, edges);

	return atf_no_error();
}
