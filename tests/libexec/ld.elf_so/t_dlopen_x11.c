/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <dlfcn.h>
#include <string.h>
#include <unistd.h>

/*
 * The X libraries' directory is on the default search path, after the
 * system's: a program with no run path opens an X library by name.
 */

#define	X11_LIB		"libX11.so"
#define	X11_LIB_PATH	"/usr/X11R7/lib/" X11_LIB

ATF_TC(dlopen_x11_by_name);
ATF_TC_HEAD(dlopen_x11_by_name, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a library in the X directory is found by name without a run path");
}

ATF_TC_BODY(dlopen_x11_by_name, tc)
{
	void *handle;

	if (access(X11_LIB_PATH, R_OK) == -1)
		atf_tc_skip("no X libraries installed");

	handle = dlopen(X11_LIB, RTLD_LAZY);
	ATF_REQUIRE_MSG(handle != NULL, "dlopen(%s): %s", X11_LIB, dlerror());
	ATF_CHECK(dlsym(handle, "XOpenDisplay") != NULL);
	ATF_CHECK_EQ(dlclose(handle), 0);
}

ATF_TC(dlopen_system_first);
ATF_TC_HEAD(dlopen_system_first, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the system directory is searched before the X directory");
}

ATF_TC_BODY(dlopen_system_first, tc)
{
	void *handle;
	Dl_info info;
	void *sym;

	handle = dlopen("libm.so", RTLD_LAZY);
	ATF_REQUIRE_MSG(handle != NULL, "dlopen(libm.so): %s", dlerror());
	sym = dlsym(handle, "cos");
	ATF_REQUIRE(sym != NULL);
	ATF_REQUIRE(dladdr(sym, &info) != 0);
	ATF_CHECK_MSG(strncmp(info.dli_fname, "/usr/lib/", 9) == 0 ||
	    strncmp(info.dli_fname, "/lib/", 5) == 0,
	    "libm.so came from %s", info.dli_fname);
	ATF_CHECK_EQ(dlclose(handle), 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, dlopen_x11_by_name);
	ATF_TP_ADD_TC(tp, dlopen_system_first);
	return atf_no_error();
}
