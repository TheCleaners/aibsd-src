/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What a failing ioctl(2) leaves in its argument, for native, 32-bit and
 * Linux programs (linux_ioctl_tester).  A Linux driver's ioctl writes to
 * the program itself, whether it then fails or not, and programs rely on
 * it: the time that is left of an interrupted wait, for one.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#define	MODULE_NAME	"linux_ioctl_tester"
#define	MODULE_PATH							\
	"/usr/tests/modules/" MODULE_NAME "/" MODULE_NAME ".kmod"

static int
newfd(const char *node, int to)
{
	size_t len = sizeof(int);
	int fd;

	ATF_REQUIRE_EQ_MSG(sysctlbyname(node, &fd, &len, NULL, 0), 0,
	    "%s: %s", node, strerror(errno));
	if (fd != to) {
		ATF_REQUIRE_EQ(dup2(fd, to), to);
		ATF_REQUIRE_EQ(close(fd), 0);
	}
	return to;
}

static void
run(const char *path)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	int status;
	pid_t pid;

	if (access(path, X_OK) != 0)
		atf_tc_skip("%s: %s", path, strerror(errno));
	if (strstr(path, "/linux/") != NULL) {
		modctl_load_t emul = { .ml_filename = "compat_linux" };

		(void)modctl(MODCTL_LOAD, &emul);
	}
	if (modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		newfd("kern.linux_ioctl_test.linuxfd", 3);
		newfd("kern.linux_ioctl_test.plainfd", 4);
		execl(path, path, "3", "4", NULL);
		_exit(errno == ENOEXEC ? 255 : 254);
	}
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	if (WIFEXITED(status) && WEXITSTATUS(status) == 255)
		atf_tc_skip("%s: no emulation", path);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "%s: status %#x", path, status);
}

static void
cleanup(void)
{
	char name[] = MODULE_NAME;

	(void)modctl(MODCTL_UNLOAD, name);
}

#define	TEST(name, path, what)						\
ATF_TC_WITH_CLEANUP(name);						\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", "What a failing ioctl leaves, "	\
	    "for a " what " program");					\
	atf_tc_set_md_var(tc, "require.user", "root");			\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	run(path);							\
}									\
ATF_TC_CLEANUP(name, tc)						\
{									\
	cleanup();							\
}

TEST(native, "/usr/tests/modules/h_linux_ioctl", "native")
TEST(compat32, "/usr/tests/modules/h_linux_ioctl32", "32-bit")
TEST(compat_linux, "/usr/tests/compat/linux/h_ioctl_fail", "Linux")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, native);
	ATF_TP_ADD_TC(tp, compat32);
	ATF_TP_ADD_TC(tp, compat_linux);
	return atf_no_error();
}
