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

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <stdlib.h>

#include <atf-c.h>
#include <rump/rump.h>

#include "sysfs_tests.h"

#define	TEST(_name, _descr)						      \
ATF_TC(_name);								      \
ATF_TC_HEAD(_name, tc)							      \
{									      \
	atf_tc_set_md_var(tc, "descr", _descr);				      \
	atf_tc_set_md_var(tc, "timeout", "120");			      \
}									      \
ATF_TC_BODY(_name, tc)							      \
{									      \
	const char *msg;						      \
									      \
	setenv("RUMP_NCPU", "4", 0);					      \
	rump_init();							      \
	rump_schedule();						      \
	msg = rumpns_##_name();						      \
	rump_unschedule();						      \
	ATF_REQUIRE_MSG(msg == NULL, "%s", msg);			      \
}
SYSFS_TESTS(TEST)

ATF_TP_ADD_TCS(tp)
{

#define	ADD(_name, _descr)	ATF_TP_ADD_TC(tp, _name);
	SYSFS_TESTS(ADD)
	return atf_no_error();
}
