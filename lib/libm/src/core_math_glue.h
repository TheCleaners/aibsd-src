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
 * Included ahead of every CORE-MATH source libm builds
 * (external/mit/core-math/dist, kept unmodified), with -include from
 * the Makefile, which also renames cr_<name> to <name>.
 *
 * - <math.h> declares the public names, which the CORE-MATH files do
 *   not include themselves.
 * - CM_ALIAS, CM_ALIAS2: further names for the function, given per file
 *   by the Makefile.  CM_ALIAS keeps the _<name> symbols libm has
 *   always exported for these functions (ABI); CM_ALIAS2 is a C23
 *   synonym (logp1f for log1pf).
 */

#ifndef _LIBM_CORE_MATH_GLUE_H_
#define _LIBM_CORE_MATH_GLUE_H_

#include <sys/cdefs.h>
#include <math.h>

#include "libm_int128.h"

/* Expand the macro arguments before __weak_alias stringifies them. */
#define	__CM_WEAK_ALIAS(alias, sym)	__weak_alias(alias, sym)

#ifdef CM_ALIAS
__CM_WEAK_ALIAS(CM_ALIAS, CM_NAME)
#endif
#ifdef CM_ALIAS2
__CM_WEAK_ALIAS(CM_ALIAS2, CM_NAME)
#endif

#endif /* _LIBM_CORE_MATH_GLUE_H_ */
