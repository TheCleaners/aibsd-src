/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/types.h>

#include <stdlib.h>
#include <string.h>

#include <rump/rump.h>

#include <atf-c.h>

#include "h_macros.h"
#include "../kernspace/kernspace.h"

#define	KT_TC(tname, tdescr)						      \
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
	if (strcmp(#tname, "canfail") == 0)				      \
		setenv("RUMP_MEMLIMIT", "64m", 1);			      \
	rump_init();							      \
									      \
	rump_schedule();						      \
	rumptest_kmem(#tname);						      \
	rump_unschedule();						      \
}

KT_TC(huge_kmem, "kmem_alloc(9) refuses sizes close to the largest number")
KT_TC(huge_malloc, "malloc(9) refuses sizes close to the largest number")
KT_TC(canfail, "With KM_CANFAIL more than there is is refused, not waited for")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, huge_kmem);
	ATF_TP_ADD_TC(tp, huge_malloc);
	ATF_TP_ADD_TC(tp, canfail);

	return atf_no_error();
}
