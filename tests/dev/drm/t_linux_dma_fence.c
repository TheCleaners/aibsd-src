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
 * Tests of the drm2 Linux dma_fence emulation.  The tests run inside
 * the rump kernel (liblinux/linux_dma_fence_test.c); this program calls
 * them and reports.
 */

#include <sys/cdefs.h>

#include <atf-c.h>

#include <rump/rump.h>

#include "liblinux/drm_linux_tests.h"

static void
run(const char *(*test)(void))
{
	const char *msg;

	rump_init();
	rump_schedule();
	msg = (*test)();
	rump_unschedule();
	ATF_REQUIRE_MSG(msg == NULL, "%s", msg);
}

#define	TC(name, descr)							      \
	ATF_TC(name);							      \
	ATF_TC_HEAD(name, tc)						      \
	{								      \
		atf_tc_set_md_var(tc, "descr", descr);			      \
	}								      \
	ATF_TC_BODY(name, tc)						      \
	{								      \
		run(rumpns_drm_linux_test_##name);			      \
	}

TC(fence_callbacks,
    "callbacks run once, in order, under the fence lock; removal; "
    "-ENOENT after signalling")
TC(fence_by_hand,
    "a driver signals the fence and calls the callbacks itself")
TC(fence_status, "errors, check_and_signal, timestamps, detach after signal")
TC(fence_seqno, "32-bit wraparound and 64-bit sequence number ordering")
TC(fence_stubs, "shared and private stub fences")
TC(fence_wait, "timeouts, polling, and a wait woken by another thread")
TC(fence_wait_any, "wait for any of several fences, woken by the second")
TC(fence_stress, "concurrent add_callback against signal: each added "
    "callback runs exactly once")

TC(fence_unwrap, "unwrapping chains and arrays, deduplication per "
    "context, merging (signalled left out, single fence, stub)")
TC(fence_chain_wait, "a callback on a chain runs once all its fences have "
    "signalled, in either order")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fence_callbacks);
	ATF_TP_ADD_TC(tp, fence_by_hand);
	ATF_TP_ADD_TC(tp, fence_status);
	ATF_TP_ADD_TC(tp, fence_seqno);
	ATF_TP_ADD_TC(tp, fence_stubs);
	ATF_TP_ADD_TC(tp, fence_wait);
	ATF_TP_ADD_TC(tp, fence_wait_any);
	ATF_TP_ADD_TC(tp, fence_stress);
	ATF_TP_ADD_TC(tp, fence_unwrap);
	ATF_TP_ADD_TC(tp, fence_chain_wait);

	return atf_no_error();
}
