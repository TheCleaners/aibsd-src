/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * CMPLX, CMPLXF, CMPLXL (C11/C23 7.3.9.3): the result has exactly the
 * given real and imaginary parts, even for infinities, NaNs and signed
 * zeros, where x + I*y does not; and the macros are usable in a static
 * initializer when their arguments are constant.
 */

#include <atf-c.h>
#include <complex.h>
#include <math.h>

static double complex sd = CMPLX(1.5, -2.5);
static float complex sf = CMPLXF(0.5f, 4.0f);
static long double complex sl = CMPLXL(3.0L, -0.0L);

ATF_TC_WITHOUT_HEAD(types);
ATF_TC_BODY(types, tc)
{
	ATF_CHECK(_Generic(CMPLX(1, 2), double complex: 1, default: 0));
	ATF_CHECK(_Generic(CMPLXF(1, 2), float complex: 1, default: 0));
	ATF_CHECK(_Generic(CMPLXL(1, 2), long double complex: 1,
	    default: 0));
}

ATF_TC_WITHOUT_HEAD(special);
ATF_TC_BODY(special, tc)
{
	volatile double inf = INFINITY, nan = NAN, nz = -0.0;
	double complex z;
	float complex zf;
	long double complex zl;

	z = CMPLX(inf, nan);
	ATF_CHECK_MSG(isinf(creal(z)) && creal(z) > 0, "real %g", creal(z));
	ATF_CHECK(isnan(cimag(z)));

	z = CMPLX(nan, -inf);
	ATF_CHECK(isnan(creal(z)));
	ATF_CHECK(isinf(cimag(z)) && cimag(z) < 0);

	z = CMPLX(nz, nz);
	ATF_CHECK(creal(z) == 0 && signbit(creal(z)));
	ATF_CHECK(cimag(z) == 0 && signbit(cimag(z)));

	z = CMPLX(1.0, nz);
	ATF_CHECK(creal(z) == 1.0 && signbit(cimag(z)));

	zf = CMPLXF((float)inf, (float)nan);
	ATF_CHECK(isinf(crealf(zf)) && isnan(cimagf(zf)));
	zf = CMPLXF(2.0f, (float)nz);
	ATF_CHECK(crealf(zf) == 2.0f && signbit(cimagf(zf)));

	zl = CMPLXL((long double)inf, (long double)nan);
	ATF_CHECK(isinf(creall(zl)) && isnan(cimagl(zl)));
	zl = CMPLXL(2.0L, (long double)nz);
	ATF_CHECK(creall(zl) == 2.0L && signbit(cimagl(zl)));
}

ATF_TC_WITHOUT_HEAD(static_init);
ATF_TC_BODY(static_init, tc)
{
	ATF_CHECK(creal(sd) == 1.5 && cimag(sd) == -2.5);
	ATF_CHECK(crealf(sf) == 0.5f && cimagf(sf) == 4.0f);
	ATF_CHECK(creall(sl) == 3.0L && cimagl(sl) == 0 &&
	    signbit(cimagl(sl)));
}

ATF_TC_WITHOUT_HEAD(conversion);
ATF_TC_BODY(conversion, tc)
{
	/* Arguments are converted to the part type, as if by assignment. */
	double complex z = CMPLX(3, 1.0f / 3.0f);
	float complex zf = CMPLXF(1.0 / 3.0, 7);

	ATF_CHECK(creal(z) == 3.0);
	ATF_CHECK(cimag(z) == (double)(1.0f / 3.0f));
	ATF_CHECK(crealf(zf) == (float)(1.0 / 3.0));
	ATF_CHECK(cimagf(zf) == 7.0f);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, types);
	ATF_TP_ADD_TC(tp, special);
	ATF_TP_ADD_TC(tp, static_init);
	ATF_TP_ADD_TC(tp, conversion);

	return atf_no_error();
}
