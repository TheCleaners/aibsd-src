/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Two threads on two CPUs wake each other in turn, with pauses that let
 * the CPUs go to their idle states: short ones, long ones, and a mix.
 * No wakeup may be lost.  One that is comes with the next interrupt, or
 * never; a virtual machine may be slow, so a second is allowed.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/sched.h>

#include <atf-c.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"

#define	LATE_NS		1000000000LL

struct pair {
	pthread_mutex_t	mutex;
	pthread_cond_t	cond;
	int		turn;		/* whose thread is to run */
	bool		done;
	struct timespec	when;		/* of the wakeup */
	long long	longest;	/* ns */
	unsigned	count;
	long		lo, hi;		/* pause, us */
	struct timespec	stop;
};

struct side {
	struct pair	*pair;
	int		me;
	cpuid_t		cpu;
	pthread_t	thread;
};

static long long
since(const struct timespec *then)
{
	struct timespec now, d;

	RL(clock_gettime(CLOCK_MONOTONIC, &now));
	timespecsub(&now, then, &d);
	return d.tv_sec * 1000000000LL + d.tv_nsec;
}

static void *
runner(void *arg)
{
	struct side *s = arg;
	struct pair *p = s->pair;
	unsigned seed = s->me + 1;
	struct timespec pause;
	cpuset_t *set;
	bool done;
	int error;

	/* Where a CPU is offline or not ours, any will do. */
	ATF_REQUIRE((set = cpuset_create()) != NULL);
	cpuset_set(s->cpu, set);
	(void)pthread_setaffinity_np(pthread_self(), cpuset_size(set), set);
	cpuset_destroy(set);

	do {
		RZ(pthread_mutex_lock(&p->mutex));
		while (p->turn != s->me)
			RZ(pthread_cond_wait(&p->cond, &p->mutex));
		if (p->count++ != 0)
			p->longest = MAX(p->longest, since(&p->when));
		if (since(&p->stop) > 0)
			p->done = true;
		done = p->done;
		RZ(pthread_mutex_unlock(&p->mutex));

		if (!done) {
			pause.tv_sec = 0;
			pause.tv_nsec = (p->lo +
			    rand_r(&seed) % (p->hi - p->lo)) * 1000;
			error = nanosleep(&pause, NULL);
			ATF_REQUIRE_EQ(error, 0);
		}

		RZ(pthread_mutex_lock(&p->mutex));
		RL(clock_gettime(CLOCK_MONOTONIC, &p->when));
		p->turn = !s->me;
		RZ(pthread_cond_signal(&p->cond));
		RZ(pthread_mutex_unlock(&p->mutex));
	} while (!done);

	return NULL;
}

static void
check(long lo, long hi)
{
	const long ncpu = sysconf(_SC_NPROCESSORS_CONF);
	struct pair p = { .lo = lo, .hi = hi };
	struct side s[2];
	int i;

	if (ncpu < 2)
		atf_tc_skip("needs two CPUs");

	RZ(pthread_mutex_init(&p.mutex, NULL));
	RZ(pthread_cond_init(&p.cond, NULL));
	RL(clock_gettime(CLOCK_MONOTONIC, &p.stop));
	p.stop.tv_sec += 3;

	for (i = 0; i < 2; i++) {
		s[i] = (struct side){ .pair = &p, .me = i,
		    .cpu = i == 0 ? 0 : ncpu / 2 };
		RZ(pthread_create(&s[i].thread, NULL, runner, &s[i]));
	}
	for (i = 0; i < 2; i++)
		RZ(pthread_join(s[i].thread, NULL));

	printf("%u wakeups, the slowest took %lld us\n", p.count,
	    p.longest / 1000);
	ATF_CHECK_MSG(p.longest < LATE_NS, "a wakeup took %lld ms",
	    p.longest / 1000000);
}

#define	WAKEUP_TC(name, lo, hi, what)					\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", "No wakeup of an idle CPU is lost, " \
	    what);							\
	atf_tc_set_md_var(tc, "timeout", "60");				\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	check(lo, hi);							\
}

WAKEUP_TC(short_pauses, 1, 100, "after short pauses")
WAKEUP_TC(long_pauses, 2000, 20000, "after pauses long enough for deep idle")
WAKEUP_TC(mixed_pauses, 1, 5000, "after pauses of any length")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, short_pauses);
	ATF_TP_ADD_TC(tp, long_pauses);
	ATF_TP_ADD_TC(tp, mixed_pauses);
	return atf_no_error();
}
