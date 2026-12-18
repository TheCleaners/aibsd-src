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
 * The <math.h> constants (POSIX.1-2024): correctly rounded in double and
 * long double, of those types, and free of excess precision where
 * FLT_EVAL_METHOD is 2.  The expected values are hexadecimal: binary64
 * for the double constants, binary128 for the long double ones (the
 * compiler rounds them to the port's long double format).
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <atf-c.h>
#include <math.h>

#define	C(n, hd, hl)							\
	do {								\
		ATF_CHECK_MSG(M_##n == hd, "M_" #n " is %a", M_##n);	\
		ATF_CHECK_MSG(M_##n##l == hl, "M_" #n "l is %La",	\
		    M_##n##l);						\
		ATF_CHECK_MSG(_Generic(M_##n, double: 1, default: 0),	\
		    "M_" #n " is not a double");			\
		ATF_CHECK_MSG(_Generic(M_##n##l, long double: 1,	\
		    default: 0), "M_" #n "l is not a long double");	\
		ATF_CHECK_MSG((double)M_##n##l == M_##n,		\
		    "M_" #n "l does not round to M_" #n);		\
	} while (0)

ATF_TC(values);
ATF_TC_HEAD(values, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "M_* and M_*l are correctly rounded and of their types");
}
ATF_TC_BODY(values, tc)
{

	C(E, 0x1.5bf0a8b145769p+1, 0x1.5bf0a8b1457695355fb8ac404e7ap+1L);
	C(EGAMMA, 0x1.2788cfc6fb619p-1, 0x1.2788cfc6fb618f49a37c7f0202a6p-1L);
	C(LOG2E, 0x1.71547652b82fep+0, 0x1.71547652b82fe1777d0ffda0d23ap+0L);
	C(LOG10E, 0x1.bcb7b1526e50ep-2, 0x1.bcb7b1526e50e32a6ab7555f5a68p-2L);
	C(LN2, 0x1.62e42fefa39efp-1, 0x1.62e42fefa39ef35793c7673007e6p-1L);
	C(LN10, 0x1.26bb1bbb55516p+1, 0x1.26bb1bbb5551582dd4adac5705a6p+1L);
	C(PHI, 0x1.9e3779b97f4a8p+0, 0x1.9e3779b97f4a7c15f39cc0605ceep+0L);
	C(PI, 0x1.921fb54442d18p+1, 0x1.921fb54442d18469898cc51701b8p+1L);
	C(PI_2, 0x1.921fb54442d18p+0, 0x1.921fb54442d18469898cc51701b8p+0L);
	C(PI_4, 0x1.921fb54442d18p-1, 0x1.921fb54442d18469898cc51701b8p-1L);
	C(1_PI, 0x1.45f306dc9c883p-2, 0x1.45f306dc9c882a53f84eafa3ea6ap-2L);
	C(1_SQRTPI, 0x1.20dd750429b6dp-1, 0x1.20dd750429b6d11ae3a914fed7fep-1L);
	C(2_PI, 0x1.45f306dc9c883p-1, 0x1.45f306dc9c882a53f84eafa3ea6ap-1L);
	C(2_SQRTPI, 0x1.20dd750429b6dp+0, 0x1.20dd750429b6d11ae3a914fed7fep+0L);
	C(SQRT2, 0x1.6a09e667f3bcdp+0, 0x1.6a09e667f3bcc908b2fb1366ea95p+0L);
	C(SQRT3, 0x1.bb67ae8584caap+0, 0x1.bb67ae8584caa73b25742d7078b8p+0L);
	C(SQRT1_2, 0x1.6a09e667f3bcdp-1, 0x1.6a09e667f3bcc908b2fb1366ea95p-1L);
	C(SQRT1_3, 0x1.279a74590331cp-1, 0x1.279a74590331c4d218f81e4afb25p-1L);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, values);
	return atf_no_error();
}
