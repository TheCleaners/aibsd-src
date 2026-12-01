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
 * x86 per-page cache attributes and the RAM-only direct map, tested in
 * the kernel by the cacheattr_tester module.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <string.h>

#include <atf-c.h>

#define	MODULE_PATH	"/usr/tests/modules/cacheattr_tester/cacheattr_tester.kmod"
#define	MODULE_NAME	"cacheattr_tester"

static void
run(int n)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	char result[256];
	size_t len = sizeof(result);

	if (modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.cacheattr_test.run", NULL,
		NULL, &n, sizeof(n)), 0, "run: %s", strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("kern.cacheattr_test.result", result,
		&len, NULL, 0), 0);
	if (strncmp(result, "skip: ", 6) == 0)
		atf_tc_skip("%s", result + 6);
	ATF_CHECK_STREQ_MSG(result, "ok", "%s", result);
}

#define	TC(name, n, descr)						      \
	ATF_TC(name);							      \
	ATF_TC_HEAD(name, tc)						      \
	{								      \
		atf_tc_set_md_var(tc, "descr", descr);			      \
		atf_tc_set_md_var(tc, "require.user", "root");		      \
	}								      \
	ATF_TC_BODY(name, tc)						      \
	{								      \
		run(n);							      \
	}

TC(split, 1, "One page in a 2MB direct-map page becomes write-combining: "
    "the 2MB page is split, the neighbours stay write-back, data survives")
TC(modes, 2, "Uncached, uncached-minus and write-combining on pages either "
    "side of a 2MB boundary, and back")
TC(coherence, 3, "Data written through a write-back mapping is in memory "
    "after the page goes uncached or write-combining")
TC(mappings, 4, "Later mappings take the page's mode; other modes and "
    "mapped pages are refused; kernel virtual mappings change along")
TC(free, 5, "A page freed in another mode is made write-back again")
TC(stress, 6, "Threads on every CPU flip modes in one 2MB region while "
    "others use neighbouring pages")
TC(rendezvous, 7, "The AMD erratum 383 path splits a 2MB page with all "
    "CPUs parked")
TC(stress_rendezvous, 8, "The stress test through the erratum 383 path")
TC(holes, 9, "Only RAM is in the direct map; /dev/mem and friends are "
    "told so")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, split);
	ATF_TP_ADD_TC(tp, modes);
	ATF_TP_ADD_TC(tp, coherence);
	ATF_TP_ADD_TC(tp, mappings);
	ATF_TP_ADD_TC(tp, free);
	ATF_TP_ADD_TC(tp, stress);
	ATF_TP_ADD_TC(tp, rendezvous);
	ATF_TP_ADD_TC(tp, stress_rendezvous);
	ATF_TP_ADD_TC(tp, holes);
	return atf_no_error();
}
