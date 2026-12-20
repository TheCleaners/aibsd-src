/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * With _FORTIFY_SOURCE (this directory's CPPFLAGS), the checking
 * wrappers in <ssp/unistd.h> must not change what the functions'
 * names mean outside a call: their addresses are libc's own.
 */

#include <atf-c.h>
#include <dlfcn.h>
#include <unistd.h>

#define	SAME_ADDRESS(f)							\
	ATF_CHECK_MSG((void *)(f) == dlsym(RTLD_DEFAULT, #f),		\
	    "&" #f " %p, libc's %p", (void *)(f), dlsym(RTLD_DEFAULT, #f))

ATF_TC(fortified_addresses);
ATF_TC_HEAD(fortified_addresses, tc)
{
	atf_tc_set_md_var(tc, "descr", "The address of a fortified "
	    "function is the library function's");
}
ATF_TC_BODY(fortified_addresses, tc)
{

#if _FORTIFY_SOURCE == 0
	atf_tc_skip("built without _FORTIFY_SOURCE");
#endif
	SAME_ADDRESS(read);
	SAME_ADDRESS(readlink);
	SAME_ADDRESS(getcwd);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fortified_addresses);
	return atf_no_error();
}
