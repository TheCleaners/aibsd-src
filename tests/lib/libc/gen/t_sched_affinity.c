/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <lwp.h>
#include <pthread.h>
#include <pwd.h>
#include <sched.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

static int
online(void)
{

	return (int)sysconf(_SC_NPROCESSORS_ONLN);
}

/* Whether the caller may choose its CPUs. */
static void
need_right(void)
{
	cpu_set_t set;

	RL(sched_getaffinity(0, sizeof(set), &set));
	if (sched_setaffinity(0, sizeof(set), &set) == -1) {
		ATF_REQUIRE_EQ_MSG(errno, EPERM, "%s", strerror(errno));
		atf_tc_skip("not allowed to choose CPUs");
	}
}

ATF_TC(sets);
ATF_TC_HEAD(sets, tc)
{
	atf_tc_set_md_var(tc, "descr", "The macros of CPU_SET(3)");
}
ATF_TC_BODY(sets, tc)
{
	cpu_set_t a, b, c, *l;
	size_t size;
	int i, n;

	memset(&a, 0xff, sizeof(a));
	ATF_CHECK_EQ(CPU_COUNT(&a), CPU_SETSIZE);
	CPU_ZERO(&a);
	ATF_CHECK_EQ(CPU_COUNT(&a), 0);

	for (i = 0; i < CPU_SETSIZE; i += 31)
		CPU_SET(i, &a);
	for (i = n = 0; i < CPU_SETSIZE; i++) {
		ATF_CHECK_EQ_MSG(!!CPU_ISSET(i, &a), i % 31 == 0, "%d", i);
		n += i % 31 == 0;
	}
	ATF_CHECK_EQ(CPU_COUNT(&a), n);

	/* Those that there is no room for are ignored. */
	b = a;
	CPU_SET(CPU_SETSIZE, &a);
	CPU_SET(-1, &a);
	CPU_CLR(CPU_SETSIZE, &a);
	CPU_CLR(-1, &a);
	ATF_CHECK(!CPU_ISSET(CPU_SETSIZE, &a));
	ATF_CHECK(!CPU_ISSET(-1, &a));
	ATF_CHECK(CPU_EQUAL(&a, &b));

	CPU_CLR(31, &b);
	ATF_CHECK(!CPU_EQUAL(&a, &b));
	CPU_SET(32, &b);
	CPU_AND(&c, &a, &b);
	ATF_CHECK_EQ(CPU_COUNT(&c), n - 1);
	CPU_OR(&c, &a, &b);
	ATF_CHECK_EQ(CPU_COUNT(&c), n + 1);
	CPU_XOR(&c, &a, &b);
	ATF_CHECK_EQ(CPU_COUNT(&c), 2);
	ATF_CHECK(CPU_ISSET(31, &c));
	ATF_CHECK(CPU_ISSET(32, &c));
	CPU_XOR(&a, &a, &a);
	ATF_CHECK_EQ(CPU_COUNT(&a), 0);

	size = CPU_ALLOC_SIZE(5000);
	ATF_REQUIRE(size * NBBY >= 5000);
	ATF_REQUIRE((l = CPU_ALLOC(5000)) != NULL);
	ATF_CHECK_EQ(CPU_COUNT_S(size, l), 0);
	CPU_SET_S(4999, size, l);
	CPU_SET_S(size * NBBY, size, l);
	ATF_CHECK(CPU_ISSET_S(4999, size, l));
	ATF_CHECK_EQ(CPU_COUNT_S(size, l), 1);
	CPU_ZERO_S(size, l);
	ATF_CHECK_EQ(CPU_COUNT_S(size, l), 0);
	CPU_FREE(l);
}

ATF_TC(get);
ATF_TC_HEAD(get, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "sched_getaffinity(3) returns the CPUs that can be used");
}
ATF_TC_BODY(get, tc)
{
	cpu_set_t set, other;
	int ncpu;
	size_t len = sizeof(ncpu);
	uint8_t one = 0;

	RL(sysctlbyname("hw.ncpu", &ncpu, &len, NULL, 0));
	memset(&set, 0xff, sizeof(set));
	RL(sched_getaffinity(0, sizeof(set), &set));
	ATF_CHECK_EQ_MSG(CPU_COUNT(&set), online(), "%d not %d",
	    CPU_COUNT(&set), online());
	for (int i = ncpu; i < CPU_SETSIZE; i++)
		ATF_CHECK(!CPU_ISSET(i, &set));

	/* A thread by its number, another process, and none. */
	RL(sched_getaffinity(_lwp_self(), sizeof(other), &other));
	ATF_CHECK(CPU_EQUAL(&set, &other));
	RL(sched_getaffinity(getppid(), sizeof(other), &other));
	ATF_CHECK(CPU_COUNT(&other) > 0);
	ATF_CHECK_ERRNO(EINVAL, sched_getaffinity(-1, sizeof(set), &set) == -1);
	ATF_CHECK_ERRNO(ESRCH,
	    sched_getaffinity(INT_MAX, sizeof(set), &set) == -1);

	/* A set that is too small. */
	if (ncpu > 8)
		ATF_CHECK_ERRNO(EINVAL,
		    sched_getaffinity(0, 1, (void *)&one) == -1);
	else {
		RL(sched_getaffinity(0, 1, (void *)&one));
		ATF_CHECK_EQ((int)popcount(one), online());
	}
}

ATF_TC(set);
ATF_TC_HEAD(set, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "sched_setaffinity(3) chooses the CPUs, for children too");
}
ATF_TC_BODY(set, tc)
{
	const size_t large = CPU_ALLOC_SIZE(20000);
	cpu_set_t all, set, now, *l;
	int i, status;
	pid_t pid;

	need_right();
	RL(sched_getaffinity(0, sizeof(all), &all));
	for (i = 0; i < CPU_SETSIZE; i++) {
		if (!CPU_ISSET(i, &all))
			continue;
		CPU_ZERO(&set);
		CPU_SET(i, &set);
		RL(sched_setaffinity(0, sizeof(set), &set));
		RL(sched_getaffinity(0, sizeof(now), &now));
		ATF_CHECK(CPU_EQUAL(&set, &now));
		ATF_CHECK_EQ_MSG(sched_getcpu(), i, "on %d not %d",
		    sched_getcpu(), i);

		RL(pid = fork());
		if (pid == 0) {
			if (sched_getcpu() != i)
				_exit(1);
			if (sched_getaffinity(0, sizeof(now), &now) == -1 ||
			    !CPU_EQUAL(&set, &now))
				_exit(2);
			_exit(0);
		}
		RL(waitpid(pid, &status, 0));
		ATF_CHECK_EQ_MSG(status, 0, "child: %#x", status);
	}

	/* None, or only some that there aren't. */
	CPU_ZERO(&set);
	ATF_CHECK_ERRNO(EINVAL, sched_setaffinity(0, sizeof(set), &set) == -1);
	CPU_SET(CPU_SETSIZE - 1, &set);
	ATF_CHECK_ERRNO(EINVAL, sched_setaffinity(0, sizeof(set), &set) == -1);
	ATF_REQUIRE((l = CPU_ALLOC(20000)) != NULL);
	CPU_SET_S(19999, large, l);
	ATF_CHECK_ERRNO(EINVAL, sched_setaffinity(0, large, l) == -1);
	RL(sched_getaffinity(0, sizeof(now), &now));
	ATF_CHECK_EQ(CPU_COUNT(&now), 1);

	/* All that a set has room for means all that there are. */
	memset(l, 0xff, large);
	RL(sched_setaffinity(0, large, l));
	RL(sched_getaffinity(0, sizeof(now), &now));
	ATF_CHECK(CPU_EQUAL(&all, &now));
	RL(sched_getaffinity(0, large, l));
	ATF_CHECK_EQ(CPU_COUNT_S(large, l), CPU_COUNT(&all));

	ATF_CHECK_ERRNO(EINVAL, sched_getaffinity(0, 0, l) == -1);
	ATF_CHECK_ERRNO(ESRCH,
	    sched_setaffinity(INT_MAX, sizeof(all), &all) == -1);
}

static pthread_barrier_t barrier;
static lwpid_t lid;

static void *
thread(void *arg)
{
	cpu_set_t set;

	lid = _lwp_self();
	pthread_barrier_wait(&barrier);
	/* Here the first thread chooses for this one. */
	pthread_barrier_wait(&barrier);
	RL(sched_getaffinity(0, sizeof(set), &set));
	ATF_CHECK_EQ(CPU_COUNT(&set), 1);
	ATF_CHECK_EQ(sched_getcpu(), *(int *)arg);
	return NULL;
}

ATF_TC(threads);
ATF_TC_HEAD(threads, tc)
{
	atf_tc_set_md_var(tc, "descr", "The affinity is that of one thread");
}
ATF_TC_BODY(threads, tc)
{
	cpu_set_t all, set, now;
	pthread_t t;
	int cpu;

	need_right();
	RL(sched_getaffinity(0, sizeof(all), &all));
	for (cpu = CPU_SETSIZE - 1; !CPU_ISSET(cpu, &all); cpu--)
		continue;
	RZ(pthread_barrier_init(&barrier, NULL, 2));
	RZ(pthread_create(&t, NULL, thread, &cpu));
	pthread_barrier_wait(&barrier);
	CPU_ZERO(&set);
	CPU_SET(cpu, &set);
	RL(sched_setaffinity(lid, sizeof(set), &set));
	RL(sched_getaffinity(0, sizeof(now), &now));
	ATF_CHECK(CPU_EQUAL(&all, &now));
	RZ(pthread_getaffinity_np(t, sizeof(now), &now));
	ATF_CHECK(CPU_EQUAL(&set, &now));
	pthread_barrier_wait(&barrier);
	RZ(pthread_join(t, NULL));

	/* The older functions take these sets as well. */
	RZ(pthread_setaffinity_np(pthread_self(), sizeof(set), &set));
	ATF_CHECK_EQ(sched_getcpu(), cpu);
}

ATF_TC(others);
ATF_TC_HEAD(others, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A user may choose for their own processes only");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(others, tc)
{
	struct passwd *pw = getpwnam("nobody");
	cpu_set_t all;
	int right, status;
	size_t len = sizeof(right);
	pid_t pid;

	ATF_REQUIRE(pw != NULL);
	RL(sysctlbyname("security.models.extensions.user_set_cpu_affinity",
	    &right, &len, NULL, 0));
	RL(sched_getaffinity(0, sizeof(all), &all));
	RL(pid = fork());
	if (pid == 0) {
		if (setuid(pw->pw_uid) == -1)
			_exit(1);
		if (sched_setaffinity(getppid(), sizeof(all), &all) != -1 ||
		    errno != EPERM)
			_exit(2);
		if (sched_setaffinity(0, sizeof(all), &all) !=
		    (right ? 0 : -1))
			_exit(3);
		_exit(0);
	}
	RL(waitpid(pid, &status, 0));
	ATF_CHECK_EQ_MSG(status, 0, "child: %#x", status);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, sets);
	ATF_TP_ADD_TC(tp, get);
	ATF_TP_ADD_TC(tp, set);
	ATF_TP_ADD_TC(tp, threads);
	ATF_TP_ADD_TC(tp, others);
	return atf_no_error();
}
