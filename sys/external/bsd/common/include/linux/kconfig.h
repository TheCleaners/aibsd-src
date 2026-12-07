/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef _LINUX_KCONFIG_H_
#define _LINUX_KCONFIG_H_

/*
 * IS_ENABLED(CONFIG_FOO) etc., with Linux's semantics: 1 if CONFIG_FOO
 * is defined as 1, else 0 -- including when it is not defined at all,
 * or defined as 0 (as some NetBSD build flags do).  Usable both in #if
 * and in C expressions.  There are no loadable-module variants of
 * options here, so IS_MODULE is always 0.
 */
#define	__LINUX_ARG_PLACEHOLDER_1	0,
#define	__linux_take_second(ignored, val, ...)	val
#define	__linux_is_defined(x)		___linux_is_defined(x)
#define	___linux_is_defined(val)	____linux_is_defined(__LINUX_ARG_PLACEHOLDER_##val)
#define	____linux_is_defined(arg1_or_junk)				      \
	__linux_take_second(arg1_or_junk 1, 0, 0)

#define	IS_BUILTIN(option)	__linux_is_defined(option)
#define	IS_MODULE(option)	0
#define	IS_ENABLED(option)	IS_BUILTIN(option)
#define	IS_REACHABLE(option)	IS_BUILTIN(option)

#endif	/* _LINUX_KCONFIG_H_ */
