/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/wait.h>

#include <atf-c.h>
#include <dlfcn.h>
#include <unistd.h>

#include "h_macros.h"

#define	DSO	"libh_helper_fork_dso.so"

static void
check_child(pid_t pid)
{
	int status;

	RL(waitpid(pid, &status, 0));
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "wait status of the child: %#x", status);
}

/*
 * Load the object, whose constructor forks.  The child checks that it can
 * go on using the dynamic linker, and is gone when this returns.
 */
static void *
load(void)
{
	void *handle;
	pid_t *pidp;

	handle = dlopen(DSO, RTLD_NOW);
	if (handle == NULL)
		atf_tc_fail("dlopen: %s", dlerror());
	pidp = dlsym(handle, "fork_init_pid");
	if (pidp == NULL)
		atf_tc_fail("dlsym: %s", dlerror());
	if (*pidp == 0)
		_exit(dlclose(handle) == 0 ? 0 : 1);
	RL(*pidp);
	check_child(*pidp);
	return handle;
}

ATF_TC(init);
ATF_TC_HEAD(init, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "A constructor can fork, and the child returns from it");
}
ATF_TC_BODY(init, tc)
{

	ATF_CHECK_EQ(dlclose(load()), 0);
}

ATF_TC(fini);
ATF_TC_HEAD(fini, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "A destructor can fork, and the child returns from it");
}
ATF_TC_BODY(fini, tc)
{
	void *handle = load();
	pid_t pid = -1, **pidpp;
	int error;

	pidpp = dlsym(handle, "fork_fini_pidp");
	if (pidpp == NULL)
		atf_tc_fail("dlsym: %s", dlerror());
	*pidpp = &pid;
	error = dlclose(handle);
	if (pid == 0)
		_exit(error == 0 ? 0 : 1);
	ATF_CHECK_EQ(error, 0);
	RL(pid);
	check_child(pid);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, init);
	ATF_TP_ADD_TC(tp, fini);
	return atf_no_error();
}
