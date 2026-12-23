/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/pset.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#define	PSIDFILE	"psid"

ATF_TC_WITH_CLEANUP(pset_take_cpu);
ATF_TC_HEAD(pset_take_cpu, tc)
{

	atf_tc_set_md_var(tc, "descr", "A processor set gets its only CPU, "
	    "and loses it, with a process bound to the set");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(pset_take_cpu, tc)
{
	psetid_t psid;
	pid_t pid;
	size_t len;
	FILE *fp;
	int i, ncpu, status, taken = 0;

	len = sizeof(ncpu);
	ATF_REQUIRE(sysctlbyname("hw.ncpu", &ncpu, &len, NULL, 0) == 0);
	if (ncpu < 2)
		atf_tc_skip("needs two CPUs");

	ATF_REQUIRE_MSG(pset_create(&psid) == 0, "pset_create: %s",
	    strerror(errno));
	ATF_REQUIRE((fp = fopen(PSIDFILE, "w")) != NULL);
	fprintf(fp, "%d\n", (int)psid);
	fclose(fp);

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		if (pset_bind(psid, P_PID, P_MYID, NULL) != 0)
			_exit(1);
		for (i = 0; i < 1000; i++)
			usleep(1000);
		_exit(0);
	}

	for (i = 0; i < ncpu; i++) {
		/* Not one that is offline or in some thread's affinity */
		if (pset_assign(psid, i, NULL) != 0)
			continue;
		taken++;
		usleep(20000);		/* the child runs there */
		ATF_CHECK_MSG(pset_assign(PS_NONE, i, NULL) == 0,
		    "CPU %d: %s", i, strerror(errno));
		usleep(5000);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK_EQ(status, 0);
	if (taken == 0)
		atf_tc_skip("no CPU could be assigned");
}
ATF_TC_CLEANUP(pset_take_cpu, tc)
{
	FILE *fp;
	int psid;

	if ((fp = fopen(PSIDFILE, "r")) == NULL)
		return;
	if (fscanf(fp, "%d", &psid) == 1)
		(void)pset_destroy(psid);
	fclose(fp);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, pset_take_cpu);

	return atf_no_error();
}
