/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/types.h>

#include <stdlib.h>

#include <rump/rump.h>

#include <atf-c.h>

#include "h_macros.h"
#include "../kernspace/kernspace.h"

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

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, reclaim);
	ATF_TP_ADD_TC(tp, zero);
	ATF_TP_ADD_TC(tp, limit_lower);
	ATF_TP_ADD_TC(tp, limit_raise);
	ATF_TP_ADD_TC(tp, limit_cache);
	ATF_TP_ADD_TC(tp, limit_stress);

	return atf_no_error();
}
