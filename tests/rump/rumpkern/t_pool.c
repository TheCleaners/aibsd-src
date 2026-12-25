/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/types.h>
#include <sys/pool.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>

#include <atf-c.h>

#include "h_macros.h"
#include "../kernspace/kernspace.h"
#include "kernstat.h"

#define	PT_TC(tname, tdescr)						      \
ATF_TC(tname);								      \
ATF_TC_HEAD(tname, tc)							      \
{									      \
									      \
	atf_tc_set_md_var(tc, "descr", tdescr);				      \
	atf_tc_set_md_var(tc, "timeout", "60");				      \
}									      \
									      \
ATF_TC_BODY(tname, tc)							      \
{									      \
									      \
	setenv("RUMP_NCPU", "4", 0);					      \
	rump_init();							      \
									      \
	rump_schedule();						      \
	rumptest_pool(#tname);						      \
	rump_unschedule();						      \
}

PT_TC(reclaim, "Draining a pool gives back the pages that only its cache "
    "kept")
PT_TC(zero, "PR_ZERO holds for an object from the cache too")
PT_TC(limit_lower, "With the limit lowered below what is in use, no item is "
    "had until enough have come back")
PT_TC(limit_raise, "Those who wait at the limit go on when it is raised")
PT_TC(limit_cache, "At the limit, the objects in the caches of other CPUs "
    "are found, and one put into a cache wakes who waits")
PT_TC(limit_stress, "More threads than the limit has objects: all get one "
    "in the end")

ATF_TC(sysctl_short);
ATF_TC_HEAD(sysctl_short, tc)
{

	atf_tc_set_md_var(tc, "descr", "sysctl kern.pool with a buffer that "
	    "is too small fails with ENOMEM and fills it");
}

ATF_TC_BODY(sysctl_short, tc)
{
	struct pool_sysctl *p;
	int mib[2];
	size_t len, n;

	rump_init();
	kern_node("pool", mib);

	RL(rump_sys___sysctl(mib, 2, NULL, &len, NULL, 0));
	n = len / sizeof(*p);
	ATF_REQUIRE(n > 4);
	p = calloc(n + 10, sizeof(*p));
	ATF_REQUIRE(p != NULL);

	len = 3 * sizeof(*p) + 1;
	ATF_CHECK_ERRNO(ENOMEM, rump_sys___sysctl(mib, 2, p, &len, NULL,
	    0) == -1);
	ATF_CHECK(p[2].pr_wchan[0] != '\0');
	ATF_CHECK(p[3].pr_wchan[0] == '\0');

	len = (n + 10) * sizeof(*p);
	RL(rump_sys___sysctl(mib, 2, p, &len, NULL, 0));
	ATF_CHECK(len >= n * sizeof(*p));
	free(p);
}

ATF_TC(counters);
ATF_TC_HEAD(counters, tc)
{

	atf_tc_set_md_var(tc, "descr", "kern.poolstat tells what was done");
}

ATF_TC_BODY(counters, tc)
{
	struct pool_stat ps;
	uint64_t g;
	size_t len;
	int mib[2], on = 1, bad = 2;
	char *buf;

#define	STAT(name)							      \
	kern_record("poolstat", name, offsetof(struct pool_stat, ps_name),    \
	    &ps, sizeof(ps))

	setenv("RUMP_NCPU", "4", 1);
	rump_init();
	kern_node("poolsample", mib);
	ATF_CHECK_ERRNO(EINVAL, rump_sys___sysctl(mib, 2, NULL, NULL, &bad,
	    sizeof(bad)) == -1);
	RL(rump_sys___sysctl(mib, 2, NULL, NULL, &on, sizeof(on)));

	rump_schedule();
	rumptest_pool("counters");
	rump_unschedule();

	STAT("ptcount");
	g = ps.ps_groupsize;
	ATF_REQUIRE(g > 0);
	ATF_CHECK(ps.ps_size >= 64);
	ATF_CHECK_EQ(ps.ps_get_pool, 4 * g);
	ATF_CHECK_EQ(ps.ps_put_pool, 0);
	ATF_CHECK_EQ(ps.ps_puts, 4 * g);
	ATF_CHECK_EQ(ps.ps_gets, g + 1);
	/* A CPU keeps two groups; two went to the global list and back. */
	ATF_CHECK_EQ(ps.ps_put_depot, 2);
	ATF_CHECK_EQ(ps.ps_get_depot, 2);
	ATF_CHECK_EQ(ps.ps_from_cpu, 2);
	ATF_CHECK_EQ(ps.ps_from_llc, 0);
	ATF_CHECK_EQ(ps.ps_depotobj, 0);
	ATF_CHECK_EQ(ps.ps_cpuobj, 3 * g - 1);
	ATF_CHECK_EQ(ps.ps_nout, 4 * g);
	/* The second CPU put 4 groups and got none. */
	ATF_CHECK_EQ(ps.ps_putmore, 4 * g);
	ATF_CHECK_EQ(ps.ps_asked, 30 * (g + 1));

	STAT("ptshort");
	ATF_CHECK_EQ(ps.ps_npagealloc, 2);
	ATF_CHECK_EQ(ps.ps_npagefree, 1);
	ATF_CHECK_EQ(ps.ps_nshort, 1);
	ATF_CHECK_EQ(ps.ps_nagain, 1);
	ATF_CHECK_EQ(ps.ps_asked, 0);

	STAT("ptcross");
	ATF_CHECK(ps.ps_nsample > 0);
	ATF_CHECK_EQ(ps.ps_xcpu, ps.ps_nsample);
	STAT("ptstay");
	ATF_CHECK(ps.ps_nsample > 0);
	ATF_CHECK_EQ(ps.ps_xcpu, 0);

	/* Too small a buffer: whole records only, and ENOMEM. */
	kern_node("poolstat", mib);
	len = 3 * sizeof(ps) + 1;
	buf = calloc(1, len);
	ATF_REQUIRE(buf != NULL);
	ATF_CHECK_ERRNO(ENOMEM, rump_sys___sysctl(mib, 2, buf, &len, NULL,
	    0) == -1);
	ATF_CHECK_EQ(buf[3 * sizeof(ps)], 0);
	free(buf);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, reclaim);
	ATF_TP_ADD_TC(tp, zero);
	ATF_TP_ADD_TC(tp, limit_lower);
	ATF_TP_ADD_TC(tp, limit_raise);
	ATF_TP_ADD_TC(tp, limit_cache);
	ATF_TP_ADD_TC(tp, limit_stress);
	ATF_TP_ADD_TC(tp, sysctl_short);
	ATF_TP_ADD_TC(tp, counters);

	return atf_no_error();
}
