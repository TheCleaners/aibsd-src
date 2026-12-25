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

#define	PG_TC(tname, tdescr)						      \
ATF_TC(tname);								      \
ATF_TC_HEAD(tname, tc)							      \
{									      \
									      \
	atf_tc_set_md_var(tc, "descr", tdescr);				      \
	atf_tc_set_md_var(tc, "timeout", "60");				      \
}									      \
									      \
ATF_TC_BODY(tname, tc)							      \
{									      \
									      \
	setenv("RUMP_NCPU", "4", 0);					      \
	rump_init();							      \
									      \
	rump_schedule();						      \
	rumptest_pool_grow(#tname);					      \
	rump_unschedule();						      \
}

PG_TC(beside, "A get that may not sleep grows the pool beside one that "
    "sleeps in the middle of growing it, and gets an item")
PG_TC(beside_nomem, "It gets no item only when its own call to the "
    "backing allocator fails; the sleeper's growth ends as its own")
PG_TC(waiter_nomem, "Those who wait for another's growth of the pool are "
    "woken when it fails")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, beside);
	ATF_TP_ADD_TC(tp, beside_nomem);
	ATF_TP_ADD_TC(tp, waiter_nomem);

	return atf_no_error();
}
