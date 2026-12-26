/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * CORE-MATH's lgamma stores the sign in the global signgam.  Included
 * before its source, this gives the function a second argument that says
 * where the sign goes, for lgamma_r(3) and all that is made of it.
 */

#ifndef _LIBM_CORE_MATH_LGAMMA_H_
#define _LIBM_CORE_MATH_LGAMMA_H_

#include <math.h>

/* The definition is the only place where the name occurs. */
#undef	cr_lgamma
#define	cr_lgamma(x)	__cm_lgamma_fma(x, int *cm_signgamp)
#undef	signgam
#define	signgam		(*cm_signgamp)

#endif /* _LIBM_CORE_MATH_LGAMMA_H_ */
