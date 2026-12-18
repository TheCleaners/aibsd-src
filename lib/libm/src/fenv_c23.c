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
 * C23 7.6: fesetexcept, fetestexceptflag, fegetmode, fesetmode.
 *
 * Written once for every port on top of the port's own fenv
 * functions.  fexcept_t holds the FE_* flag bits on every port, and
 * femode_t is the port's fenv_t: the modes saved are everything the
 * environment holds besides the status flags (rounding direction, trap
 * enables, and where the hardware has them precision control and
 * flush-to-zero or denormals-are-zero), so no control mode is left out.
 * fesetmode installs the saved environment and puts the current status
 * flags back.
 */

#include <sys/cdefs.h>

#include <fenv.h>

int
fesetexcept(int excepts)
{
	fexcept_t f;

	excepts &= FE_ALL_EXCEPT;
	f = (fexcept_t)excepts;
	return fesetexceptflag(&f, excepts);
}

int
fetestexceptflag(const fexcept_t *flagp, int excepts)
{

	return (int)*flagp & excepts & FE_ALL_EXCEPT;
}

int
fegetmode(femode_t *modep)
{

	return fegetenv(modep);
}

int
fesetmode(const femode_t *modep)
{
	fexcept_t flags;

	if (fegetexceptflag(&flags, FE_ALL_EXCEPT) != 0)
		return -1;
	if (fesetenv(modep) != 0)
		return -1;
	return fesetexceptflag(&flags, FE_ALL_EXCEPT);
}
