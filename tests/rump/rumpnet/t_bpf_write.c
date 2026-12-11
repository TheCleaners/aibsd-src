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

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>

#include <stdlib.h>
#include <unistd.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>

#include <atf-c.h>

#include "h_macros.h"
#include "../kernspace/bpf_write_tests.h"
#include "../kernspace/kernspace.h"

#define	BW_OPEN		rump_sys_open
#define	BW_IOCTL	rump_sys_ioctl
#define	BW_WRITE	rump_sys_write
#define	BW_CLOSE	rump_sys_close
#include "h_bpf_write.h"

static void
bw_result(struct bpf_write_result *res)
{

	rump_schedule();
	rumptest_bpf_write_result(res);
	rump_unschedule();
}

ATF_TC(write_function);
ATF_TC_HEAD(write_function, tc)
{

	atf_tc_set_md_var(tc, "descr", "What is written to a descriptor of "
	    "a link type with a write function goes to that function, whole");
}

ATF_TC_BODY(write_function, tc)
{

	rump_init();
	rump_schedule();
	rumptest_bpf_write_setup("lo0");
	rump_unschedule();

	bw_body("lo0");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, write_function);

	return atf_no_error();
}
