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

/*
 * pmap(9) against a plain table of what should be mapped where (the
 * pmap_tester module).
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <string.h>

#include <atf-c.h>

#include "load.h"

#define	MODULE_PATH	"/usr/tests/modules/pmap_tester/pmap_tester.kmod"

static void
run(int n)
{
	char result[256];
	size_t len;
	int seed;

	load_tester(MODULE_PATH);
	for (seed = 1; seed <= 5; seed++) {
		ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.pmap_test.seed", NULL,
			NULL, &seed, sizeof(seed)), 0, "seed: %s",
		    strerror(errno));
		ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.pmap_test.run", NULL,
			NULL, &n, sizeof(n)), 0, "run: %s", strerror(errno));
		len = sizeof(result);
		ATF_REQUIRE_EQ(sysctlbyname("kern.pmap_test.result", result,
			&len, NULL, 0), 0);
		ATF_CHECK_STREQ_MSG(result, "ok", "seed %d: %s", seed,
		    result);
	}
}

ATF_TC(random);
ATF_TC_HEAD(random, tc)
{
	atf_tc_set_md_var(tc, "descr", "Mappings entered, replaced, removed "
	    "and taken from their pages in random order are where they "
	    "should be");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(random, tc)
{
	run(1);
}

ATF_TC(threads);
ATF_TC_HEAD(threads, tc)
{
	atf_tc_set_md_var(tc, "descr", "The same on all CPUs, each with "
	    "address spaces of its own and all with the same pages");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(threads, tc)
{
	run(2);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, random);
	ATF_TP_ADD_TC(tp, threads);
	return atf_no_error();
}
