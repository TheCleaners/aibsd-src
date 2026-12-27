/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Tests of the drm2 Linux xarray emulation and static initialization.
 * The tests run inside the rump kernel (liblinux/linux_xarray_test.c);
 * this program calls them and reports.
 */

#include <sys/cdefs.h>

#include <atf-c.h>

#include <rump/rump.h>

#include "liblinux/drm_linux_tests.h"

static void
run(const char *(*test)(void))
{
	const char *msg;

	rump_init();
	rump_schedule();
	msg = (*test)();
	rump_unschedule();
	ATF_REQUIRE_MSG(msg == NULL, "%s", msg);
}

#define	TC(name, descr)							      \
	ATF_TC(name);							      \
	ATF_TC_HEAD(name, tc)						      \
	{								      \
		atf_tc_set_md_var(tc, "descr", descr);			      \
	}								      \
	ATF_TC_BODY(name, tc)						      \
	{								      \
		run(rumpns_drm_linux_test_##name);			      \
	}

TC(xa_basic, "store, load, replace, erase, empty")
TC(xa_load_under_lock,
    "xa_load/__xa_store/__xa_erase while the caller holds xa_lock")
TC(xa_alloc_limits, "xa_alloc fills a range, then EBUSY; ids are reused")
TC(xa_iterate, "iteration order, inclusive max, no wraparound at ULONG_MAX")
TC(xa_static, "DEFINE_XARRAY_ALLOC after LINUX_STATIC_INIT_RUN, twice")
TC(xa_ops, "cmpxchg, insert, extract, cyclic allocation, the free slot")
TC(xa_reserve, "storing NULL erases or, in allocating arrays, reserves")
TC(xa_destroy_reuse, "xa_destroy, idr_destroy, ida_destroy: empty, still usable")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, xa_basic);
	ATF_TP_ADD_TC(tp, xa_load_under_lock);
	ATF_TP_ADD_TC(tp, xa_alloc_limits);
	ATF_TP_ADD_TC(tp, xa_iterate);
	ATF_TP_ADD_TC(tp, xa_static);
	ATF_TP_ADD_TC(tp, xa_ops);
	ATF_TP_ADD_TC(tp, xa_reserve);
	ATF_TP_ADD_TC(tp, xa_destroy_reuse);

	return atf_no_error();
}
