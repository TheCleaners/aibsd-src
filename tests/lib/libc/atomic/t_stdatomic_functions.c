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
 * The non-generic <stdatomic.h> operations are functions as well as
 * macros (C23 7.17, 7.1.4): their addresses can be taken, and calls
 * with the name in parentheses reach libc.
 */

#include <stdatomic.h>
#include <stdbool.h>

#include <atf-c.h>

ATF_TC_WITHOUT_HEAD(flag_functions);
ATF_TC_BODY(flag_functions, tc)
{
	bool (*tas)(volatile atomic_flag *) = atomic_flag_test_and_set;
	bool (*tase)(volatile atomic_flag *, memory_order) =
	    atomic_flag_test_and_set_explicit;
	void (*clr)(volatile atomic_flag *) = atomic_flag_clear;
	void (*clre)(volatile atomic_flag *, memory_order) =
	    atomic_flag_clear_explicit;
	atomic_flag f = ATOMIC_FLAG_INIT;

	ATF_CHECK(!(atomic_flag_test_and_set)(&f));
	ATF_CHECK((atomic_flag_test_and_set)(&f));
	(atomic_flag_clear)(&f);
	ATF_CHECK(!tas(&f));
	ATF_CHECK(tase(&f, memory_order_acquire));
	clr(&f);
	ATF_CHECK(!(atomic_flag_test_and_set_explicit)(&f,
	    memory_order_relaxed));
	clre(&f, memory_order_release);
	(atomic_flag_clear_explicit)(&f, memory_order_seq_cst);
	ATF_CHECK(!atomic_flag_test_and_set(&f));
}

ATF_TC_WITHOUT_HEAD(fence_functions);
ATF_TC_BODY(fence_functions, tc)
{
	void (*tf)(memory_order) = atomic_thread_fence;
	void (*sf)(memory_order) = atomic_signal_fence;

	ATF_REQUIRE(tf != NULL && sf != NULL);
	tf(memory_order_seq_cst);
	sf(memory_order_acq_rel);
	(atomic_thread_fence)(memory_order_acquire);
	(atomic_signal_fence)(memory_order_release);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, flag_functions);
	ATF_TP_ADD_TC(tp, fence_functions);

	return atf_no_error();
}
