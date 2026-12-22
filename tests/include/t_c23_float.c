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
 * C23 additions to <float.h> and <stdarg.h>: the header version macros
 * (7.7p2, 7.16p2), FLT/DBL/LDBL_IS_IEC_60559 (5.3.5.3.3p24), and the
 * largest normalized numbers, infinity and NaNs of <float.h>.
 */

#include <atf-c.h>
#include <float.h>
#include <math.h>
#include <stdarg.h>

/* Every port has IEC 60559 float and double; long double is binary64,
   the x87/m68k extended format or binary128 - an IEC 60559 format on
   all of them.  VAX has none. */
#if defined(__vax__)
#define	WANT_IEC	0
#else
#define	WANT_IEC	1
#endif

ATF_TC(version_macros);
ATF_TC_HEAD(version_macros, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "<float.h> and <stdarg.h> define their C23 version macros");
}
ATF_TC_BODY(version_macros, tc)
{
#if (__STDC_VERSION__ - 0) < 202311L
	atf_tc_skip("the compiler does not claim C23");
#else
#ifdef __STDC_VERSION_FLOAT_H__
	ATF_CHECK_EQ(__STDC_VERSION_FLOAT_H__, 202311L);
#else
	atf_tc_fail_nonfatal("__STDC_VERSION_FLOAT_H__ not defined");
#endif
#ifdef __STDC_VERSION_STDARG_H__
	ATF_CHECK_EQ(__STDC_VERSION_STDARG_H__, 202311L);
#else
	atf_tc_fail_nonfatal("__STDC_VERSION_STDARG_H__ not defined");
#endif
#endif
}

ATF_TC(is_iec_60559);
ATF_TC_HEAD(is_iec_60559, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "FLT/DBL/LDBL_IS_IEC_60559 describe the formats");
}
ATF_TC_BODY(is_iec_60559, tc)
{
#if (__STDC_VERSION__ - 0) < 202311L
	atf_tc_skip("the compiler does not claim C23");
#else
#if defined(FLT_IS_IEC_60559) && defined(DBL_IS_IEC_60559) && \
    defined(LDBL_IS_IEC_60559)
	/* Usable in #if, as integer constant expressions. */
#if FLT_IS_IEC_60559 != WANT_IEC || DBL_IS_IEC_60559 != WANT_IEC
	atf_tc_fail_nonfatal("FLT %d DBL %d, want %d", FLT_IS_IEC_60559,
	    DBL_IS_IEC_60559, WANT_IEC);
#endif
	ATF_CHECK_EQ(LDBL_IS_IEC_60559, WANT_IEC);
#else
	atf_tc_fail("FLT/DBL/LDBL_IS_IEC_60559 not all defined");
#endif
#endif
}

ATF_TC(values);
ATF_TC_HEAD(values, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the C23 values of <float.h>: *_NORM_MAX, *_SNAN, INFINITY, NAN");
}
ATF_TC_BODY(values, tc)
{
#if (__STDC_VERSION__ - 0) < 202311L
	atf_tc_skip("the compiler does not claim C23");
#elif !WANT_IEC
	atf_tc_skip("no IEC 60559 formats");
#else
	/* constant expressions of the right types */
	static const float fs = FLT_SNAN, finf = INFINITY, fnan = NAN;
	static const double ds = DBL_SNAN;
	static const long double ls = LDBL_SNAN;

	static_assert(_Generic(FLT_NORM_MAX, float: 1, default: 0));
	static_assert(_Generic(DBL_NORM_MAX, double: 1, default: 0));
	static_assert(_Generic(LDBL_NORM_MAX, long double: 1, default: 0));
	static_assert(_Generic(FLT_SNAN, float: 1, default: 0));
	static_assert(_Generic(DBL_SNAN, double: 1, default: 0));
	static_assert(_Generic(LDBL_SNAN, long double: 1, default: 0));
	static_assert(_Generic(INFINITY, float: 1, default: 0));
	static_assert(_Generic(NAN, float: 1, default: 0));

	ATF_CHECK(FLT_NORM_MAX == FLT_MAX);
	ATF_CHECK(DBL_NORM_MAX == DBL_MAX);
	ATF_CHECK(LDBL_NORM_MAX <= LDBL_MAX && LDBL_NORM_MAX >= DBL_MAX);
	ATF_CHECK(finf > FLT_MAX);
	ATF_CHECK(fnan != fnan);
	ATF_CHECK(!issignaling(fnan));
	ATF_CHECK(issignaling(fs));
	ATF_CHECK(issignaling(ds));
	ATF_CHECK(issignaling(ls));
#endif
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, version_macros);
	ATF_TP_ADD_TC(tp, is_iec_60559);
	ATF_TP_ADD_TC(tp, values);
	return atf_no_error();
}
