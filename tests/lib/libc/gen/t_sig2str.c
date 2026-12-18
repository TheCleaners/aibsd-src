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

#include <atf-c.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

ATF_TC_WITHOUT_HEAD(sig2str);
ATF_TC_BODY(sig2str, tc)
{
	char buf[SIG2STR_MAX];
	int mid = (SIGRTMIN + SIGRTMAX) / 2;

	ATF_CHECK(sig2str(SIGHUP, buf) == 0 && strcmp(buf, "HUP") == 0);
	ATF_CHECK(sig2str(SIGKILL, buf) == 0 && strcmp(buf, "KILL") == 0);
	ATF_CHECK(sig2str(SIGUSR2, buf) == 0 && strcmp(buf, "USR2") == 0);
	ATF_CHECK(sig2str(SIGRTMIN, buf) == 0 && strcmp(buf, "RTMIN") == 0);
	ATF_CHECK(sig2str(SIGRTMAX, buf) == 0 && strcmp(buf, "RTMAX") == 0);
	ATF_CHECK(sig2str(SIGRTMIN + 1, buf) == 0 &&
	    strcmp(buf, "RTMIN+1") == 0);
	ATF_CHECK(sig2str(SIGRTMAX - 1, buf) == 0 &&
	    strcmp(buf, "RTMAX-1") == 0);
	/* up to the midpoint inclusive it is RTMIN+n */
	ATF_CHECK(sig2str(mid, buf) == 0 && strncmp(buf, "RTMIN+", 6) == 0);
	ATF_CHECK(sig2str(mid + 1, buf) == 0 &&
	    strncmp(buf, "RTMAX-", 6) == 0);
	ATF_CHECK(sig2str(-1, buf) == -1);
	ATF_CHECK(sig2str(NSIG, buf) == -1);
	ATF_CHECK(sig2str(1000, buf) == -1);
}

ATF_TC_WITHOUT_HEAD(round_trip);
ATF_TC_BODY(round_trip, tc)
{
	char buf[SIG2STR_MAX], num[16];
	int sig, got;

	for (sig = 1; sig < NSIG; sig++) {
		ATF_REQUIRE_MSG(sig2str(sig, buf) == 0, "sig2str(%d)", sig);
		ATF_CHECK_MSG(strlen(buf) < SIG2STR_MAX, "%d: %s", sig, buf);
		got = -1;
		ATF_CHECK_MSG(str2sig(buf, &got) == 0 && got == sig,
		    "str2sig(\"%s\") gave %d, want %d", buf, got, sig);
		(void)snprintf(num, sizeof(num), "%d", sig);
		got = -1;
		ATF_CHECK_MSG(str2sig(num, &got) == 0 && got == sig,
		    "str2sig(\"%s\") gave %d", num, got);
	}
}

ATF_TC_WITHOUT_HEAD(str2sig);
ATF_TC_BODY(str2sig, tc)
{
	char buf[32];
	int n, got;

	/* every real-time signal in both forms */
	for (n = 1; n < SIGRTMAX - SIGRTMIN; n++) {
		(void)snprintf(buf, sizeof(buf), "RTMIN+%d", n);
		ATF_CHECK_MSG(str2sig(buf, &got) == 0 && got == SIGRTMIN + n,
		    "%s", buf);
		(void)snprintf(buf, sizeof(buf), "RTMAX-%d", n);
		ATF_CHECK_MSG(str2sig(buf, &got) == 0 && got == SIGRTMAX - n,
		    "%s", buf);
	}
	ATF_CHECK(str2sig("TERM", &got) == 0 && got == SIGTERM);
	/* extensions */
	ATF_CHECK(str2sig("SIGTERM", &got) == 0 && got == SIGTERM);
	ATF_CHECK(str2sig("term", &got) == 0 && got == SIGTERM);
	ATF_CHECK(str2sig("RT0", &got) == 0 && got == SIGRTMIN);

	/* rejected, and pnum left alone */
	got = 12345;
	ATF_CHECK(str2sig("", &got) == -1);
	ATF_CHECK(str2sig("NOSUCH", &got) == -1);
	ATF_CHECK(str2sig("0", &got) == -1);
	ATF_CHECK(str2sig("-1", &got) == -1);
	ATF_CHECK(str2sig("+1", &got) == -1);
	ATF_CHECK(str2sig(" 1", &got) == -1);
	ATF_CHECK(str2sig("1x", &got) == -1);
	ATF_CHECK(str2sig("64", &got) == -1);
	ATF_CHECK(str2sig("99999999999", &got) == -1);
	ATF_CHECK(str2sig("RTMIN+0", &got) == -1);
	ATF_CHECK(str2sig("RTMIN-1", &got) == -1);
	ATF_CHECK(str2sig("RTMAX+1", &got) == -1);
	ATF_CHECK(str2sig("RTMIN+", &got) == -1);
	ATF_CHECK(str2sig("RTMIN+31", &got) == -1);
	ATF_CHECK(str2sig("RTMIN+1x", &got) == -1);
	ATF_CHECK(str2sig("RTMINX", &got) == -1);
	ATF_CHECK_EQ(got, 12345);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, sig2str);
	ATF_TP_ADD_TC(tp, round_trip);
	ATF_TP_ADD_TC(tp, str2sig);
	return atf_no_error();
}
