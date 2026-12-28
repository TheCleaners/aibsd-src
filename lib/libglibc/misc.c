/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/* What is only a little different, or a macro here. */

#include "glibc.h"

#include <fenv.h>
#include <math.h>
#include <string.h>

#define	CLASS(name, type, expr)						\
	GLIBC(int, name, (type x)) { return expr; }

CLASS(__isnan, double, isnan(x) != 0)
CLASS(__isnanf, float, isnan(x) != 0)
CLASS(__isnanl, long double, isnan(x) != 0)
CLASS(__isinf, double, isinf(x) ? (x > 0 ? 1 : -1) : 0)
CLASS(__isinff, float, isinf(x) ? (x > 0 ? 1 : -1) : 0)
CLASS(__isinfl, long double, isinf(x) ? (x > 0 ? 1 : -1) : 0)
CLASS(__finite, double, isfinite(x) != 0)
CLASS(__finitef, float, isfinite(x) != 0)
CLASS(__signbit, double, signbit(x) != 0)
CLASS(__signbitf, float, signbit(x) != 0)
GLIBC_ALIAS(isnan, __isnan);
GLIBC_ALIAS(isinf, __isinf);

/* <math.h>'s numbers for fpclassify() are not ours. */
static int
class(int c)
{

	switch (c) {
	case FP_NAN:
		return 0;
	case FP_INFINITE:
		return 1;
	case FP_ZERO:
		return 2;
	case FP_SUBNORMAL:
		return 3;
	default:
		return 4;
	}
}
CLASS(__fpclassify, double, class(fpclassify(x)))
CLASS(__fpclassifyf, float, class(fpclassify(x)))

/* A fenv_t is as the CPU stores it, but FE_DFL_ENV is -1. */
__CTASSERT(sizeof(fenv_t) == 32);

static const fenv_t *
env(const fenv_t *p)
{

	return p == (const fenv_t *)-1 ? FE_DFL_ENV : p;
}

GLIBC(int, fesetenv, (const fenv_t *p))
{

	return fesetenv(env(p));
}

GLIBC(int, feupdateenv, (const fenv_t *p))
{

	return feupdateenv(env(p));
}

/* The one that leaves its argument alone. */
GLIBC(char *, basename, (const char *path))
{
	const char *p = strrchr(path, '/');

	return __UNCONST(p != NULL ? p + 1 : path);
}

GLIBC(void *, rawmemchr, (const void *p, int c))
{
	const unsigned char *s = p;

	while (*s != (unsigned char)c)
		s++;
	return __UNCONST(s);
}
GLIBC_ALIAS(__rawmemchr, rawmemchr);
