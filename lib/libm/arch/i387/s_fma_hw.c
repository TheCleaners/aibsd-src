/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * i386: fma(3) on processors with fused multiply-add (libm_dispatch.c);
 * built with -mfma -mfpmath=sse, so this is one VFMADD instruction.
 */

double	__fma_fma(double, double, double);

double
__fma_fma(double x, double y, double z)
{

	return __builtin_fma(x, y, z);
}
