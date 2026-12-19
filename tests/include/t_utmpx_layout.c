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
 * A strict <utmpx.h> hides the ut_ss extension behind storage of its
 * own; struct utmpx must keep the same layout in every mode, as libc
 * and the files under /var share it.
 */

#include <atf-c.h>
#include <stddef.h>
#include <utmpx.h>

size_t	h_utmpx_strict_size(void);
size_t	h_utmpx_strict_align(void);
size_t	h_utmpx_strict_ss(void);
size_t	h_utmpx_strict_tv(void);
size_t	h_utmpx_strict_pad(void);

ATF_TC(layout);
ATF_TC_HEAD(layout, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "struct utmpx has the same layout with and without _NETBSD_SOURCE");
}
ATF_TC_BODY(layout, tc)
{
	ATF_CHECK_EQ(h_utmpx_strict_size(), sizeof(struct utmpx));
	ATF_CHECK_EQ(h_utmpx_strict_align(), _Alignof(struct utmpx));
	ATF_CHECK_EQ(h_utmpx_strict_ss(), offsetof(struct utmpx, ut_ss));
	ATF_CHECK_EQ(h_utmpx_strict_tv(), offsetof(struct utmpx, ut_tv));
	ATF_CHECK_EQ(h_utmpx_strict_pad(), offsetof(struct utmpx, ut_pad));
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, layout);
	return atf_no_error();
}
