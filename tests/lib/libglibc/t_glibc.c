/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <atf-c.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static void *
load(const atf_tc_t *tc, const char *name, int mode)
{
	char path[PATH_MAX];

	(void)snprintf(path, sizeof(path), "%s/%s",
	    atf_tc_get_config_var(tc, "srcdir"), name);
	return dlopen(path, mode);
}

static void
run(const atf_tc_t *tc, const char *name)
{
	const char *(*test)(void), *msg;
	void *h;

	h = load(tc, "libh_linux.so", RTLD_NOW);
	ATF_REQUIRE_MSG(h != NULL, "%s", dlerror());
	test = (const char *(*)(void))dlsym(h, name);
	ATF_REQUIRE_MSG(test != NULL, "%s", dlerror());
	msg = (*test)();
	ATF_CHECK_MSG(msg == NULL, "%s", msg);
}

#define	TEST(name, text)						\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
									\
	atf_tc_set_md_var(tc, "descr", "In a Linux library: " text);	\
}									\
ATF_TC_BODY(name, tc)							\
{									\
									\
	run(tc, "test_" #name);						\
}

TEST(start, "constructors, variables, and dlsym(3)")
TEST(files, "files, and what stat(2) and readdir(3) say of them")
TEST(memory, "mmap(2) and madvise(2)")
TEST(signals, "numbers of signals, sigaction(2), masks")
TEST(threads, "pthread(3), thread-local variables, the stack's guard")
TEST(net, "socket(2) and addresses")
TEST(unixname, "names of local sockets that aren't files")
TEST(misc, "sysconf(3), syscall(2), <ctype.h>, printf(3)")

ATF_TC(missing);
ATF_TC_HEAD(missing, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "A function that isn't there is called by its name");
}
ATF_TC_BODY(missing, tc)
{
	int (*fn)(void);
	const char *msg;
	void *h;

	h = load(tc, "libh_missing.so", RTLD_NOW);
	ATF_REQUIRE(h == NULL);
	msg = dlerror();
	ATF_REQUIRE(msg != NULL);
	ATF_CHECK_MSG(strstr(msg, "no_such_function_of_glibc") != NULL,
	    "%s", msg);

	/* The rest can be used. */
	h = load(tc, "libh_missing.so", RTLD_LAZY);
	ATF_REQUIRE_MSG(h != NULL, "%s", dlerror());
	fn = (int (*)(void))dlsym(h, "get_errno");
	ATF_REQUIRE(fn != NULL);
	/* It has an errno of its own. */
	errno = 1234;
	ATF_CHECK_EQ((*fn)(), 0);
	ATF_CHECK_EQ(errno, 1234);
}

ATF_TC(hidden);
ATF_TC_HEAD(hidden, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Programs of ours see nothing of the stand-in for glibc");
}
ATF_TC_BODY(hidden, tc)
{
	void *before = dlsym(RTLD_DEFAULT, "open"), *h;

	ATF_REQUIRE(dlsym(RTLD_DEFAULT, "__errno_location") == NULL);
	h = load(tc, "libh_linux.so", RTLD_NOW | RTLD_GLOBAL);
	ATF_REQUIRE_MSG(h != NULL, "%s", dlerror());
	ATF_CHECK(dlsym(RTLD_DEFAULT, "test_files") != NULL);
	ATF_CHECK(dlsym(RTLD_DEFAULT, "__errno_location") == NULL);
	ATF_CHECK_EQ(dlsym(RTLD_DEFAULT, "open"), before);
	ATF_CHECK_EQ(dlsym(h, "open"), before);

	/* librt.so.1 is ours, though there is one of that name loaded. */
	h = dlopen("librt.so.1", RTLD_NOW);
	ATF_REQUIRE_MSG(h != NULL, "%s", dlerror());
	ATF_CHECK(dlsym(h, "aio_read") != NULL);
	ATF_CHECK(dlsym(h, "__errno_location") == NULL);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, start);
	ATF_TP_ADD_TC(tp, files);
	ATF_TP_ADD_TC(tp, memory);
	ATF_TP_ADD_TC(tp, signals);
	ATF_TP_ADD_TC(tp, threads);
	ATF_TP_ADD_TC(tp, net);
	ATF_TP_ADD_TC(tp, unixname);
	ATF_TP_ADD_TC(tp, misc);
	ATF_TP_ADD_TC(tp, missing);
	ATF_TP_ADD_TC(tp, hidden);

	return atf_no_error();
}
