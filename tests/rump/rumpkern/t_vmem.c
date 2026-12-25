/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/types.h>

#include <stddef.h>
#include <stdlib.h>

#include <rump/rump.h>

#include <atf-c.h>

#include "h_macros.h"
#include "../kernspace/kernspace.h"
#include "kernstat.h"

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

ATF_TC(counters);
ATF_TC_HEAD(counters, tc)
{

	atf_tc_set_md_var(tc, "descr", "kern.vmemstat tells what was done");
}

ATF_TC_BODY(counters, tc)
{
	struct vmem_stat vs;
	struct kmem_stat ks;
	size_t len;
	int mib[2];

	rump_init();
	rump_schedule();
	rumptest_vmem("counters");
	rump_unschedule();

	kern_record("vmemstat", "counters",
	    offsetof(struct vmem_stat, vs_name), &vs, sizeof(vs));
	ATF_CHECK_EQ(vs.vs_quantum, 0x1000);
	ATF_CHECK_EQ(vs.vs_size, 0x8000);
	ATF_CHECK_EQ(vs.vs_inuse, 0x5000);
	ATF_CHECK_EQ(vs.vs_nalloc, 9);
	ATF_CHECK_EQ(vs.vs_nfail, 1);
	ATF_CHECK_EQ(vs.vs_nfree, 4);
	ATF_CHECK_EQ(vs.vs_nimport, 0);
	ATF_CHECK_EQ(vs.vs_nsleep, 0);
	ATF_CHECK_EQ(vs.vs_maxstep, 4);
	ATF_CHECK_EQ(vs.vs_nstep, 8 + 4);

	kern_node("kmemstat", mib);
	len = sizeof(ks);
	RL(rump_sys___sysctl(mib, 2, &ks, &len, NULL, 0));
	ATF_CHECK_EQ(len, sizeof(ks));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fit_end);
	ATF_TP_ADD_TC(tp, destroy);
	ATF_TP_ADD_TC(tp, huge);
	ATF_TP_ADD_TC(tp, qcache);
	ATF_TP_ADD_TC(tp, counters);

	return atf_no_error();
}
