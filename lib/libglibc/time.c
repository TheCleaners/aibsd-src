/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/* Clocks, waiting for files, and descriptors that count. */

#include "glibc.h"

#include <sys/param.h>
#include <sys/eventfd.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/timerfd.h>

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* Returns -1 for one there isn't. */
clockid_t
gl_to_clock(int l)
{

	switch (l) {
	case 0:			/* CLOCK_REALTIME */
	case 5:			/* CLOCK_REALTIME_COARSE */
		return CLOCK_REALTIME;
	case 1:			/* CLOCK_MONOTONIC */
	case 4:			/* CLOCK_MONOTONIC_RAW */
	case 6:			/* CLOCK_MONOTONIC_COARSE */
	case 7:			/* CLOCK_BOOTTIME */
		return CLOCK_MONOTONIC;
	case 2:
		return CLOCK_PROCESS_CPUTIME_ID;
	case 3:
		return CLOCK_THREAD_CPUTIME_ID;
	default:
		/* None; negative and large ones are of processes. */
		return 99;
	}
}

GLIBC(int, clock_gettime, (int clock, struct timespec *ts))
{

	return E(clock_gettime(gl_to_clock(clock), ts));
}

GLIBC(int, clock_getres, (int clock, struct timespec *ts))
{

	return E(clock_getres(gl_to_clock(clock), ts));
}

GLIBC(int, clock_nanosleep, (int clock, int flags, const struct timespec *ts,
    struct timespec *left))
{

	/* TIMER_ABSTIME is the same. */
	return gl_from_errno(clock_nanosleep(gl_to_clock(clock), flags, ts,
	    left));
}

GLIBC2(int, nanosleep, const struct timespec *, struct timespec *)
GLIBC1(int, usleep, useconds_t)

GLIBC(clock_t, clock, (void))
{
	struct timespec ts;

	/* CLOCKS_PER_SEC is a million there. */
	if (E(clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts)) == -1)
		return (clock_t)-1;
	return (clock_t)(ts.tv_sec * 1000000 + ts.tv_nsec / 1000);
}

/* tv_usec has 64 bits there, and 32 here. */
struct ltimeval {
	int64_t	tv_sec, tv_usec;
};

static struct ltimeval
from_timeval(const struct timeval *tv)
{

	return (struct ltimeval){ tv->tv_sec, tv->tv_usec };
}

GLIBC(int, gettimeofday, (struct ltimeval *l, void *tz))
{
	struct timeval tv;
	int r;

	r = E(gettimeofday(&tv, NULL));
	if (r == 0 && l != NULL)
		*l = from_timeval(&tv);
	if (tz != NULL)
		memset(tz, 0, 2 * sizeof(int));
	return r;
}

struct lrusage {
	struct ltimeval	ru_utime, ru_stime;
	long		ru_rest[14];
	long		ru_spare[0];
};
__CTASSERT(sizeof(struct rusage) == sizeof(struct lrusage));

GLIBC(int, getrusage, (int who, struct lrusage *l))
{
	struct rusage ru;
	int r;

	/* RUSAGE_SELF, _CHILDREN and _THREAD are the same. */
	if ((r = E(getrusage(who, &ru))) == 0) {
		memcpy(l, &ru, sizeof(ru));
		l->ru_utime = from_timeval(&ru.ru_utime);
		l->ru_stime = from_timeval(&ru.ru_stime);
	}
	return r;
}

/* A set for Linux has 1024 bits; the bits have the same order. */
GLIBC(int, select, (int n, void *r, void *w, void *x, struct ltimeval *l))
{
	struct timeval tv;

	if (l != NULL) {
		tv.tv_sec = l->tv_sec + l->tv_usec / 1000000;
		tv.tv_usec = (suseconds_t)(l->tv_usec % 1000000);
	}
	return E(select(n, r, w, x, l != NULL ? &tv : NULL));
}

/* The lower events are the same. */
#define	L_POLLWRNORM	0x100
#define	L_POLLWRBAND	0x200
#define	SAME		0x20ff

static int
polls(struct pollfd *p, unsigned long n, const struct timespec *ts,
    const sigset_t *set)
{
	struct pollfd few[32], *v = p;
	bool differ = false;
	int r;

	for (unsigned long i = 0; i < n; i++)
		differ |= (p[i].events & ~SAME) != 0;
	if (differ) {
		v = few;
		if (n > __arraycount(few) &&
		    (v = reallocarray(NULL, n, sizeof(*v))) == NULL)
			return -1;
		for (unsigned long i = 0; i < n; i++) {
			v[i] = p[i];
			v[i].events = (short)((p[i].events & SAME) |
			    (p[i].events & L_POLLWRNORM ? POLLWRNORM : 0) |
			    (p[i].events & L_POLLWRBAND ? POLLWRBAND : 0));
		}
	}
	r = pollts(v, (nfds_t)n, ts, set);
	for (unsigned long i = 0; differ && i < n; i++) {
		const short e = v[i].revents, want = p[i].events;

		p[i].revents = (short)((e & SAME & ~POLLWRNORM) |
		    (e & POLLOUT & want) |
		    (e & POLLWRNORM && want & L_POLLWRNORM ?
		    L_POLLWRNORM : 0) |
		    (e & POLLWRBAND ? L_POLLWRBAND : 0));
	}
	if (v != p && v != few)
		free(v);
	return r;
}

GLIBC(int, poll, (struct pollfd *p, unsigned long n, int ms))
{
	const struct timespec ts = {
		.tv_sec = ms / 1000, .tv_nsec = ms % 1000 * 1000000L,
	};

	return E(polls(p, n, ms < 0 ? NULL : &ts, NULL));
}

GLIBC(int, ppoll, (struct pollfd *p, unsigned long n,
    const struct timespec *ts, const lsigset_t *l))
{
	sigset_t set;

	if (l != NULL)
		gl_to_sigset(l, &set);
	return E(polls(p, n, ts, l != NULL ? &set : NULL));
}

/* An fd_set is the same; with the macros of _FORTIFY_SOURCE. */
GLIBC(long, __fdelt_chk, (long fd))
{

	if (fd < 0 || fd >= 1024)
		gl_die("FD_SET: descriptor %ld", fd);
	return fd / 64;
}
GLIBC_ALIAS(__fdelt_warn, __fdelt_chk);

GLIBC(int, eventfd, (unsigned int v, int flags))
{

	if (flags & ~0x80801)
		return FAIL(EINVAL);
	return E(eventfd(v, (flags & 1 ? EFD_SEMAPHORE : 0) |
	    (flags & 0x800 ? EFD_NONBLOCK : 0) |
	    (flags & 0x80000 ? EFD_CLOEXEC : 0)));
}

GLIBC(int, eventfd_read, (int fd, uint64_t *v))
{

	return E(read(fd, v, sizeof(*v))) == sizeof(*v) ? 0 : -1;
}

GLIBC(int, eventfd_write, (int fd, uint64_t v))
{

	return E(write(fd, &v, sizeof(v))) == sizeof(v) ? 0 : -1;
}

GLIBC(int, timerfd_create, (int clock, int flags))
{

	if (flags & ~0x80800)
		return FAIL(EINVAL);
	return E(timerfd_create(gl_to_clock(clock),
	    (flags & 0x800 ? TFD_NONBLOCK : 0) |
	    (flags & 0x80000 ? TFD_CLOEXEC : 0)));
}

GLIBC(int, timerfd_settime, (int fd, int flags, const struct itimerspec *n,
    struct itimerspec *o))
{

	return E(timerfd_settime(fd, (flags & 1 ? TFD_TIMER_ABSTIME : 0) |
	    (flags & 2 ? TFD_TIMER_CANCEL_ON_SET : 0), n, o));
}

GLIBC2(int, timerfd_gettime, int, struct itimerspec *)
