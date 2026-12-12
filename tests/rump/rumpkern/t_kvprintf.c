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

#include <sys/types.h>

#include <stdlib.h>

#include <rump/rump.h>

#include <atf-c.h>

#include "h_macros.h"
#include "../kernspace/kernspace.h"

/* The kernel side panics when a test fails. */
#define	KV_TC(tname, tdescr)						      \
ATF_TC(tname);								      \
ATF_TC_HEAD(tname, tc)							      \
{									      \
									      \
	atf_tc_set_md_var(tc, "descr", tdescr);				      \
}									      \
									      \
ATF_TC_BODY(tname, tc)							      \
{									      \
									      \
	rump_init();							      \
									      \
	rump_schedule();						      \
	rumptest_kvprintf(#tname);					      \
	rump_unschedule();						      \
}

KV_TC(same, "The function gets what snprintf writes and kvprintf returns its length")
KV_TC(count, "Every character goes to the function once, with its argument")
KV_TC(long, "Output longer than any buffer of the formatter arrives whole")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, same);
	ATF_TP_ADD_TC(tp, count);
	ATF_TP_ADD_TC(tp, long);

	return atf_no_error();
}
