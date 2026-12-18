/*	$NetBSD: t_fcntl.c,v 1.4 2023/08/05 08:05:16 riastradh Exp $	*/

/*-
 * Copyright (c) 2019 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Christos Zoulas.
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

#include <sys/param.h>
#include <sys/types.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <atf-c.h>
#include <fcntl.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

ATF_TC(getpath_vnode);
ATF_TC_HEAD(getpath_vnode, tc)
{  

	atf_tc_set_md_var(tc, "descr", "Checks fcntl(2) F_GETPATH for vnodes");
}

static const struct {
	const char *name;
	int rv;
} files[] = {
	{ "/bin/ls", 0 },
	{ "/bin/sh", 0 },
	{ "/dev/zero", 0 },
	{ "/dev/null", 0 },
	{ "/sbin/chown", 0 },
	{ "/", ENOENT },
};

ATF_TC_BODY(getpath_vnode, tc)
{
	char path[MAXPATHLEN];
	int fd, rv;

	for (size_t i = 0; i < __arraycount(files); i++) {
		fd = open(files[i].name, O_RDONLY|O_NOFOLLOW);
		ATF_REQUIRE_MSG(fd != -1, "Cannot open `%s'", files[i].name);
		rv = fcntl(fd, F_GETPATH, path);
		if (files[i].rv) {
			ATF_REQUIRE_MSG(errno == files[i].rv,
			    "Unexpected error %d != %d for `%s'", errno,
			    files[i].rv, files[i].name); 
		} else {
			ATF_REQUIRE_MSG(rv != -1,
			    "Can't get path for `%s' (%s)", files[i].name,
			    strerror(errno));
			ATF_REQUIRE_MSG(strcmp(files[i].name, path) == 0,
			    "Bad name `%s' != `%s'", path, files[i].name);
		close(fd);
		}
	}
}

ATF_TC(getpath_memfd);
ATF_TC_HEAD(getpath_memfd, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Checks fcntl(2) F_GETPATH for fds created by memfd_create");
}

#define	MEMFD_NAME(name)	{ name, "memfd:" name }
static const struct {
	const char *bare;
	const char *prefixed;
} memfd_names[] = {
	MEMFD_NAME(""),
	MEMFD_NAME("some text"),
	MEMFD_NAME("memfd:"),
	MEMFD_NAME("../\\"),
};

ATF_TC_BODY(getpath_memfd, tc)
{
	char path[MAXPATHLEN];
	int fd, rv;

	for (size_t i = 0; i < __arraycount(memfd_names); i++) {
		fd = memfd_create(memfd_names[i].bare, 0);
		ATF_CHECK_MSG(fd != -1, "Failed to create memfd (%s)",
		    strerror(errno));
		if (fd == -1)
			continue;
		rv = fcntl(fd, F_GETPATH, path);
		ATF_CHECK_MSG(rv != -1, "Can't get path `%s' (%s)",
		    memfd_names[i].bare, strerror(errno));
		if (rv == -1)
			goto next;
		ATF_CHECK_MSG(strcmp(memfd_names[i].prefixed, path) == 0,
		    "Bad name `%s' != `%s'", path, memfd_names[i].prefixed);
next:		close(fd);
	}
}

/*
 * The unix socket garbage collector keeps its marks in each file's
 * f_flag, and leaves FSCAN set on every file that existed while it ran.
 * F_GETFL must not report them.
 */
ATF_TC(getfl_gc_marks);
ATF_TC_HEAD(getfl_gc_marks, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "F_GETFL reports only status flags after a unix socket "
	    "garbage collection");
}

static int
inflight(void)
{
	int n;
	size_t len = sizeof(n);

	ATF_REQUIRE_MSG(sysctlbyname("net.local.inflight", &n, &len,
		NULL, 0) == 0, "sysctl net.local.inflight: %s",
	    strerror(errno));
	return n;
}

static void
send_fd(int s, int fd)
{
	char buf[CMSG_SPACE(sizeof(int))], c = 0;
	struct iovec iov = { .iov_base = &c, .iov_len = 1 };
	struct msghdr msg = {
		.msg_iov = &iov, .msg_iovlen = 1,
		.msg_control = buf, .msg_controllen = sizeof(buf),
	};
	struct cmsghdr *cmsg;

	memset(buf, 0, sizeof(buf));
	cmsg = CMSG_FIRSTHDR(&msg);
	cmsg->cmsg_level = SOL_SOCKET;
	cmsg->cmsg_type = SCM_RIGHTS;
	cmsg->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(cmsg), &fd, sizeof(int));
	ATF_REQUIRE_MSG(sendmsg(s, &msg, 0) == 1, "sendmsg: %s",
	    strerror(errno));
}

ATF_TC_BODY(getfl_gc_marks, tc)
{
	struct timespec start, now;
	int target[2], cycle[2], kick[2], before, fl;

	ATF_REQUIRE(socketpair(AF_UNIX, SOCK_STREAM, 0, target) == 0);
	fl = fcntl(target[0], F_GETFL);
	ATF_REQUIRE_EQ_MSG(fl, O_RDWR, "F_GETFL %#x before", fl);

	/*
	 * An unreachable cycle: each end of a pair is queued, in flight,
	 * on the other end, and then both descriptors are closed.  Only
	 * the garbage collector can free it.  It runs when a unix socket
	 * is torn down while rights are in flight, so the wait below
	 * tears down a fresh pair each round.
	 */
	ATF_REQUIRE(socketpair(AF_UNIX, SOCK_STREAM, 0, cycle) == 0);
	send_fd(cycle[0], cycle[0]);
	send_fd(cycle[1], cycle[1]);
	before = inflight();
	ATF_REQUIRE(before >= 2);
	ATF_REQUIRE(close(cycle[0]) == 0);
	ATF_REQUIRE(close(cycle[1]) == 0);

	/* Wait until the collector has freed the cycle, so it has run. */
	ATF_REQUIRE(clock_gettime(CLOCK_MONOTONIC, &start) == 0);
	while (inflight() > before - 2) {
		ATF_REQUIRE(socketpair(AF_UNIX, SOCK_STREAM, 0, kick) == 0);
		ATF_REQUIRE(close(kick[0]) == 0);
		ATF_REQUIRE(close(kick[1]) == 0);
		ATF_REQUIRE(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
		if (now.tv_sec - start.tv_sec > 10)
			atf_tc_fail("garbage collector did not free the "
			    "cycle within 10 s (inflight %d, was %d)",
			    inflight(), before);
		usleep(1000);
	}

	fl = fcntl(target[0], F_GETFL);
	ATF_CHECK_EQ_MSG(fl, O_RDWR, "F_GETFL %#x after collection", fl);
	fl = fcntl(target[1], F_GETFL);
	ATF_CHECK_EQ_MSG(fl, O_RDWR, "F_GETFL %#x after collection", fl);
}

ATF_TC(owner_ex);
ATF_TC_HEAD(owner_ex, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "F_GETOWN_EX/F_SETOWN_EX set and report the SIGURG owner");
}

ATF_TC_BODY(owner_ex, tc)
{
	struct f_owner_ex o;
	int s;

	s = socket(AF_INET, SOCK_STREAM, 0);
	ATF_REQUIRE_MSG(s != -1, "socket: %s", strerror(errno));

	o.type = F_OWNER_PID;
	o.pid = getpid();
	ATF_REQUIRE_MSG(fcntl(s, F_SETOWN_EX, &o) == 0, "F_SETOWN_EX: %s",
	    strerror(errno));
	memset(&o, 0x55, sizeof(o));
	ATF_REQUIRE_MSG(fcntl(s, F_GETOWN_EX, &o) == 0, "F_GETOWN_EX: %s",
	    strerror(errno));
	ATF_CHECK_EQ(o.type, F_OWNER_PID);
	ATF_CHECK_EQ(o.pid, getpid());
	ATF_CHECK_EQ(fcntl(s, F_GETOWN), getpid());

	o.type = F_OWNER_PGRP;
	o.pid = getpgrp();
	ATF_REQUIRE_MSG(fcntl(s, F_SETOWN_EX, &o) == 0, "F_SETOWN_EX: %s",
	    strerror(errno));
	memset(&o, 0x55, sizeof(o));
	ATF_REQUIRE(fcntl(s, F_GETOWN_EX, &o) == 0);
	ATF_CHECK_EQ(o.type, F_OWNER_PGRP);
	ATF_CHECK_EQ(o.pid, getpgrp());
	ATF_CHECK_EQ(fcntl(s, F_GETOWN), -getpgrp());

	/* pid 0: no owner */
	o.type = F_OWNER_PID;
	o.pid = 0;
	ATF_REQUIRE(fcntl(s, F_SETOWN_EX, &o) == 0);
	ATF_REQUIRE(fcntl(s, F_GETOWN_EX, &o) == 0);
	ATF_CHECK_EQ(o.pid, 0);

	o.type = 42;
	o.pid = getpid();
	ATF_CHECK_ERRNO(EINVAL, fcntl(s, F_SETOWN_EX, &o) == -1);
	o.type = F_OWNER_PID;
	o.pid = -1;
	ATF_CHECK_ERRNO(EINVAL, fcntl(s, F_SETOWN_EX, &o) == -1);
	o.type = F_OWNER_PGRP;
	ATF_CHECK_ERRNO(EINVAL, fcntl(s, F_SETOWN_EX, &o) == -1);
	(void)close(s);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, getpath_vnode);
	ATF_TP_ADD_TC(tp, getpath_memfd);
	ATF_TP_ADD_TC(tp, getfl_gc_marks);
	ATF_TP_ADD_TC(tp, owner_ex);

	return atf_no_error();
}
