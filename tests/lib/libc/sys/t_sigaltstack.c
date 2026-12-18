/* $NetBSD: t_sigaltstack.c,v 1.2 2020/05/01 21:35:30 christos Exp $ */

/*-
 * Copyright (c) 2020 The NetBSD Foundation, Inc.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD: t_sigaltstack.c,v 1.2 2020/05/01 21:35:30 christos Exp $");

#include <errno.h>
#include <setjmp.h>
#include <signal.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#include "h_macros.h"

static stack_t sigstk;
static bool handler_called;
static bool handler_use_altstack;

static void
handler(int signo __unused)
{
	char sp[128];

	handler_called = true;

	/* checking if the stack pointer is within the range of altstack */
	if ((char *)sigstk.ss_sp <= sp &&
	    ((char *)sigstk.ss_sp + sigstk.ss_size) > sp)
		handler_use_altstack = true;
	else
		handler_use_altstack = false;
}

ATF_TC(sigaltstack_onstack);
ATF_TC_HEAD(sigaltstack_onstack, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Checks for using signal stack with SA_ONSTACK");
}

ATF_TC_BODY(sigaltstack_onstack, tc)
{
	struct sigaction sa;
	int i;

	/* set a signal handler use alternative stack */
	memset(&sigstk, 0, sizeof(sigstk));
	sigstk.ss_sp = malloc(SIGSTKSZ);
	ATF_REQUIRE(sigstk.ss_sp != NULL);
	sigstk.ss_size = SIGSTKSZ;
	sigstk.ss_flags = 0;
	ATF_REQUIRE(sigaltstack(&sigstk, 0) == 0);

	sigemptyset(&sa.sa_mask);
	sa.sa_handler = handler;
	sa.sa_flags = SA_ONSTACK;
	sigaction(SIGUSR1, &sa, NULL);

	/* test several times */
	for (i = 1; i <= 5; i++) {
		handler_called = false;
		kill(getpid(), SIGUSR1);

		if (!handler_called)
			atf_tc_fail("signal handler wasn't called (count=%d)", i);
		if (!handler_use_altstack)
			atf_tc_fail("alternative stack wasn't used (count=%d)", i);
	}
}

ATF_TC(sigaltstack_flags);
ATF_TC_HEAD(sigaltstack_flags, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Checks that sigaltstack refuses SS_ONSTACK, unknown flags "
	    "and small stacks");
}

ATF_TC_BODY(sigaltstack_flags, tc)
{
	stack_t ss, oss;

	memset(&ss, 0, sizeof(ss));
	ss.ss_size = SIGSTKSZ;
	ATF_REQUIRE((ss.ss_sp = malloc(ss.ss_size)) != NULL);

	ss.ss_flags = SS_ONSTACK;
	ATF_REQUIRE_ERRNO(EINVAL, sigaltstack(&ss, NULL) == -1);
	ss.ss_flags = 0x100;
	ATF_REQUIRE_ERRNO(EINVAL, sigaltstack(&ss, NULL) == -1);
	ss.ss_flags = 0;
	ss.ss_size = MINSIGSTKSZ - 1;
	ATF_REQUIRE_ERRNO(ENOMEM, sigaltstack(&ss, NULL) == -1);

	/* Nothing was installed by the failed calls. */
	RL(sigaltstack(NULL, &oss));
	ATF_REQUIRE_EQ(oss.ss_flags, SS_DISABLE);

	ss.ss_size = SIGSTKSZ;
	RL(sigaltstack(&ss, NULL));
	RL(sigaltstack(NULL, &oss));
	ATF_REQUIRE_EQ(oss.ss_flags, 0);
	ATF_REQUIRE_EQ(oss.ss_sp, ss.ss_sp);

	/* SS_DISABLE ignores ss_sp and ss_size. */
	ss.ss_flags = SS_DISABLE;
	ss.ss_size = 0;
	RL(sigaltstack(&ss, NULL));
	RL(sigaltstack(NULL, &oss));
	ATF_REQUIRE_EQ(oss.ss_flags, SS_DISABLE);
}

static int active_errno_change, active_errno_disable, active_query_flags;

static void
active_handler(int signo __unused)
{
	stack_t ss, oss;

	memset(&ss, 0, sizeof(ss));
	ss.ss_sp = sigstk.ss_sp;
	ss.ss_size = sigstk.ss_size / 2;
	active_errno_change = sigaltstack(&ss, NULL) == -1 ? errno : 0;
	ss.ss_flags = SS_DISABLE;
	active_errno_disable = sigaltstack(&ss, NULL) == -1 ? errno : 0;
	active_query_flags = sigaltstack(NULL, &oss) == -1 ? -1 :
	    oss.ss_flags;
}

ATF_TC(sigaltstack_active);
ATF_TC_HEAD(sigaltstack_active, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Checks that the stack a handler runs on cannot be changed");
}

ATF_TC_BODY(sigaltstack_active, tc)
{
	struct sigaction sa;
	stack_t oss;

	memset(&sigstk, 0, sizeof(sigstk));
	sigstk.ss_size = SIGSTKSZ;
	ATF_REQUIRE((sigstk.ss_sp = malloc(sigstk.ss_size)) != NULL);
	RL(sigaltstack(&sigstk, NULL));

	memset(&sa, 0, sizeof(sa));
	sigemptyset(&sa.sa_mask);
	sa.sa_handler = active_handler;
	sa.sa_flags = SA_ONSTACK;
	RL(sigaction(SIGUSR1, &sa, NULL));
	RL(kill(getpid(), SIGUSR1));

	ATF_CHECK_EQ(active_errno_change, EPERM);
	ATF_CHECK_EQ(active_errno_disable, EPERM);
	ATF_CHECK_EQ(active_query_flags, SS_ONSTACK);

	/* Back on the main stack, both work. */
	RL(sigaltstack(NULL, &oss));
	ATF_CHECK_EQ(oss.ss_flags, 0);
	ATF_CHECK_EQ(oss.ss_size, SIGSTKSZ);
	oss.ss_flags = SS_DISABLE;
	RL(sigaltstack(&oss, NULL));
}

static sigjmp_buf jump_env;

static void
jump_handler(int signo)
{

	handler(signo);
	siglongjmp(jump_env, 1);
}

ATF_TC(sigaltstack_longjmp);
ATF_TC_HEAD(sigaltstack_longjmp, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Checks that leaving a handler with siglongjmp leaves the "
	    "signal stack");
}

ATF_TC_BODY(sigaltstack_longjmp, tc)
{
	struct sigaction sa;
	stack_t oss;
	volatile int i;

	memset(&sigstk, 0, sizeof(sigstk));
	sigstk.ss_size = SIGSTKSZ;
	ATF_REQUIRE((sigstk.ss_sp = malloc(sigstk.ss_size)) != NULL);
	RL(sigaltstack(&sigstk, NULL));

	memset(&sa, 0, sizeof(sa));
	sigemptyset(&sa.sa_mask);
	sa.sa_handler = jump_handler;
	sa.sa_flags = SA_ONSTACK;
	RL(sigaction(SIGUSR1, &sa, NULL));

	for (i = 1; i <= 3; i++) {
		handler_called = false;
		handler_use_altstack = false;
		if (sigsetjmp(jump_env, 1) == 0) {
			RL(kill(getpid(), SIGUSR1));
			atf_tc_fail("handler did not jump (count=%d)", i);
		}
		ATF_REQUIRE_MSG(handler_called, "count=%d", i);
		ATF_REQUIRE_MSG(handler_use_altstack,
		    "alternative stack wasn't used (count=%d)", i);

		RL(sigaltstack(NULL, &oss));
		ATF_REQUIRE_MSG((oss.ss_flags & SS_ONSTACK) == 0,
		    "still marked on the signal stack (count=%d)", i);
		/* and the stack can be replaced */
		RL(sigaltstack(&sigstk, NULL));
	}
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, sigaltstack_onstack);
	ATF_TP_ADD_TC(tp, sigaltstack_flags);
	ATF_TP_ADD_TC(tp, sigaltstack_active);
	ATF_TP_ADD_TC(tp, sigaltstack_longjmp);

	return atf_no_error();
}
