/*	$NetBSD$	*/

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

/*
 * alloca from <stdlib.h> in a strict language mode (the Makefile builds
 * this file with -std=c11): GCC and clang take the bare name as their
 * built-in only in GNU modes, and libc's alloca cannot allocate in its
 * caller's frame, so the header must name the built-in.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <atf-c.h>
#include <stdlib.h>
#include <string.h>

ATF_TC(alloca_builtin);
ATF_TC_HEAD(alloca_builtin, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "<stdlib.h> names the compiler's alloca in strict C modes");
}
ATF_TC_BODY(alloca_builtin, tc)
{
#if defined(__GNUC__)
#ifndef alloca
	atf_tc_fail("alloca is not a macro for the compiler's built-in");
#endif
#else
	atf_tc_skip("not GCC or clang");
#endif
}

/* Out of line, so the alloca'd buffer is written by another frame. */
static void __noinline
fill(unsigned *p, unsigned n, unsigned v)
{
	for (unsigned i = 0; i < n; i++)
		p[i] = v + i;
}

static unsigned __noinline
sum_with_alloca(unsigned n)
{
	volatile unsigned before = 0x5a5a5a5a, after;
	unsigned *p = alloca(n * sizeof(*p));
	unsigned s = 0;

	fill(p, n, 1);
	for (unsigned i = 0; i < n; i++)
		s += p[i];
	after = before;
	ATF_CHECK_EQ(after, 0x5a5a5a5a);
	return s;
}

ATF_TC(alloca_frame);
ATF_TC_HEAD(alloca_frame, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "alloca'd space used by callees; the function returns intact");
}
ATF_TC_BODY(alloca_frame, tc)
{
	for (unsigned n = 1; n <= 4096; n *= 2)
		ATF_CHECK_EQ(sum_with_alloca(n), n * (n + 1) / 2);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, alloca_builtin);
	ATF_TP_ADD_TC(tp, alloca_frame);
	return atf_no_error();
}
