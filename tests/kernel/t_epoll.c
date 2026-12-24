/*	$NetBSD: t_epoll.c,v 1.2 2023/07/30 18:31:14 christos Exp $	*/

/*-
 * Copyright (c) 2023 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Theodore Preduta.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#include <sys/cdefs.h>
__RCSID("$NetBSD: t_epoll.c,v 1.2 2023/07/30 18:31:14 christos Exp $");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/fcntl.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <util.h>

#include <atf-c.h>

/*
 * libc has no epoll functions and their header is not installed, as programs
 * take them for a sign of Linux.  The system calls serve its programs.
 */
#include <sys/sys/epoll.h>

#include "h_macros.h"

int
epoll_create1(int flags)
{

	return syscall(SYS_epoll_create1, flags);
}

int
epoll_create(int size)
{

	if (size <= 0) {
		errno = EINVAL;
		return -1;
	}
	return epoll_create1(0);
}

int
epoll_ctl(int epfd, int op, int fd, struct epoll_event *event)
{

	return syscall(SYS_epoll_ctl, epfd, op, fd, event);
}

int
epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout)
{
	struct timespec ts = {
		.tv_sec = timeout / 1000,
		.tv_nsec = timeout % 1000 * 1000000,
	};

	return syscall(SYS_epoll_pwait2, epfd, events, maxevents,
	    timeout >= 0 ? &ts : NULL, NULL);
}

ATF_TC(create_size);
ATF_TC_HEAD(create_size, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that epoll_create requires a non-positive size");
}
ATF_TC_BODY(create_size, tc)
{
	ATF_REQUIRE_EQ_MSG(epoll_create(-1), -1,
	    "epoll_create succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EINVAL, true);

	ATF_REQUIRE_EQ_MSG(epoll_create(0), -1,
	    "epoll_create succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EINVAL, true);

	RL(epoll_create(1));
}

ATF_TC(create_cloexec);
ATF_TC_HEAD(create_cloexec, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that epoll_create1 sets close on exec when desired");
}
ATF_TC_BODY(create_cloexec, tc)
{
	int fd;

	RL(fd = epoll_create1(0));
	ATF_REQUIRE_MSG((fcntl(fd, F_GETFD) & FD_CLOEXEC) == 0,
	    "Close on exec set unexpectedly.");

	RL(fd = epoll_create1(EPOLL_CLOEXEC));
	ATF_REQUIRE_MSG((fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0,
	    "Close on exec was not set.");
}

ATF_TC(bad_epfd);
ATF_TC_HEAD(bad_epfd, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that epoll_ctl detects an invalid epfd");
}
ATF_TC_BODY(bad_epfd, tc)
{
	int fd;
	struct epoll_event event;

	RL(fd = epoll_create1(0));
	event.events = EPOLLIN;

	ATF_REQUIRE_EQ_MSG(epoll_ctl(-1, EPOLL_CTL_ADD, fd, &event), -1,
	    "epoll_ctl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EBADF, true);
}

ATF_TC(bad_fd);
ATF_TC_HEAD(bad_fd, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that epoll_ctl detects an invalid fd");
}
ATF_TC_BODY(bad_fd, tc)
{
	int epfd;
	struct epoll_event event;

	RL(epfd = epoll_create1(0));
	event.events = EPOLLIN;

	ATF_REQUIRE_EQ_MSG(epoll_ctl(epfd, EPOLL_CTL_ADD, -1, &event), -1,
	    "epoll_ctl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EBADF, true);
}

ATF_TC(double_add);
ATF_TC_HEAD(double_add, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that epoll_ctl detects if a fd has already been added");
}
ATF_TC_BODY(double_add, tc)
{
	int epfd, fd;
	struct epoll_event event;

	RL(epfd = epoll_create1(0));
	RL(fd = epoll_create1(0));
	event.events = EPOLLIN;

	RL(epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &event));

	ATF_REQUIRE_EQ_MSG(epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &event), -1,
	    "epoll_ctl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EEXIST, true);
}

ATF_TC(not_added);
ATF_TC_HEAD(not_added, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that epoll_ctl detects if a fd has not been added");
}
ATF_TC_BODY(not_added, tc)
{
	int epfd, fd;
	struct epoll_event event;

	RL(epfd = epoll_create1(0));
	RL(fd = epoll_create1(0));
	event.events = EPOLLIN;

	ATF_REQUIRE_EQ_MSG(epoll_ctl(epfd, EPOLL_CTL_MOD, fd, &event), -1,
	    "epoll_ctl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(ENOENT, true);

	ATF_REQUIRE_EQ_MSG(epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL), -1,
	    "epoll_ctl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(ENOENT, true);
}

ATF_TC(watching_self);
ATF_TC_HEAD(watching_self, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that epoll disallows watching itself");
}
ATF_TC_BODY(watching_self, tc)
{
	int epfd;
	struct epoll_event event;

	RL(epfd = epoll_create1(0));
	ATF_REQUIRE_EQ_MSG(epoll_ctl(epfd, EPOLL_CTL_ADD, epfd, &event), -1,
	    "epoll_ctl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(EINVAL, true);
}

ATF_TC(watch_loops);
ATF_TC_HEAD(watch_loops, tc)
{

	atf_tc_set_md_var(tc, "descr", "Checks that epoll disallows loops");
}
ATF_TC_BODY(watch_loops, tc)
{
        int epfd1, epfd2;
	struct epoll_event event;

	event.events = EPOLLIN;
	RL(epfd1 = epoll_create1(0));
	RL(epfd2 = epoll_create1(0));
	RL(epoll_ctl(epfd1, EPOLL_CTL_ADD, epfd2, &event));
	ATF_REQUIRE_EQ_MSG(epoll_ctl(epfd2, EPOLL_CTL_ADD, epfd1, &event), -1,
	    "epoll_ctl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(ELOOP, true);
}

ATF_TC(watch_depth);
ATF_TC_HEAD(watch_depth, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that epoll fails when the watch depth exceeds 5");
}
ATF_TC_BODY(watch_depth, tc)
{
	int epfd, tmp;
	struct epoll_event event;

	event.events = EPOLLIN;
	RL(epfd = epoll_create1(0));
	for (size_t i = 0; i < 4; i++) {
		RL(tmp = epoll_create1(0));
		RL(epoll_ctl(tmp, EPOLL_CTL_ADD, epfd, &event));
		epfd = tmp;
	}
	RL(tmp = epoll_create1(0));
	ATF_REQUIRE_EQ_MSG(epoll_ctl(tmp, EPOLL_CTL_ADD, epfd, &event), -1,
	    "epoll_ctl succeeded unexpectedly");
	ATF_REQUIRE_ERRNO(ELOOP, true);
}

/* What epoll_wait() says now about the only descriptor of epfd. */
static uint32_t
now(int epfd)
{
	struct epoll_event ev[4];
	int n;

	memset(ev, 0xff, sizeof(ev));
	RL(n = epoll_wait(epfd, ev, 4, 0));
	ATF_REQUIRE_MSG(n <= 1, "%d results for one descriptor", n);
	if (n == 0)
		return 0;
	ATF_CHECK_EQ(ev[0].data.u64, 0x123456789abcdef0ULL);
	return ev[0].events;
}

static void
ctl(int epfd, int op, int fd, uint32_t events)
{
	struct epoll_event ev;

	memset(&ev, 0, sizeof(ev));
	ev.events = events;
	ev.data.u64 = 0x123456789abcdef0ULL;
	RL(epoll_ctl(epfd, op, fd, &ev));
}

/*
 * epoll must say what poll() says, for all sets of events that a program
 * may ask for.
 */
static void
same_as_poll(int fd, const char *what)
{
	static const struct {
		uint32_t e;
		short p;
	} bits[] = {
		{ EPOLLIN, POLLIN }, { EPOLLOUT, POLLOUT },
		{ EPOLLPRI, POLLPRI }, { EPOLLRDHUP, POLLRDHUP },
		{ EPOLLRDNORM, POLLRDNORM },
	};
	int epfd;

	RL(epfd = epoll_create1(0));
	ctl(epfd, EPOLL_CTL_ADD, fd, 0);
	for (u_int m = 0; m < 1U << __arraycount(bits); m++) {
		struct pollfd pfd = { .fd = fd };
		uint32_t events = 0, want = 0, got;

		for (u_int i = 0; i < __arraycount(bits); i++) {
			if (m & (1U << i)) {
				events |= bits[i].e;
				pfd.events |= bits[i].p;
			}
		}
		RL(poll(&pfd, 1, 0));
		for (u_int i = 0; i < __arraycount(bits); i++) {
			if (pfd.revents & bits[i].p)
				want |= bits[i].e;
		}
		if (pfd.revents & POLLHUP)
			want |= EPOLLHUP;
		if (pfd.revents & POLLERR)
			want |= EPOLLERR;

		ctl(epfd, EPOLL_CTL_MOD, fd, events);
		got = now(epfd);
		ATF_CHECK_EQ_MSG(got, want,
		    "%s, asked for %#x: epoll %#x, poll %#x",
		    what, events, got, want);
	}
	RL(close(epfd));
}

ATF_TC(like_poll);
ATF_TC_HEAD(like_poll, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that epoll reports the same events as poll");
}
ATF_TC_BODY(like_poll, tc)
{
	struct termios t;
	int s[2], p[2], m, sl;

	RL(socketpair(AF_LOCAL, SOCK_STREAM, 0, s));
	same_as_poll(s[0], "socket");
	RL(write(s[1], "x", 1));
	same_as_poll(s[0], "socket with data");
	RL(shutdown(s[1], SHUT_WR));
	same_as_poll(s[0], "socket with data, peer shut down");
	RL(close(s[1]));
	same_as_poll(s[0], "socket with data, peer closed");
	RL(close(s[0]));

	RL(pipe(p));
	same_as_poll(p[0], "empty pipe, reader");
	same_as_poll(p[1], "empty pipe, writer");
	RL(write(p[1], "x", 1));
	same_as_poll(p[0], "pipe with data, reader");
	RL(close(p[1]));
	same_as_poll(p[0], "pipe with data, writer closed");
	RL(close(p[0]));
	RL(pipe(p));
	RL(close(p[0]));
	same_as_poll(p[1], "pipe, reader closed");
	RL(close(p[1]));

	RL(openpty(&m, &sl, NULL, NULL, NULL));
	RL(tcgetattr(sl, &t));
	cfmakeraw(&t);
	RL(tcsetattr(sl, TCSANOW, &t));
	same_as_poll(m, "pty master");
	same_as_poll(sl, "pty slave");
	RL(write(sl, "x", 1));
	same_as_poll(m, "pty master with data");
	RL(close(m));
	same_as_poll(sl, "pty slave, master closed");
	RL(close(sl));
}

ATF_TC(hangup_unasked);
ATF_TC_HEAD(hangup_unasked, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that a hang-up is reported without being asked for");
}
ATF_TC_BODY(hangup_unasked, tc)
{
	struct epoll_event ev;
	int epfd, p[2], n;
	pid_t pid;

	RL(pipe(p));
	RL(epfd = epoll_create1(0));
	ctl(epfd, EPOLL_CTL_ADD, p[0], 0);
	ATF_CHECK_EQ(now(epfd), 0);

	RL(pid = fork());
	if (pid == 0) {
		usleep(200000);
		_exit(0);	/* the last writer */
	}
	RL(close(p[1]));
	RL(n = epoll_wait(epfd, &ev, 1, 10000));
	ATF_REQUIRE_EQ_MSG(n, 1, "the hang-up was not reported");
	ATF_CHECK_EQ_MSG(ev.events, EPOLLHUP, "%#x", ev.events);
	RL(waitpid(pid, NULL, 0));
}

ATF_TC(only_asked);
ATF_TC_HEAD(only_asked, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that EPOLLOUT and EPOLLWRNORM are told apart");
}
ATF_TC_BODY(only_asked, tc)
{
	static const uint32_t asks[] = {
		EPOLLOUT, EPOLLWRNORM, EPOLLOUT | EPOLLWRNORM, 0,
	};
	int epfd, s[2];

	RL(epfd = epoll_create1(0));
	RL(socketpair(AF_UNIX, SOCK_STREAM, 0, s));
	ctl(epfd, EPOLL_CTL_ADD, s[0], 0);
	for (size_t i = 0; i < __arraycount(asks); i++) {
		ctl(epfd, EPOLL_CTL_MOD, s[0], asks[i]);
		ATF_CHECK_EQ_MSG(now(epfd), asks[i],
		    "asked for %#x, got %#x", asks[i], now(epfd));
	}
}

ATF_TC(unasked_sleeps);
ATF_TC_HEAD(unasked_sleeps, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that epoll_wait sleeps if there is only what nobody "
	    "asked for");
}
ATF_TC_BODY(unasked_sleeps, tc)
{
	struct timespec t0, t1, c0, c1;
	struct epoll_event ev;
	int epfd, s[2], n;

	RL(socketpair(AF_LOCAL, SOCK_STREAM, 0, s));
	RL(epfd = epoll_create1(0));
	ctl(epfd, EPOLL_CTL_ADD, s[0], EPOLLPRI);
	RL(write(s[1], "x", 1));

	RL(clock_gettime(CLOCK_MONOTONIC, &t0));
	RL(clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &c0));
	RL(n = epoll_wait(epfd, &ev, 1, 1000));
	RL(clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &c1));
	RL(clock_gettime(CLOCK_MONOTONIC, &t1));
	ATF_CHECK_EQ(n, 0);
	timespecsub(&t1, &t0, &t1);
	timespecsub(&c1, &c0, &c1);
	ATF_CHECK_MSG(t1.tv_sec >= 1, "returned after %ld ms",
	    t1.tv_nsec / 1000000);
	ATF_CHECK_MSG(c1.tv_sec == 0 && c1.tv_nsec < 500000000,
	    "used %jd.%09ld s of CPU time", (intmax_t)c1.tv_sec, c1.tv_nsec);
}

ATF_TC(edge);
ATF_TC_HEAD(edge, tc)
{

	atf_tc_set_md_var(tc, "descr", "Checks EPOLLET");
}
ATF_TC_BODY(edge, tc)
{
	char buf[8];
	int epfd, s[2];

	RL(socketpair(AF_LOCAL, SOCK_STREAM, 0, s));
	RL(epfd = epoll_create1(0));
	ctl(epfd, EPOLL_CTL_ADD, s[0], EPOLLIN | EPOLLOUT | EPOLLET);
	ATF_CHECK_EQ(now(epfd), EPOLLOUT);
	ATF_CHECK_EQ(now(epfd), 0);
	RL(write(s[1], "x", 1));
	ATF_CHECK_EQ(now(epfd), EPOLLIN | EPOLLOUT);
	ATF_CHECK_EQ(now(epfd), 0);
	/* More data is news, though there was some before. */
	RL(write(s[1], "x", 1));
	ATF_CHECK_EQ(now(epfd), EPOLLIN | EPOLLOUT);
	ATF_CHECK_EQ(now(epfd), 0);
	/* So is asking again. */
	ctl(epfd, EPOLL_CTL_MOD, s[0], EPOLLIN | EPOLLET);
	ATF_CHECK_EQ(now(epfd), EPOLLIN);
	ATF_CHECK_EQ(now(epfd), 0);
	RL(read(s[0], buf, sizeof(buf)));
	ATF_CHECK_EQ(now(epfd), 0);
}

ATF_TC(oneshot);
ATF_TC_HEAD(oneshot, tc)
{

	atf_tc_set_md_var(tc, "descr", "Checks EPOLLONESHOT");
}
ATF_TC_BODY(oneshot, tc)
{
	int epfd, s[2];

	RL(socketpair(AF_LOCAL, SOCK_STREAM, 0, s));
	RL(epfd = epoll_create1(0));
	ctl(epfd, EPOLL_CTL_ADD, s[0], EPOLLIN | EPOLLONESHOT);
	ATF_CHECK_EQ(now(epfd), 0);
	RL(write(s[1], "x", 1));
	ATF_CHECK_EQ(now(epfd), EPOLLIN);
	ATF_CHECK_EQ(now(epfd), 0);
	/* Not removed: it can't be added, and is armed again with MOD. */
	ATF_CHECK_ERRNO(EEXIST, epoll_ctl(epfd, EPOLL_CTL_ADD, s[0],
	    &(struct epoll_event){ .events = EPOLLIN }) == -1);
	RL(write(s[1], "x", 1));
	ATF_CHECK_EQ(now(epfd), 0);
	ctl(epfd, EPOLL_CTL_MOD, s[0], EPOLLIN | EPOLLONESHOT);
	ATF_CHECK_EQ(now(epfd), EPOLLIN);
	ATF_CHECK_EQ(now(epfd), 0);
	RL(epoll_ctl(epfd, EPOLL_CTL_DEL, s[0], NULL));
	ATF_CHECK_ERRNO(ENOENT,
	    epoll_ctl(epfd, EPOLL_CTL_DEL, s[0], NULL) == -1);
}

ATF_TC(nested);
ATF_TC_HEAD(nested, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks an epoll instance that watches another one");
}
ATF_TC_BODY(nested, tc)
{
	struct epoll_event ev;
	struct pollfd pfd;
	int outer, inner, s[2], n;
	pid_t pid;
	char c;

	RL(socketpair(AF_LOCAL, SOCK_STREAM, 0, s));
	RL(inner = epoll_create1(0));
	RL(outer = epoll_create1(0));
	ctl(inner, EPOLL_CTL_ADD, s[0], EPOLLIN);
	ctl(outer, EPOLL_CTL_ADD, inner, EPOLLIN);
	pfd = (struct pollfd){ .fd = inner, .events = POLLIN };

	ATF_CHECK_EQ(now(outer), 0);
	RL(n = poll(&pfd, 1, 0));
	ATF_CHECK_EQ(n, 0);

	RL(write(s[1], "x", 1));
	ATF_CHECK_EQ(now(outer), EPOLLIN);
	ATF_CHECK_EQ(now(outer), EPOLLIN);
	RL(n = poll(&pfd, 1, 0));
	ATF_CHECK_EQ(n, 1);

	/* The data is gone: the inner one has nothing to report. */
	RL(read(s[0], &c, 1));
	RL(n = poll(&pfd, 1, 0));
	ATF_CHECK_EQ(n, 0);
	ATF_CHECK_EQ(now(outer), 0);
	ATF_CHECK_EQ(now(inner), 0);

	/* Wake up through both, and through poll. */
	for (int i = 0; i < 2; i++) {
		RL(pid = fork());
		if (pid == 0) {
			usleep(200000);
			_exit(write(s[1], "x", 1) != 1);
		}
		if (i == 0)
			RL(n = epoll_wait(outer, &ev, 1, 10000));
		else
			RL(n = poll(&pfd, 1, 10000));
		ATF_CHECK_EQ_MSG(n, 1, "not woken up, %d", i);
		RL(read(s[0], &c, 1));
		RL(waitpid(pid, NULL, 0));
	}
}

ATF_TC(nested_edge);
ATF_TC_HEAD(nested_edge, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks EPOLLET on another epoll instance");
}
ATF_TC_BODY(nested_edge, tc)
{
	int outer, inner, s[2];

	RL(socketpair(AF_LOCAL, SOCK_STREAM, 0, s));
	RL(inner = epoll_create1(0));
	RL(outer = epoll_create1(0));
	ctl(inner, EPOLL_CTL_ADD, s[0], EPOLLIN);
	ctl(outer, EPOLL_CTL_ADD, inner, EPOLLIN | EPOLLET);
	ATF_CHECK_EQ(now(outer), 0);
	for (int i = 0; i < 3; i++) {
		RL(write(s[1], "x", 1));
		ATF_CHECK_EQ_MSG(now(outer), EPOLLIN, "write %d", i);
		ATF_CHECK_EQ(now(outer), 0);
	}
}

#define	NWAITERS	4

static void *
wait_one(void *arg)
{
	struct epoll_event ev;
	int n;

	do {
		n = epoll_wait(*(int *)arg, &ev, 1, 10000);
	} while (n == -1 && errno == EINTR);
	return (void *)(intptr_t)(n == 1 ? ev.data.fd : -1);
}

ATF_TC(waiters);
ATF_TC_HEAD(waiters, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that several threads that wait get one event each");
}
ATF_TC_BODY(waiters, tc)
{
	struct epoll_event ev;
	pthread_t t[NWAITERS];
	int epfd, s[NWAITERS][2];
	u_int seen = 0;
	void *r;

	RL(epfd = epoll_create1(0));
	for (int i = 0; i < NWAITERS; i++) {
		RL(socketpair(AF_LOCAL, SOCK_STREAM, 0, s[i]));
		memset(&ev, 0, sizeof(ev));
		ev.events = EPOLLIN | EPOLLET;
		ev.data.fd = i;
		RL(epoll_ctl(epfd, EPOLL_CTL_ADD, s[i][0], &ev));
	}
	for (int i = 0; i < NWAITERS; i++)
		RZ(pthread_create(&t[i], NULL, wait_one, &epfd));
	usleep(300000);
	for (int i = 0; i < NWAITERS; i++)
		RL(write(s[i][1], "x", 1));
	for (int i = 0; i < NWAITERS; i++) {
		RZ(pthread_join(t[i], &r));
		ATF_REQUIRE_MSG((intptr_t)r != -1, "a thread got nothing");
		seen |= 1U << (intptr_t)r;
	}
	ATF_CHECK_EQ_MSG(seen, (1U << NWAITERS) - 1, "%#x", seen);
}

static void
on_alarm(int sig)
{
}

ATF_TC(interrupted);
ATF_TC_HEAD(interrupted, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks that a signal ends epoll_wait");
}
ATF_TC_BODY(interrupted, tc)
{
	struct sigaction sa = { .sa_handler = on_alarm,
	    .sa_flags = SA_RESTART };
	struct epoll_event ev;
	int epfd;

	RL(sigaction(SIGALRM, &sa, NULL));
	RL(epfd = epoll_create1(0));
	alarm(1);
	ATF_CHECK_ERRNO(EINTR, epoll_wait(epfd, &ev, 1, 10000) == -1);
}

static void *
wait_closed(void *arg)
{
	struct epoll_event ev;
	int n = epoll_wait(*(int *)arg, &ev, 1, 10000);

	return (void *)(intptr_t)(n == -1 ? errno : 0);
}

ATF_TC(closed);
ATF_TC_HEAD(closed, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks closing descriptors: a watched one and the instance");
}
ATF_TC_BODY(closed, tc)
{
	pthread_t t;
	int epfd, s[2];
	void *r;

	RL(socketpair(AF_LOCAL, SOCK_STREAM, 0, s));
	RL(epfd = epoll_create1(0));
	ctl(epfd, EPOLL_CTL_ADD, s[0], EPOLLIN);
	RL(write(s[1], "x", 1));
	RL(close(s[0]));
	ATF_CHECK_EQ(now(epfd), 0);

	RZ(pthread_create(&t, NULL, wait_closed, &epfd));
	usleep(300000);
	RL(close(epfd));
	RZ(pthread_join(t, &r));
	ATF_CHECK_EQ_MSG((intptr_t)r, EBADF, "%s", strerror((intptr_t)r));
}

ATF_TC(not_a_queue);
ATF_TC_HEAD(not_a_queue, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks files that can't be watched, and limits of maxevents");
}
ATF_TC_BODY(not_a_queue, tc)
{
	struct epoll_event ev = { .events = EPOLLIN };
	int epfd, fd;

	RL(epfd = epoll_create1(0));
	RL(fd = open("file", O_RDWR | O_CREAT, 0600));
	ATF_CHECK_ERRNO(EPERM, epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev) == -1);
	ATF_CHECK_ERRNO(EINVAL, epoll_wait(fd, &ev, 1, 0) == -1);
	ATF_CHECK_ERRNO(EINVAL, epoll_wait(epfd, &ev, 0, 0) == -1);
	ATF_CHECK_ERRNO(EINVAL, epoll_wait(epfd, &ev, -1, 0) == -1);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, create_size);
	ATF_TP_ADD_TC(tp, create_cloexec);
	ATF_TP_ADD_TC(tp, bad_epfd);
	ATF_TP_ADD_TC(tp, bad_fd);
	ATF_TP_ADD_TC(tp, double_add);
	ATF_TP_ADD_TC(tp, not_added);
	ATF_TP_ADD_TC(tp, watching_self);
	ATF_TP_ADD_TC(tp, watch_loops);
	ATF_TP_ADD_TC(tp, watch_depth);
	ATF_TP_ADD_TC(tp, like_poll);
	ATF_TP_ADD_TC(tp, hangup_unasked);
	ATF_TP_ADD_TC(tp, only_asked);
	ATF_TP_ADD_TC(tp, unasked_sleeps);
	ATF_TP_ADD_TC(tp, edge);
	ATF_TP_ADD_TC(tp, oneshot);
	ATF_TP_ADD_TC(tp, nested);
	ATF_TP_ADD_TC(tp, nested_edge);
	ATF_TP_ADD_TC(tp, waiters);
	ATF_TP_ADD_TC(tp, interrupted);
	ATF_TP_ADD_TC(tp, closed);
	ATF_TP_ADD_TC(tp, not_a_queue);

	return atf_no_error();
}
