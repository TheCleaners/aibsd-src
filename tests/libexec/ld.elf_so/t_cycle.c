/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The libraries cycle_a and cycle_b need each other, and cycle_user
 * needs both.  This is compiled twice: t_cycle_startup is linked to
 * cycle_a, so that the cycle is there from the start.
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <dlfcn.h>

#ifdef STARTUP
int	cycle_ab(void);
#endif

static int
call_user(void *handle)
{
	int (*f)(void);

	f = (int (*)(void))dlsym(handle, "cycle_user");
	ATF_REQUIRE_MSG(f != NULL, "%s", dlerror());
	return (*f)();
}

ATF_TC(dlopen);
ATF_TC_HEAD(dlopen, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Open and close a library that needs two that need each other");
}
ATF_TC_BODY(dlopen, tc)
{
	void *handle;

#ifdef STARTUP
	ATF_REQUIRE_EQ(cycle_ab(), 3);
#endif
	for (int i = 0; i < 2; i++) {
		handle = dlopen("libh_helper_cycle_user.so",
		    RTLD_NOW | RTLD_LOCAL);
		ATF_REQUIRE_MSG(handle != NULL, "%s", dlerror());
		ATF_CHECK_EQ(call_user(handle), 31);
		ATF_CHECK_EQ_MSG(dlclose(handle), 0, "%s", dlerror());
	}
}

ATF_TC(nodelete);
ATF_TC_HEAD(nodelete, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "RTLD_NODELETE keeps a library and two that need each other");
}
ATF_TC_BODY(nodelete, tc)
{
	void *handle;
	int (*f)(void);

#ifdef STARTUP
	ATF_REQUIRE_EQ(cycle_ab(), 3);
#endif
	handle = dlopen("libh_helper_cycle_user.so",
	    RTLD_LAZY | RTLD_LOCAL | RTLD_NODELETE);
	ATF_REQUIRE_MSG(handle != NULL, "%s", dlerror());
	f = (int (*)(void))dlsym(handle, "cycle_user");
	ATF_REQUIRE_MSG(f != NULL, "%s", dlerror());
	ATF_CHECK_EQ_MSG(dlclose(handle), 0, "%s", dlerror());

	/* The first call, which binds what the library calls. */
	ATF_CHECK_EQ((*f)(), 31);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, dlopen);
	ATF_TP_ADD_TC(tp, nodelete);

	return atf_no_error();
}
