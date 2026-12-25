/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <dlfcn.h>

ATF_TC(textrel);
ATF_TC_HEAD(textrel, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Open a library with relocations in a read-only segment that is "
	    "not its first");
}
ATF_TC_BODY(textrel, tc)
{
	void *handle;
	int (*f)(void);

	handle = dlopen("libh_helper_textrel.so", RTLD_LAZY | RTLD_LOCAL);
	ATF_REQUIRE_MSG(handle != NULL, "%s", dlerror());
	f = (int (*)(void))dlsym(handle, "textrel_get");
	ATF_REQUIRE_MSG(f != NULL, "%s", dlerror());
	ATF_CHECK_EQ((*f)(), 42);
	ATF_CHECK_EQ_MSG(dlclose(handle), 0, "%s", dlerror());
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, textrel);

	return atf_no_error();
}
