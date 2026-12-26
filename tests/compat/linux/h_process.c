/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What a Linux program can ask and set about itself: limits, capabilities,
 * scheduling, usage.
 * Exits with the line of the first check that fails.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>
#include <compat/linux/common/linux_errno.h>
#include <compat/linux/common/linux_fcntl.h>

#define	CHECK(x)	do {						\
	if (!(x))							\
		exit(__LINE__);						\
} while (0)
#define	OK(x)		CHECK((x) == 0)
#define	FAILS(e, x)	CHECK((x) == -1 && errno == (e))
#define	P(x)		((register_t)(x))

#define	prctl(c, a)	syscall(LINUX_SYS___prctl, c, P(a), 0, 0, 0)

struct rlim { unsigned long cur, max; };
struct cap { unsigned effective, permitted, inheritable; };

static void
limits(void)
{
	struct rlim rl, rl2;
	int i;

	for (i = 0; i < 16; i++) {
		OK(syscall(LINUX_SYS_prlimit64, 0, i, 0, P(&rl)));
		CHECK(rl.cur <= rl.max);
		OK(syscall(LINUX_SYS_getrlimit, i, P(&rl2)));
		CHECK(rl2.cur == rl.cur && rl2.max == rl.max);
		OK(syscall(LINUX_SYS_prlimit64, 0, i, P(&rl), 0));
	}
	FAILS(LINUX_EINVAL, syscall(LINUX_SYS_prlimit64, 0, 16, 0, P(&rl)));
	rl.cur = 2;
	rl.max = 1;
	FAILS(LINUX_EINVAL, syscall(LINUX_SYS_prlimit64, 0, 14, P(&rl), 0));
}

static void
capabilities(void)
{
	struct { unsigned version; int pid; } hdr = { 0x20080522, 0 };
	struct cap cap[2];
	const bool root = syscall(LINUX_SYS_geteuid) == 0;

	OK(syscall(LINUX_SYS_capget, P(&hdr), P(cap)));
	CHECK((cap[0].effective != 0) == root);
	CHECK(cap[0].effective == cap[0].permitted);
	OK(syscall(LINUX_SYS_capset, P(&hdr), P(cap)));
	cap[0].effective ^= 1;
	FAILS(LINUX_EPERM, syscall(LINUX_SYS_capset, P(&hdr), P(cap)));
	hdr.version = 1;
	FAILS(LINUX_EINVAL, syscall(LINUX_SYS_capget, P(&hdr), P(cap)));
	CHECK(hdr.version == 0x20080522);
}

static void
controls(void)
{
	int v = 1;

	CHECK(prctl(3, 0) == 1);	/* PR_GET_DUMPABLE */
	OK(prctl(2, &v));		/* PR_GET_PDEATHSIG */
	CHECK(v == 0);
	CHECK(prctl(23, 0) == 1);	/* PR_CAPBSET_READ */
	FAILS(LINUX_EINVAL, prctl(23, 64));
	FAILS(LINUX_EINVAL, prctl(9999, 0));
	/* What we can't promise must fail: PR_SET_NO_NEW_PRIVS, _PDEATHSIG */
	FAILS(LINUX_EINVAL, prctl(38, 1));
	FAILS(LINUX_EINVAL, prctl(1, 9));
}

static void
threads(void)
{
	static int page[1024] __aligned(4096);
	struct { long sec, usec; } ru[2 + 14];
	long ts[2], cmds;
	int prio;

	/* SCHED_BATCH and SCHED_IDLE */
	for (int i = 3; i <= 5; i += 2) {
		OK(syscall(LINUX_SYS_sched_get_priority_max, i));
		prio = 0;
		OK(syscall(LINUX_SYS_sched_setscheduler, 0, i, P(&prio)));
		prio = 1;
		FAILS(LINUX_EINVAL,
		    syscall(LINUX_SYS_sched_setscheduler, 0, i, P(&prio)));
	}
	FAILS(LINUX_EINVAL, syscall(LINUX_SYS_sched_get_priority_max, 99));

	OK(syscall(LINUX_SYS_getrusage, 1, P(ru)));	/* RUSAGE_THREAD */
	CHECK(ru[0].usec >= 0 && ru[0].usec < 1000000);
	CHECK(ru[1].usec >= 0 && ru[1].usec < 1000000);
	FAILS(LINUX_EINVAL, syscall(LINUX_SYS_getrusage, 2, P(ru)));

	OK(syscall(LINUX_SYS_clock_gettime, 11, P(ts)));	/* TAI */

	CHECK((cmds = syscall(LINUX_SYS_membarrier, 0, 0, 0)) > 0);
	for (int i = 16; i > 0; i /= 2)
		if ((cmds & i) != 0)
			OK(syscall(LINUX_SYS_membarrier, i, 0, 0));
	FAILS(LINUX_EINVAL, syscall(LINUX_SYS_membarrier, 1 << 20, 0, 0));

	OK(syscall(LINUX_SYS_mlock2, P(page), 4096, 0));
	OK(syscall(LINUX_SYS_mlock2, P(page), 4096, 1));
	FAILS(LINUX_EINVAL, syscall(LINUX_SYS_mlock2, P(page), 4096, 2));
	OK(syscall(LINUX_SYS_munlock, P(page), 4096));
}

void __attribute__((__force_align_arg_pointer__))
_start(void)
{

	limits();
	capabilities();
	controls();
	threads();
	exit(0);
}
