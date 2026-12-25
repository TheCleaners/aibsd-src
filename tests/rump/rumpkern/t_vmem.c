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

#define	VM_TC(tname, tdescr)						      \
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
	rump_init();							      \
									      \
	rump_schedule();						      \
	rumptest_vmem(#tname);						      \
	rump_unschedule();						      \
}

VM_TC(fit_end, "An alignment whose next multiple is past the end of the "
    "address space has no place in an arena that ends there")
VM_TC(destroy, "Destroying an arena gives back all the memory it took")
VM_TC(huge, "A size that cannot be rounded up is refused")
VM_TC(qcache, "An arena with quantum caches gives and takes back")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fit_end);
	ATF_TP_ADD_TC(tp, destroy);
	ATF_TP_ADD_TC(tp, huge);
	ATF_TP_ADD_TC(tp, qcache);

	return atf_no_error();
}
