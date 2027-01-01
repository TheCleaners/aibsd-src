/*-
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Linux has signals 1 to 64: each one that can be blocked can be sent, seen
 * pending and taken, and the taking tells its Linux number.  This checks the
 * ones that the kernel has a signal of its own for; h_sigmissing the rest.
 * Exits with the number of the first signal that fails, or 100.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>

#define	P(x)		((register_t)(x))
#define	CHECK(x, s)	do {						\
	if (!(x))							\
		exit(s);						\
} while (0)

static bool
wanted(int s)
{
	/* SIGSTKFLT and the last two real time signals */
	const bool missing = s == 16 || s >= 63;

#ifdef MISSING
	return missing;
#else
	return !missing;
#endif
}

void __attribute__((__force_align_arg_pointer__))
_start(void)
{
	static long long now[2];
	static unsigned long set, pending, info[16];
	const int pid = syscall(LINUX_SYS_getpid);

	CHECK(pid > 0, 100);
	for (int s = 1; s <= 64; s++) {
		/* SIGKILL and SIGSTOP cannot be blocked */
		if (s == 9 || s == 19 || !wanted(s))
			continue;
		set = 1UL << (s - 1);
		CHECK(syscall(LINUX_SYS_rt_sigprocmask, 0 /* SIG_BLOCK */,
		    P(&set), 0, 8) == 0, s);
		CHECK(syscall(LINUX_SYS_kill, pid, s) == 0, s);
		pending = 0;
		CHECK(syscall(LINUX_SYS_rt_sigpending, P(&pending), 8) == 0, s);
		CHECK((pending & set) != 0, s);
		info[0] = 0;
		CHECK(syscall(LINUX_SYS_rt_sigtimedwait, P(&set), P(info),
		    P(now), 8) == s, s);
		CHECK((int)info[0] == s, s);
	}
	exit(0);
}
