/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/exec.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <err.h>
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

extern struct ps_strings *__ps_strings;

#define	ARGPAGES	512
#define	ROUNDS		100

/*
 * Read the arguments of whatever process *pidp names, over and over, as
 * ps(1) would.
 */
static void __dead
reader(volatile pid_t *pidp, size_t len)
{
	char *buf = malloc(len);

	if (buf == NULL)
		_exit(1);
	for (;;) {
		const pid_t pid = *pidp;
		const int mib[] = { CTL_KERN, KERN_PROC_ARGS, pid,
		    KERN_PROC_ARGV };
		size_t n = len;

		if (getppid() == 1)
			_exit(0);
		if (pid != 0)
			(void)sysctl(mib, __arraycount(mib), buf, &n, NULL, 0);
	}
}

ATF_TC_WITH_CLEANUP(args_read_meanwhile);
ATF_TC_HEAD(args_read_meanwhile, tc)
{
	atf_tc_set_md_var(tc, "descr", "A process whose arguments are read "
	    "while it dumps core leaves a core file all the same");
}
ATF_TC_BODY(args_read_meanwhile, tc)
{
	const size_t pgsz = sysconf(_SC_PAGESIZE), len = ARGPAGES * pgsz;
	volatile pid_t *pidp;
	struct rlimit rl;
	int status, missing = 0;
	pid_t child, rd;

	RL(getrlimit(RLIMIT_CORE, &rl));
	rl.rlim_cur = rl.rlim_max;
	RL(setrlimit(RLIMIT_CORE, &rl));
	if (rl.rlim_cur < 4 * len)
		atf_tc_skip("core files are limited to %ju bytes",
		    (uintmax_t)rl.rlim_cur);

	REQUIRE_LIBC(pidp = mmap(NULL, pgsz, PROT_READ|PROT_WRITE,
	    MAP_ANON|MAP_SHARED, -1, 0), MAP_FAILED);
	RL(rd = fork());
	if (rd == 0)
		reader(pidp, len);

	for (int i = 0; i < ROUNDS; i++) {
		RL(child = fork());
		if (child == 0) {
			/*
			 * One argument of many pages: the kernel reads it a
			 * page at a time, and each splits a map entry.
			 */
			static char *arg;

			arg = mmap(NULL, len, PROT_READ|PROT_WRITE,
			    MAP_ANON|MAP_PRIVATE, -1, 0);
			if (arg == MAP_FAILED)
				_exit(1);
			memset(arg, 'x', len - 1);
			__ps_strings->ps_argvstr = &arg;
			__ps_strings->ps_nargvstr = 1;
			*pidp = getpid();
			/* Not always at the same point of the reading. */
			for (volatile int d = i * 500; d > 0; d--)
				continue;
			(void)raise(SIGABRT);
			_exit(2);
		}
		RL(waitpid(child, &status, 0));
		*pidp = 0;
		ATF_REQUIRE_MSG(WIFSIGNALED(status) &&
		    WTERMSIG(status) == SIGABRT, "status 0x%x", status);
		if (!WCOREDUMP(status))
			missing++;
	}
	RL(kill(rd, SIGKILL));
	RL(waitpid(rd, &status, 0));
	ATF_CHECK_EQ_MSG(missing, 0, "%d of %d core files missing", missing,
	    ROUNDS);
}
ATF_TC_CLEANUP(args_read_meanwhile, tc)
{
	(void)unlink("t_coredump.core");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, args_read_meanwhile);

	return atf_no_error();
}
