/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * pserialize_defer(9) under load from every CPU, through psz_tester:
 * no reader may see an object whose deferred free has run, and after
 * pserialize_defer_barrier() every deferred free has run; the pushes
 * alone get them run.  The same load with the free done at once, or
 * with the kernel's batches run without their grace period, must be
 * caught.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define	MODULE_PATH	"/usr/tests/modules/psz_tester/psz_tester.kmod"

static void
load(void)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	size_t len;

	if (sysctlbyname("kern.psz_test.result", NULL, &len, NULL, 0) == 0)
		return;
	if (modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading psz_tester failed: %s", strerror(errno));
}

static void
run(const char *node, int ms, char *result, size_t len)
{

	ATF_REQUIRE_EQ_MSG(sysctlbyname(node, NULL, NULL, &ms, sizeof(ms)), 0,
	    "%s: %s", node, strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("kern.psz_test.result", result, &len,
		NULL, 0), 0);
	printf("%s: %s\n", node, result);
}

ATF_TC(defer);
ATF_TC_HEAD(defer, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Deferred frees run only after readers are done, and all run");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(defer, tc)
{
	char result[256];

	load();
	run("kern.psz_test.run", 3000, result, sizeof(result));
	ATF_CHECK_MSG(strncmp(result, "ok ", 3) == 0, "%s", result);
	ATF_CHECK_MSG(strstr(result, " deferred=0 ") == NULL,
	    "nothing deferred: %s", result);
}

ATF_TC(early);
ATF_TC_HEAD(early, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Freeing without a grace period is caught by the same check");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(early, tc)
{
	char result[256];

	load();
	run("kern.psz_test.early", 3000, result, sizeof(result));
	ATF_CHECK_MSG(strstr(result, " bad=0 ") == NULL,
	    "a free without a grace period went unseen: %s", result);
}

ATF_TC(nogp);
ATF_TC_HEAD(nogp, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Batches run without the grace period are caught by the check");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(nogp, tc)
{
	char result[256];

	load();
	run("kern.psz_test.nogp", 3000, result, sizeof(result));
	if (strncmp(result, "skip", 4) == 0)
		atf_tc_skip("%s", result);
	ATF_CHECK_MSG(strstr(result, " bad=0 ") == NULL,
	    "batches without a grace period went unseen: %s", result);
}

ATF_TC(busy);
ATF_TC_HEAD(busy, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A second run while one is going is refused with EBUSY");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(busy, tc)
{
	char result[256];
	int ms = 2000, status;
	pid_t pid;

	load();
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		_exit(sysctlbyname("kern.psz_test.run", NULL, NULL, &ms,
		    sizeof(ms)) == 0 ? 0 : 1);
	}
	usleep(500000);		/* the child's run is going */
	ms = 100;
	ATF_CHECK_ERRNO(EBUSY, sysctlbyname("kern.psz_test.run", NULL, NULL,
	    &ms, sizeof(ms)) == -1);
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	ATF_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	run("kern.psz_test.run", 500, result, sizeof(result));
	ATF_CHECK_MSG(strncmp(result, "ok ", 3) == 0, "%s", result);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, defer);
	ATF_TP_ADD_TC(tp, early);
	ATF_TP_ADD_TC(tp, nogp);
	ATF_TP_ADD_TC(tp, busy);
	return atf_no_error();
}
