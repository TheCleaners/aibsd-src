/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * h_wakelat: how late sleeping threads wake.
 *
 * Each thread sleeps until a series of times interval apart and
 * records, for every wakeup, how long after the time asked for it ran
 * again (its lateness).  Wakeups that come too early, which POSIX does
 * not allow, are counted apart; a thread late by whole intervals
 * counts the periods it missed and goes on with the next time still
 * ahead, as a periodic task (a frame at 60 or 144 Hz) would.
 *
 * Optional threads that only spin load the machine meanwhile.
 *
 * The program is plain POSIX so that the same measurement runs on
 * other systems for comparison.  Results go to standard output, as
 * text or as one JSON object (-j).
 */

#include <sys/types.h>
#include <sys/utsname.h>
#if defined(__NetBSD__) || defined(__FreeBSD__)
#include <sys/sysctl.h>
#include <sys/time.h>
#endif

#include <err.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define NSEC	1000000000LL

/*
 * Lateness histogram, in microseconds: 1 us buckets below 1 ms, 10 us
 * below 10 ms, 100 us below 1 s, and one bucket above.
 */
#define B1	1000			/* 0 .. 999 us */
#define B2	(B1 + 900)		/* 1 ms .. 9.99 ms */
#define B3	(B2 + 9900)		/* 10 ms .. 999.9 ms */
#define NBUCKET	(B3 + 1)

static size_t
bucket(int64_t us)
{
	if (us < 1000)
		return (size_t)us;
	if (us < 10000)
		return B1 + (size_t)(us - 1000) / 10;
	if (us < 1000000)
		return B2 + (size_t)(us - 10000) / 100;
	return B3;
}

static int64_t
bucket_floor(size_t b)
{
	if (b < B1)
		return (int64_t)b;
	if (b < B2)
		return 1000 + (int64_t)(b - B1) * 10;
	if (b < B3)
		return 10000 + (int64_t)(b - B2) * 100;
	return 1000000;
}

struct sleeper {
	pthread_t	s_thread;
	int		s_index;
	int64_t		s_wakeups;
	int64_t		s_early;	/* woke before the time asked for */
	int64_t		s_missed;	/* whole periods slept through */
	int64_t		s_min, s_max;	/* lateness, ns */
	long double	s_sum;
	uint64_t	*s_hist;
	int		s_error;	/* errno of a failed sleep */
};

static clockid_t clock_id = CLOCK_MONOTONIC;
static int64_t interval = 1000000;	/* ns */
static int64_t loops = 1000;
static bool absolute = true;
static int policy = SCHED_OTHER;
static int priority;
static atomic_bool stop;
static const char *progname = "h_wakelat";

static int64_t
ts2ns(const struct timespec *ts)
{
	return (int64_t)ts->tv_sec * NSEC + ts->tv_nsec;
}

static struct timespec
ns2ts(int64_t ns)
{
	struct timespec ts;

	ts.tv_sec = (time_t)(ns / NSEC);
	ts.tv_nsec = (long)(ns % NSEC);
	return ts;
}

static int64_t
now(void)
{
	struct timespec ts;

	if (clock_gettime(clock_id, &ts) == -1)
		err(EXIT_FAILURE, "clock_gettime");
	return ts2ns(&ts);
}

static int
sleep_until(int64_t when)
{
	struct timespec ts;
	int error;

	if (absolute) {
		ts = ns2ts(when);
		while ((error = clock_nanosleep(clock_id, TIMER_ABSTIME,
		    &ts, NULL)) == EINTR)
			continue;
		return error;
	}
	for (;;) {
		int64_t left = when - now();

		if (left <= 0)
			return 0;
		ts = ns2ts(left);
		if (nanosleep(&ts, NULL) == 0)
			return 0;
		if (errno != EINTR)
			return errno;
	}
}

static void *
sleeper(void *arg)
{
	struct sleeper *s = arg;
	int64_t next, t, late;
	int64_t i;

	s->s_min = INT64_MAX;
	s->s_max = INT64_MIN;
	next = now() + interval;
	for (i = 0; i < loops && !atomic_load(&stop); i++) {
		if ((s->s_error = sleep_until(next)) != 0)
			break;
		t = now();
		late = t - next;
		s->s_wakeups++;
		if (late < 0) {
			s->s_early++;
		} else {
			s->s_hist[bucket(late / 1000)]++;
			s->s_sum += late;
		}
		if (late < s->s_min)
			s->s_min = late;
		if (late > s->s_max)
			s->s_max = late;
		next += interval;
		if (late >= interval) {
			int64_t skip = (t - next) / interval + 1;

			if (t >= next) {
				s->s_missed += skip;
				next += skip * interval;
			}
		}
	}
	return NULL;
}

static void *
spinner(void *arg)
{
	volatile uint64_t n __unused = 0;

	(void)arg;
	while (!atomic_load(&stop))
		n++;
	return NULL;
}

static int64_t
percentile(const uint64_t *h, int64_t total, double p)
{
	int64_t want = (int64_t)(p * (double)total), seen = 0;
	size_t b;

	if (total == 0)
		return -1;
	for (b = 0; b < NBUCKET; b++) {
		seen += (int64_t)h[b];
		if (seen > want)
			return bucket_floor(b);
	}
	return bucket_floor(NBUCKET - 1);
}

static int
kernel_hz(void)
{
#if defined(__NetBSD__) || defined(__FreeBSD__)
	struct clockinfo ci;
	size_t len = sizeof(ci);

	if (sysctlbyname("kern.clockrate", &ci, &len, NULL, 0) == 0)
		return ci.hz;
#endif
	return -1;
}

static void
parse_sched(const char *arg)
{
	const char *colon = strchr(arg, ':');
	size_t n = colon ? (size_t)(colon - arg) : strlen(arg);

	if (strncmp(arg, "other", n) == 0 && n == 5)
		policy = SCHED_OTHER;
	else if (strncmp(arg, "fifo", n) == 0 && n == 4)
		policy = SCHED_FIFO;
	else if (strncmp(arg, "rr", n) == 0 && n == 2)
		policy = SCHED_RR;
	else
		errx(EXIT_FAILURE, "unknown policy: %s", arg);
	priority = colon ? atoi(colon + 1) : sched_get_priority_min(policy);
}

static void
usage(void)
{
	fprintf(stderr, "usage: %s [-jr] [-b spinners] [-c mono|real] "
	    "[-i interval_us] [-n loops] [-p other|fifo:N|rr:N] "
	    "[-t threads]\n", progname);
	exit(EXIT_FAILURE);
}

int
main(int argc, char **argv)
{
	struct sleeper *s;
	pthread_t *spin;
	pthread_attr_t attr;
	struct sched_param sp;
	struct utsname u;
	int nthreads = 1, nspin = 0, json = 0, ch, i, error;
	int64_t total, early, missed, mn, mx;
	long double sum;
	uint64_t *hist;
	size_t b;

	if (argc > 0)
		progname = argv[0];
	while ((ch = getopt(argc, argv, "b:c:i:jn:p:rt:")) != -1) {
		switch (ch) {
		case 'b':
			nspin = atoi(optarg);
			break;
		case 'c':
			if (strcmp(optarg, "mono") == 0)
				clock_id = CLOCK_MONOTONIC;
			else if (strcmp(optarg, "real") == 0)
				clock_id = CLOCK_REALTIME;
			else
				usage();
			break;
		case 'i':
			interval = strtoll(optarg, NULL, 10) * 1000;
			break;
		case 'j':
			json = 1;
			break;
		case 'n':
			loops = strtoll(optarg, NULL, 10);
			break;
		case 'p':
			parse_sched(optarg);
			break;
		case 'r':
			absolute = false;
			break;
		case 't':
			nthreads = atoi(optarg);
			break;
		default:
			usage();
		}
	}
	if (nthreads < 1 || nspin < 0 || interval <= 0 || loops < 1)
		usage();

	if ((s = calloc((size_t)nthreads, sizeof(*s))) == NULL ||
	    (spin = calloc((size_t)nspin + 1, sizeof(*spin))) == NULL ||
	    (hist = calloc(NBUCKET, sizeof(*hist))) == NULL)
		err(EXIT_FAILURE, "calloc");

	for (i = 0; i < nspin; i++) {
		if ((error = pthread_create(&spin[i], NULL, spinner, NULL)))
			{ errno = error; err(EXIT_FAILURE, "pthread_create"); }
	}

	pthread_attr_init(&attr);
	if (policy != SCHED_OTHER) {
		pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
		pthread_attr_setschedpolicy(&attr, policy);
		memset(&sp, 0, sizeof(sp));
		sp.sched_priority = priority;
		pthread_attr_setschedparam(&attr, &sp);
	}
	for (i = 0; i < nthreads; i++) {
		s[i].s_index = i;
		if ((s[i].s_hist = calloc(NBUCKET, sizeof(uint64_t))) == NULL)
			err(EXIT_FAILURE, "calloc");
		if ((error = pthread_create(&s[i].s_thread, &attr, sleeper,
		    &s[i])))
			{ errno = error; err(EXIT_FAILURE, "pthread_create"); }
	}
	for (i = 0; i < nthreads; i++)
		pthread_join(s[i].s_thread, NULL);
	atomic_store(&stop, true);
	for (i = 0; i < nspin; i++)
		pthread_join(spin[i], NULL);

	total = early = missed = 0;
	mn = INT64_MAX;
	mx = INT64_MIN;
	sum = 0;
	error = 0;
	for (i = 0; i < nthreads; i++) {
		total += s[i].s_wakeups;
		early += s[i].s_early;
		missed += s[i].s_missed;
		sum += s[i].s_sum;
		if (s[i].s_wakeups && s[i].s_min < mn)
			mn = s[i].s_min;
		if (s[i].s_wakeups && s[i].s_max > mx)
			mx = s[i].s_max;
		for (b = 0; b < NBUCKET; b++)
			hist[b] += s[i].s_hist[b];
		if (s[i].s_error)
			error = s[i].s_error;
	}
	if (total == 0)
		mn = mx = 0;
	if (uname(&u) == -1)
		err(EXIT_FAILURE, "uname");

#define PCT(p)	percentile(hist, total - early, (p))
	if (json) {
		printf("{\"system\":\"%s %s %s\",\"hz\":%d,"
		    "\"clock\":\"%s\",\"mode\":\"%s\",\"policy\":%d,"
		    "\"priority\":%d,\"threads\":%d,\"spinners\":%d,"
		    "\"interval_ns\":%" PRId64 ",\"wakeups\":%" PRId64 ","
		    "\"early\":%" PRId64 ",\"missed\":%" PRId64 ","
		    "\"min_ns\":%" PRId64 ",\"avg_ns\":%.0Lf,"
		    "\"max_ns\":%" PRId64 ",\"p50_us\":%" PRId64 ","
		    "\"p99_us\":%" PRId64 ",\"p999_us\":%" PRId64 ","
		    "\"error\":%d}\n",
		    u.sysname, u.release, u.machine, kernel_hz(),
		    clock_id == CLOCK_MONOTONIC ? "monotonic" : "realtime",
		    absolute ? "absolute" : "relative", policy, priority,
		    nthreads, nspin, interval, total, early, missed, mn,
		    total > early ? sum / (total - early) : 0.0L, mx,
		    PCT(0.50), PCT(0.99), PCT(0.999), error);
	} else {
		printf("%s %s %s, hz %d\n", u.sysname, u.release, u.machine,
		    kernel_hz());
		printf("%d thread(s), interval %" PRId64 " us, %s sleep\n",
		    nthreads, interval / 1000,
		    absolute ? "absolute" : "relative");
		printf("wakeups %" PRId64 ", early %" PRId64
		    ", missed periods %" PRId64 "\n", total, early, missed);
		printf("lateness: min %" PRId64 " us, avg %.1Lf us, max %"
		    PRId64 " us\n", mn / 1000,
		    total > early ? sum / (total - early) / 1000 : 0.0L,
		    mx / 1000);
		printf("p50 %" PRId64 " us, p99 %" PRId64 " us, p99.9 %"
		    PRId64 " us\n", PCT(0.50), PCT(0.99), PCT(0.999));
		if (error)
			printf("sleep failed: %s\n", strerror(error));
	}
	return error || early ? EXIT_FAILURE : EXIT_SUCCESS;
}
