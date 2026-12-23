/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <string.h>

#include <atf-c.h>

#include "load.h"

#define	MODULE_PATH	"/usr/tests/modules/tc_tester/tc_tester.kmod"

ATF_TC(backwards);
ATF_TC_HEAD(backwards, tc)
{
	atf_tc_set_md_var(tc, "descr", "The clock keeps time while readings "
	    "of a 64-bit counter are now and then a little older than before");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(backwards, tc)
{
	char result[128];
	size_t len = sizeof(result);
	int one = 1;

	load_tester(MODULE_PATH);
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.tc_test.run", NULL, NULL, &one,
		sizeof(one)), 0, "run: %s", strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("kern.tc_test.result", result, &len,
		NULL, 0), 0);
	if (strncmp(result, "skip: ", 6) == 0)
		atf_tc_skip("%s", result + 6);
	ATF_CHECK_STREQ_MSG(result, "ok", "%s", result);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, backwards);
	return atf_no_error();
}
