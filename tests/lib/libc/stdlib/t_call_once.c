/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * C23 7.24 declares call_once, once_flag and ONCE_FLAG_INIT in
 * <stdlib.h>.  This program includes only <stdlib.h> for them and is
 * not linked with libpthread, so call_once must come from libc; it is
 * also built statically (t_call_once_static).
 */

#define	_ISOC23_SOURCE
#include <atf-c.h>
#include <stdlib.h>

static int runs_a, runs_b;
static once_flag flag_a = ONCE_FLAG_INIT;

static void
run_a(void)
{
	runs_a++;
}

static void
run_b(void)
{
	runs_b++;
}

ATF_TC_WITHOUT_HEAD(once);
ATF_TC_BODY(once, tc)
{
	once_flag flag_b = ONCE_FLAG_INIT;

	for (int i = 0; i < 3; i++) {
		call_once(&flag_a, run_a);
		call_once(&flag_b, run_b);
	}
	ATF_CHECK_EQ(runs_a, 1);
	ATF_CHECK_EQ(runs_b, 1);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, once);

	return atf_no_error();
}
