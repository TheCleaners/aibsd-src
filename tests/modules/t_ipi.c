/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <atf-c.h>

#include "load.h"

#define	MODULE_PATH	"/usr/tests/modules/ipi_tester/ipi_tester.kmod"

static int
get(const char *name)
{
	size_t len = sizeof(int);
	int v;

	ATF_REQUIRE_EQ_MSG(sysctlbyname(name, &v, &len, NULL, 0), 0,
	    "%s: %s", name, strerror(errno));
	return v;
}

ATF_TC(at_sched);
ATF_TC_HEAD(at_sched, tc)
{
	atf_tc_set_md_var(tc, "descr", "An interrupt from another CPU gets "
	    "through to one that waits at IPL_SCHED");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "require.arch", "aarch64 earmv7hf x86_64 i386");
}
ATF_TC_BODY(at_sched, tc)
{
	int one = 1, asked;

	if (get("hw.ncpuonline") < 2)
		atf_tc_skip("needs two CPUs");
	load_tester(MODULE_PATH);
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.ipi_test.run", NULL, NULL, &one,
	    sizeof(one)), 0, "run: %s", strerror(errno));
	asked = get("kern.ipi_test.asked");
	printf("%d CPUs asked\n", asked);
	ATF_REQUIRE(asked > 0);
	ATF_CHECK_EQ(get("kern.ipi_test.late"), 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, at_sched);
	return atf_no_error();
}
