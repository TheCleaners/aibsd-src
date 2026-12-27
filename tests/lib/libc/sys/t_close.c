/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * close() of a descriptor that another thread uses: a call that sleeps, or
 * is just about to, has to come back, and close() with it.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/event.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/timerfd.h>

#include <atf-c.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define	ROUNDS	20000

static char buf[65536];
static pthread_barrier_t barrier;
static int fds[2];		/* the first one is closed */
static bool done;
static ssize_t (*use)(int);
static atomic_uint nrounds;

static ssize_t
use_read(int fd)
{

	return read(fd, buf, 8);
}

static ssize_t
use_write(int fd)
{

	return write(fd, buf, sizeof(buf));
}

static ssize_t
use_kevent(int fd)
{
	struct kevent ev;

	return kevent(fd, NULL, 0, &ev, 1, NULL);
}

static void *
user(void *arg)
{

	for (;;) {
		(void)pthread_barrier_wait(&barrier);
		if (done)
			return NULL;
		while ((*use)(fds[0]) > 0)
			continue;
		(void)pthread_barrier_wait(&barrier);
	}
}

static void
spin(unsigned int most)
{
	volatile unsigned int i;

	for (i = arc4random_uniform(most); i != 0; i--)
		continue;
}

static void *
closer(void *arg)
{
	void (*make)(void) = *(void (**)(void))arg;
	unsigned int i;

	for (i = 0; i < ROUNDS; i++) {
		(*make)();
		(void)pthread_barrier_wait(&barrier);
		spin(10000);
		ATF_REQUIRE_EQ(close(fds[0]), 0);
		(void)pthread_barrier_wait(&barrier);
		if (fds[1] != -1)
			ATF_REQUIRE_EQ(close(fds[1]), 0);
		atomic_fetch_add(&nrounds, 1);
	}
	done = true;
	(void)pthread_barrier_wait(&barrier);
	return NULL;
}

/*
 * This thread only looks whether the others go on.  A signal, as from
 * alarm(3), would wake them up and hide that they don't.
 */
static void
race(void (*make)(void), ssize_t (*func)(int))
{
	struct sigaction sa;
	pthread_t t[2];
	unsigned int last, now = 0, same = 0;

	use = func;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_IGN;
	ATF_REQUIRE_EQ(sigaction(SIGPIPE, &sa, NULL), 0);
	ATF_REQUIRE_EQ(pthread_barrier_init(&barrier, NULL, 2), 0);
	ATF_REQUIRE_EQ(pthread_create(&t[0], NULL, user, NULL), 0);
	ATF_REQUIRE_EQ(pthread_create(&t[1], NULL, closer, &make), 0);

	while (now != ROUNDS) {
		(void)usleep(100000);
		last = now;
		now = atomic_load(&nrounds);
		same = now == last ? same + 1 : 0;
		if (same == 50)
			atf_tc_fail("close() hangs after %u rounds", now);
	}
	ATF_REQUIRE_EQ(pthread_join(t[0], NULL), 0);
	ATF_REQUIRE_EQ(pthread_join(t[1], NULL), 0);
}

static void
make_pipe(void)
{

	ATF_REQUIRE_EQ(pipe(fds), 0);
}

static void
make_pipe_writer(void)
{
	int p[2];

	ATF_REQUIRE_EQ(pipe(p), 0);
	fds[0] = p[1];
	fds[1] = p[0];
}

static void
make_socket(void)
{

	ATF_REQUIRE_EQ(socketpair(AF_LOCAL, SOCK_STREAM, 0, fds), 0);
}

static void
make_eventfd(void)
{

	ATF_REQUIRE((fds[0] = eventfd(0, 0)) != -1);
	fds[1] = -1;
}

static void
make_timerfd(void)
{

	ATF_REQUIRE((fds[0] = timerfd_create(CLOCK_MONOTONIC, 0)) != -1);
	fds[1] = -1;
}

static void
make_kqueue(void)
{

	ATF_REQUIRE((fds[0] = kqueue()) != -1);
	fds[1] = -1;
}

#define	RACE(name, make, func, descr)					\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", "close() while " descr);		\
	atf_tc_set_md_var(tc, "timeout", "120");			\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	race(make, func);						\
}

RACE(pipe_read, make_pipe, use_read, "a thread reads from a pipe")
RACE(pipe_write, make_pipe_writer, use_write, "a thread writes to a pipe")
RACE(socket_read, make_socket, use_read, "a thread reads from a socket")
RACE(socket_write, make_socket, use_write, "a thread writes to a socket")
RACE(eventfd_read, make_eventfd, use_read, "a thread reads from an eventfd")
RACE(timerfd_read, make_timerfd, use_read, "a thread reads from a timerfd")
RACE(kqueue_wait, make_kqueue, use_kevent, "a thread waits for a kqueue")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, pipe_read);
	ATF_TP_ADD_TC(tp, pipe_write);
	ATF_TP_ADD_TC(tp, socket_read);
	ATF_TP_ADD_TC(tp, socket_write);
	ATF_TP_ADD_TC(tp, eventfd_read);
	ATF_TP_ADD_TC(tp, timerfd_read);
	ATF_TP_ADD_TC(tp, kqueue_wait);

	return atf_no_error();
}
