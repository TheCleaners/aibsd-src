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
 * A strict ISO C build: compiled with -std=c17 -D_ANSI_SOURCE, so every
 * ISO C header may show only ISO C names, but all of them for its
 * version.  A hidden function is redefined here as an object and a
 * hidden macro is tested with #ifdef, so a header that leaks one again
 * breaks the build.  Built with _NETBSD_SOURCE the file must fail:
 * that checks the check.
 */

/* <wchar.h> first and alone: it uses FILE but owes no <stdio.h> name. */
#include <wchar.h>
#if defined(getwchar) || defined(putwchar) || defined(stdin) || \
    defined(BUFSIZ) || defined(EOF)
#error "<wchar.h> leaks <stdio.h> names"
#endif
static int fileno;

#include <assert.h>
#include <complex.h>
#include <ctype.h>
#include <errno.h>
#include <fenv.h>
#include <float.h>
#include <inttypes.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wctype.h>

#include <atf-c.h>

/* POSIX or BSD names in ISO C headers. */
#define	HIDDEN_FUNCS(X)							\
	X(flockfile) X(ftrylockfile) X(funlockfile)			\
	X(getc_unlocked) X(putc_unlocked)				\
	X(tzname) X(tzset) X(strdup) X(strndup) X(memccpy)		\
	X(gmtime_r) X(localtime_r) X(alloca) X(random) X(isascii)	\
	X(sigaction) X(sigset_t)

#define	DEFINE_OBJECT(name)	static int name;
HIDDEN_FUNCS(DEFINE_OBJECT)

#if defined(PATH_MAX) || defined(SSIZE_MAX) || defined(SIZE_T_MAX) || \
    defined(SA_RESTART) || defined(NSIG) || defined(L_ctermid) || \
    defined(CLOCK_MONOTONIC) || defined(M_PI) || defined(MAXFLOAT)
#error "a header leaks a name strict ISO C does not allow"
#endif

/* The ISO C names stay, the C99 and C11 ones too. */
static volatile sig_atomic_t flag;
static void *(*volatile alloc)(size_t, size_t) = aligned_alloc;
static long long (*volatile to_ll)(const char *) = atoll;
static float (*volatile to_f)(const char *restrict, char **restrict) = strtof;
static int (*volatile quick_at)(void (*)(void)) = at_quick_exit;

ATF_TC_WITHOUT_HEAD(ansi_source);
ATF_TC_BODY(ansi_source, tc)
{
#define	TOUCH(name)	ATF_CHECK_EQ(name, 0);
	HIDDEN_FUNCS(TOUCH)
	ATF_CHECK_EQ(fileno, 0);
	flag = 1;
	ATF_CHECK_EQ(flag, 1);
	ATF_CHECK_EQ(to_ll("42"), 42);
	ATF_CHECK(to_f("0.5", NULL) == 0.5f);
	ATF_CHECK(alloc != NULL && quick_at != NULL);
	ATF_CHECK(fputwc != NULL);
	ATF_CHECK_EQ(SIGINT, 2);
	ATF_CHECK(SIG_IGN != SIG_DFL);
	ATF_CHECK_EQ(LLONG_MAX, 0x7fffffffffffffffLL);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, ansi_source);
	return atf_no_error();
}
