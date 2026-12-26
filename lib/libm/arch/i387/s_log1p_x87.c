/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * i386: log1p, the x87 instructions (s_log1p.S) with errno.
 * x86-64 has the same in arch/x86_64/core_math_classic.c.
 */

#include "namespace.h"

#include <errno.h>
#include <math.h>

double __log1p_x87(double) __dso_hidden;

__weak_alias(log1p, _log1p)
__weak_alias(logp1, _log1p)

double
log1p(double x)
{

	if (__predict_false(x <= -1))
		errno = x == -1 ? ERANGE : EDOM;
	return __log1p_x87(x);
}
