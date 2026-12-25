/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Allocations of kernel memory that are large for the machine, tested in
 * the kernel by the kmem_tester module.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <string.h>

#include <atf-c.h>

#include "load.h"

#define	MODULE_PATH	"/usr/tests/modules/kmem_tester/kmem_tester.kmod"

static void
run(int n)
{
	char result[256];
	size_t len = sizeof(result);

	load_tester(MODULE_PATH);
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.kmem_test.run", NULL,
		NULL, &n, sizeof(n)), 0, "run: %s", strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("kern.kmem_test.result", result,
		&len, NULL, 0), 0);
	if (strncmp(result, "skip: ", 6) == 0)
		atf_tc_skip("%s", result + 6);
	ATF_CHECK_STREQ_MSG(result, "ok", "%s", result);
}

ATF_TC(toomuch);
ATF_TC_HEAD(toomuch, tc)
{
	atf_tc_set_md_var(tc, "descr", "An allocation of more memory than the "
	    "machine has is refused");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(toomuch, tc)
{
	run(1);
}

ATF_TC(pair);
ATF_TC_HEAD(pair, tc)
{
	atf_tc_set_md_var(tc, "descr", "Two threads that each need more than "
	    "half of the free memory do not wait for each other for ever");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "300");
}
ATF_TC_BODY(pair, tc)
{
	run(2);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, toomuch);
	ATF_TP_ADD_TC(tp, pair);
	return atf_no_error();
}
