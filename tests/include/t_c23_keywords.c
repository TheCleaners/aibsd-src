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
 * C23 made bool, true, false, alignas, alignof, static_assert and
 * thread_local keywords: the headers that used to supply them as
 * macros no longer do.  <stdbool.h> keeps the obsolescent
 * __bool_true_false_are_defined; <stdalign.h> provides no content.
 */

#include <assert.h>
#include <stdalign.h>
#include <stdbool.h>
#include <threads.h>

#include <atf-c.h>

#if (__STDC_VERSION__ - 0) >= 202311L
#define	C23	1
#endif

ATF_TC_WITHOUT_HEAD(keywords);
ATF_TC_BODY(keywords, tc)
{
#ifndef C23
	atf_tc_skip("compiler reports __STDC_VERSION__ %ld for -std=c2x",
	    (long)__STDC_VERSION__);
#else
#ifdef bool
	ATF_CHECK_MSG(0, "bool is a macro");
#endif
#ifdef true
	ATF_CHECK_MSG(0, "true is a macro");
#endif
#ifdef false
	ATF_CHECK_MSG(0, "false is a macro");
#endif
#ifdef alignas
	ATF_CHECK_MSG(0, "alignas is a macro");
#endif
#ifdef alignof
	ATF_CHECK_MSG(0, "alignof is a macro");
#endif
#ifdef static_assert
	ATF_CHECK_MSG(0, "static_assert is a macro");
#endif
#ifdef thread_local
	ATF_CHECK_MSG(0, "thread_local is a macro");
#endif
	ATF_CHECK_MSG(_Generic(true, bool: 1, default: 0),
	    "true does not have type bool");
	ATF_CHECK_MSG(_Generic(false, bool: 1, default: 0),
	    "false does not have type bool");
	ATF_CHECK_EQ(__bool_true_false_are_defined, 1);
#ifdef __alignas_is_defined
	ATF_CHECK_MSG(0, "<stdalign.h> defines __alignas_is_defined");
#endif
#ifdef __alignof_is_defined
	ATF_CHECK_MSG(0, "<stdalign.h> defines __alignof_is_defined");
#endif
	static_assert(alignof(int) == _Alignof(int));
#endif
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, keywords);
	return atf_no_error();
}
