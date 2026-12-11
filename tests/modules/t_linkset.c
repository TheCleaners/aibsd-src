/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <string.h>

#include <atf-c.h>

#define	MODULE_PATH	"/usr/tests/modules/linkset_tester/linkset_tester.kmod"
#define	MODULE_NAME	"linkset_tester"

ATF_TC(own_bounds);
ATF_TC_HEAD(own_bounds, tc)
{
	atf_tc_set_md_var(tc, "descr", "a module linked without a linker "
	    "script walks its own link sets, and the kernel's where it has "
	    "none of that name");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(own_bounds, tc)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	char result[128];
	size_t len = sizeof(result);

	/* Loaded already, maybe at boot (securelevel blocks loads later). */
	if (sysctlbyname("kern.linkset_test.result", NULL, &len, NULL, 0) != 0
	    && modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST) {
		if (errno == EPERM)
			atf_tc_skip("loading '%s' module not permitted",
			    MODULE_NAME);
		atf_tc_fail("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));
	}

	len = sizeof(result);
	ATF_REQUIRE_EQ(sysctlbyname("kern.linkset_test.result", result, &len,
		NULL, 0), 0);
	(void)modctl(MODCTL_UNLOAD, __UNCONST(MODULE_NAME));
	ATF_CHECK_MSG(strcmp(result, "ok") == 0, "%s", result);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, own_bounds);
	return atf_no_error();
}
