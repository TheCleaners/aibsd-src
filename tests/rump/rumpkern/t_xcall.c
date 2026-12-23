/*-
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

ATF_TC(highpri);
ATF_TC_HEAD(highpri, tc)
{

	atf_tc_set_md_var(tc, "descr", "High priority cross-calls get by "
	    "while a low priority one waits for a lock");
	atf_tc_set_md_var(tc, "timeout", "60");
}

ATF_TC_BODY(highpri, tc)
{

	RL(setenv("RUMP_NCPU", "4", 1));
	RZ(rump_init());

	rump_schedule();
	rumptest_xcall_highpri();	/* hangs or panics if it fails */
	rump_unschedule();
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, highpri);

	return atf_no_error();
}
