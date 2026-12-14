/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What module_map, the VA modules are loaded into, promises, tested in
 * the kernel by the modmap_tester module: a stale access to freed
 * module memory faults instead of finding a fresh page, and the whole
 * map lies within direct-call reach of kernel text.
 */

#include <sys/cdefs.h>

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <string.h>

#include <atf-c.h>

#define	MODULE_PATH	"/usr/tests/modules/modmap_tester/modmap_tester.kmod"
#define	MODULE_NAME	"modmap_tester"

static void
run(int n)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	char result[512];
	size_t len = sizeof(result);

	if (modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.modmap_test.run", NULL,
		NULL, &n, sizeof(n)), 0, "run: %s", strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("kern.modmap_test.result", result,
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

TC(stale_access, 1, "A read of freed module memory faults and maps "
    "nothing, as a stale access to an unloaded module must")
TC(window_reach, 2, "All of module_map lies within direct-call reach "
    "of kernel text")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, stale_access);
	ATF_TP_ADD_TC(tp, window_reach);
	return atf_no_error();
}
