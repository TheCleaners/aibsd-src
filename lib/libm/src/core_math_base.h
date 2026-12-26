/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The names that sin, cos and sincos have where they serve processors
 * without fused multiply-add only (arch/x86_64/core_math_classic.c).
 */

#ifndef _LIBM_CORE_MATH_BASE_H_
#define _LIBM_CORE_MATH_BASE_H_

#include <sys/cdefs.h>

double	__cm_cos_base(double) __dso_hidden;
double	__cm_sin_base(double) __dso_hidden;
void	__cm_sincos_base(double, double *, double *) __dso_hidden;

#endif /* _LIBM_CORE_MATH_BASE_H_ */
