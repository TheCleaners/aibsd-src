/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Two threads that never sleep share a CPU: how long does each of them
 * wait for its turn?
 */

#include <sys/param.h>
#include <sys/sysctl.h>

#include <atf-c.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"

#define	SECONDS		3
#define	MAXGAPS		4096

static const char slice_name[] = "kern.sched.slice";

static pthread_barrier_t together;
static atomic_bool done;

struct spinner {
	pthread_t	thread;
	size_t		ngaps;
	int64_t		gap[MAXGAPS];	/* ns without the CPU */
};

static int64_t
now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * INT64_C(1000000000) + ts.tv_nsec;
}

static void *
spin(void *arg)
{
	struct spinner *s = arg;
	int64_t last, t;

	pthread_barrier_wait(&together);
	for (last = now(); !atomic_load(&done); last = t) {
		t = now();
		/* Interrupts take much less. */
		if (t - last > 3000000 && s->ngaps < MAXGAPS)
			s->gap[s->ngaps++] = t - last;
	}
	return NULL;
}

static int
compare(const void *a, const void *b)
{
	const int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;

	return (x > y) - (x < y);
}

/* The median time, in ms, that one of two threads waits for the other. */
static double
median_wait(void)
{
	static struct spinner s[2];
	cpuset_t *set;
	double ms = 0;

	memset(s, 0, sizeof(s));
	atomic_store(&done, false);
	ATF_REQUIRE((set = cpuset_create()) != NULL);
	cpuset_zero(set);
	cpuset_set(0, set);

	RZ(pthread_barrier_init(&together, NULL, 3));
	for (size_t i = 0; i < __arraycount(s); i++) {
		RZ(pthread_create(&s[i].thread, NULL, spin, &s[i]));
		RZ(pthread_setaffinity_np(s[i].thread, cpuset_size(set), set));
	}
	pthread_barrier_wait(&together);
	sleep(SECONDS);
	atomic_store(&done, true);
	for (size_t i = 0; i < __arraycount(s); i++)
		RZ(pthread_join(s[i].thread, NULL));
	RZ(pthread_barrier_destroy(&together));
	cpuset_destroy(set);

	for (size_t i = 0; i < __arraycount(s); i++) {
		ATF_REQUIRE_MSG(s[i].ngaps > 2, "thread %zu waited %zu times",
		    i, s[i].ngaps);
		qsort(s[i].gap, s[i].ngaps, sizeof(s[i].gap[0]), compare);
		const double m = s[i].gap[s[i].ngaps / 2] / 1e6;
		printf("thread %zu: %zu waits, median %.1f ms, longest "
		    "%.1f ms\n", i, s[i].ngaps, m,
		    s[i].gap[s[i].ngaps - 1] / 1e6);
		ms = MAX(ms, m);
	}
	return ms;
}

static void
require_slices(void)
{
	char name[32];
	size_t len = sizeof(name);

	RL(sysctlbyname("kern.sched.name", name, &len, NULL, 0));
	if (strcmp(name, "4.4BSD") != 0)
		atf_tc_skip("the %s scheduler has rules of its own", name);
}

ATF_TC(turns);
ATF_TC_HEAD(turns, tc)
{
	atf_tc_set_md_var(tc, "descr", "Threads that share a CPU take turns "
	    "of a slice, not of a round");
}
ATF_TC_BODY(turns, tc)
{
	int slice;
	size_t len = sizeof(slice);
	double ms;

	require_slices();
	RL(sysctlbyname(slice_name, &slice, &len, NULL, 0));
	if (slice == 0 || slice > 20)
		atf_tc_skip("%s is %d", slice_name, slice);

	ms = median_wait();
	ATF_CHECK_MSG(ms < 50, "waits of %.1f ms with slices of %d ms", ms,
	    slice);
}

ATF_TC_WITH_CLEANUP(slice_sysctl);
ATF_TC_HEAD(slice_sysctl, tc)
{
	atf_tc_set_md_var(tc, "descr", "kern.sched.slice: 0 leaves only "
	    "rounds, nonsense is refused");
	atf_tc_set_md_var(tc, "require.user", "root");
	/* The setting is the whole system's. */
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}
ATF_TC_BODY(slice_sysctl, tc)
{
	int slice, saved_slice, rtts, bad;
	size_t len = sizeof(int);
	double ms;
	FILE *f;

	require_slices();
	RL(sysctlbyname("kern.sched.rtts", &rtts, &len, NULL, 0));
	RL(sysctlbyname(slice_name, &saved_slice, &len, NULL, 0));
	ATF_REQUIRE((f = fopen("slice", "w")) != NULL);
	fprintf(f, "%d\n", saved_slice);
	ATF_REQUIRE_EQ(fclose(f), 0);

	bad = -1;
	ATF_CHECK_ERRNO(EINVAL,
	    sysctlbyname(slice_name, NULL, NULL, &bad, sizeof(bad)) == -1);
	bad = rtts + 1;
	ATF_CHECK_ERRNO(EINVAL,
	    sysctlbyname(slice_name, NULL, NULL, &bad, sizeof(bad)) == -1);

	slice = 1;
	RL(sysctlbyname(slice_name, NULL, NULL, &slice, sizeof(slice)));
	RL(sysctlbyname(slice_name, &slice, &len, NULL, 0));
	ATF_CHECK_EQ(slice, 1);

	slice = 0;
	RL(sysctlbyname(slice_name, NULL, NULL, &slice, sizeof(slice)));
	ms = median_wait();
	ATF_CHECK_MSG(ms >= rtts / 2, "waits of %.1f ms without slices, a "
	    "round has %d ms", ms, rtts);
}
ATF_TC_CLEANUP(slice_sysctl, tc)
{
	int slice;
	FILE *f;

	if ((f = fopen("slice", "r")) == NULL)
		return;
	if (fscanf(f, "%d", &slice) == 1)
		(void)sysctlbyname(slice_name, NULL, NULL, &slice,
		    sizeof(slice));
	fclose(f);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, turns);
	ATF_TP_ADD_TC(tp, slice_sysctl);
	return atf_no_error();
}
