/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* callout(9) cases that run in the kernel: see callout_tester.  */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <string.h>

#include <atf-c.h>

#define	MODULE_PATH	"/usr/tests/modules/callout_tester/callout_tester.kmod"
#define	MODULE_NAME	"callout_tester"

static void
run(int n)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	char result[128];
	size_t len = sizeof(result);

	/* Loaded already, maybe at boot (securelevel blocks loads later). */
	if (sysctlbyname("kern.callout_test.result", NULL, &len, NULL, 0) != 0
	    && modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));

	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.callout_test.run", NULL, NULL,
		&n, sizeof(n)), 0, "run: %s", strerror(errno));
	len = sizeof(result);
	ATF_REQUIRE_EQ(sysctlbyname("kern.callout_test.result", result, &len,
		NULL, 0), 0);
	(void)modctl(MODCTL_UNLOAD, __UNCONST(MODULE_NAME));
	if (strncmp(result, "skipped", 7) == 0)
		atf_tc_skip("%s", result);
	ATF_CHECK_MSG(strcmp(result, "ok") == 0, "%s", result);
}

ATF_TC(halt_moved);
ATF_TC_HEAD(halt_moved, tc)
{
	atf_tc_set_md_var(tc, "descr", "callout_halt waits for a running "
	    "function after the callout was scheduled again from another CPU");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(halt_moved, tc)
{

	run(1);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, halt_moved);
	return atf_no_error();
}
