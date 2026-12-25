/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * kern.progress, kern.proc_progress: what programs got done, as the CPU
 * counted it.
 */

#include <sys/param.h>
#include <sys/progress.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <pwd.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"

#define	SAVED	"progress.saved"

static int
progress(pid_t pid, struct progress *pg)
{
	int mib[CTL_MAXNAME];
	size_t miblen = __arraycount(mib) - 1, len = sizeof(*pg);

	RL(sysctlnametomib("kern.proc_progress", mib, &miblen));
	mib[miblen] = pid;
	return sysctl(mib, miblen + 1, pg, &len, NULL, 0);
}

static void
measure(void)
{
	int on = 1, old;
	size_t len = sizeof(old);
	FILE *f;

	RL(sysctlbyname("kern.progress", &old, &len, NULL, 0));
	REQUIRE_LIBC(f = fopen(SAVED, "w"), NULL);
	fprintf(f, "%d\n", old);
	fclose(f);
	if (sysctlbyname("kern.progress", NULL, NULL, &on, sizeof(on)) == -1) {
		ATF_REQUIRE_MSG(errno == EOPNOTSUPP, "%s", strerror(errno));
		atf_tc_skip("this CPU doesn't count, or a hypervisor hides it");
	}
}

static void
restore(void)
{
	FILE *f = fopen(SAVED, "r");
	int old;

	if (f != NULL && fscanf(f, "%d", &old) == 1)
		(void)sysctlbyname("kern.progress", NULL, NULL, &old,
		    sizeof(old));
}

static double
now(void)
{
	struct timespec ts;

	RL(clock_gettime(CLOCK_MONOTONIC, &ts));
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

/* Many instructions a cycle: they don't wait for each other. */
static void
easy(double secs)
{
	const double end = now() + secs;
	volatile unsigned sink;
	unsigned a = 1, b = 2, c = 3;

	while (now() < end) {
		for (unsigned i = 0; i < 100000; i++) {
			a += i;
			b ^= i;
			c -= i;
			__asm volatile("" : "+r"(a), "+r"(b), "+r"(c));
		}
	}
	sink = a + b + c;
	(void)sink;
}

/* Few: each waits for a division. */
static void
hard(double secs)
{
	const double end = now() + secs;
	volatile double sink;
	double a = 1e300;

	while (now() < end) {
		for (unsigned i = 0; i < 100000; i++) {
			a = 1.7 / a;
			__asm volatile("" : "+m"(a));
		}
	}
	sink = a;
	(void)sink;
}

ATF_TC_WITH_CLEANUP(rate);
ATF_TC_HEAD(rate, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Instructions a cycle show what a program is like");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(rate, tc)
{
	struct progress a, b, c;
	double e, h;

	measure();
	RL(progress(getpid(), &a));
	easy(1);
	RL(progress(getpid(), &b));
	hard(1);
	RL(progress(getpid(), &c));

	ATF_REQUIRE_MSG(b.pg_act > a.pg_act && c.pg_act > b.pg_act &&
	    b.pg_ref > a.pg_ref && c.pg_ref > b.pg_ref, "nothing measured");
	e = (double)(b.pg_ins - a.pg_ins) / (b.pg_act - a.pg_act);
	h = (double)(c.pg_ins - b.pg_ins) / (c.pg_act - b.pg_act);
	printf("easy %.2f, hard %.2f instructions a cycle\n", e, h);
	ATF_CHECK_MSG(e > 0.5 && e < 16, "easy: %f", e);
	ATF_CHECK_MSG(h > 0.01 && h < e / 1.5, "hard: %f, easy: %f", h, e);
}
ATF_TC_CLEANUP(rate, tc)
{

	restore();
}

/* As good as every access misses all caches and waits for the last one. */
static void
far(const size_t *next, double secs)
{
	const double end = now() + secs;
	volatile size_t sink;
	size_t i = 0;

	while (now() < end) {
		for (unsigned k = 0; k < 10000; k++)
			i = next[i * (64 / sizeof(*next))];
	}
	sink = i;
	(void)sink;
}

ATF_TC_WITH_CLEANUP(memory);
ATF_TC_HEAD(memory, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "What comes from memory is counted, if the CPU can");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "require.memory", "700m");
}
ATF_TC_BODY(memory, tc)
{
	const size_t n = (size_t)512 << 20 >> 6, step = 64 / sizeof(size_t);
	struct progress a, b, c;
	double e, f;
	size_t *next;

	/* One cycle through all lines: the step has no factor in common. */
	REQUIRE_LIBC(next = malloc(n * 64), NULL);
	for (size_t i = 0, k = 0; i < n; i++) {
		const size_t to = (k + ((n / 8 * 5 - 987653) | 1)) % n;

		next[k * step] = to;
		k = to;
	}

	measure();
	RL(progress(getpid(), &a));
	easy(1);
	RL(progress(getpid(), &b));
	far(next, 1);
	RL(progress(getpid(), &c));
	free(next);

	ATF_REQUIRE_MSG(b.pg_act > a.pg_act && c.pg_act > b.pg_act,
	    "nothing measured");
	if (c.pg_mem == 0)
		atf_tc_skip("this CPU doesn't count that");
	e = 1000.0 * (b.pg_mem - a.pg_mem) / (b.pg_act - a.pg_act);
	f = 1000.0 * (c.pg_mem - b.pg_mem) / (c.pg_act - b.pg_act);
	printf("easy %.3f, far %.3f lines in 1000 cycles\n", e, f);
	ATF_CHECK_MSG(e < 0.2, "easy: %f", e);
	ATF_CHECK_MSG(f > 0.3 && f > 5 * e, "far: %f, easy: %f", f, e);
}
ATF_TC_CLEANUP(memory, tc)
{

	restore();
}

static volatile bool done;

static void *
short_lived(void *arg)
{

	easy(0.05);
	return NULL;
}

static void *
starter(void *arg)
{
	pthread_t t[4];

	for (unsigned n = 0; n < 20; n++) {
		for (unsigned i = 0; i < __arraycount(t); i++)
			RZ(pthread_create(&t[i], NULL, short_lived, NULL));
		for (unsigned i = 0; i < __arraycount(t); i++)
			RZ(pthread_join(t[i], NULL));
	}
	done = true;
	return NULL;
}

ATF_TC_WITH_CLEANUP(threads);
ATF_TC_HEAD(threads, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "A process keeps what its threads did when they end");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(threads, tc)
{
	struct progress last = { 0 }, pg;
	pthread_t t;

	measure();
	RZ(pthread_create(&t, NULL, starter, NULL));
	while (!done) {
		RL(progress(getpid(), &pg));
		ATF_REQUIRE_MSG(pg.pg_ins >= last.pg_ins &&
		    pg.pg_act >= last.pg_act && pg.pg_ref >= last.pg_ref,
		    "went back");
		last = pg;
		usleep(500);
	}
	RZ(pthread_join(t, NULL));
	ATF_CHECK(last.pg_ins != 0);
}
ATF_TC_CLEANUP(threads, tc)
{

	restore();
}

ATF_TC(others);
ATF_TC_HEAD(others, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Users see their own processes only");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(others, tc)
{
	struct progress pg;
	struct passwd *pw;
	int status;
	pid_t pid;

	REQUIRE_LIBC(pw = getpwnam("nobody"), NULL);
	RL(progress(1, &pg));
	RL(pid = fork());
	if (pid == 0) {
		if (setgid(pw->pw_gid) == -1 || setuid(pw->pw_uid) == -1)
			_exit(1);
		if (progress(getpid(), &pg) == -1)
			_exit(2);
		if (progress(1, &pg) != -1)
			_exit(3);
		_exit(errno == EPERM ? 0 : 4);
	}
	RL(waitpid(pid, &status, 0));
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "status 0x%x", status);
	ATF_CHECK_ERRNO(ESRCH, progress(INT_MAX, &pg) == -1);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, rate);
	ATF_TP_ADD_TC(tp, memory);
	ATF_TP_ADD_TC(tp, threads);
	ATF_TP_ADD_TC(tp, others);

	return atf_no_error();
}
