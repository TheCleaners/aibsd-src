/*	$NetBSD: t_sendrecv.c,v 1.8 2021/03/28 17:30:01 christos Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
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
#include <sys/cdefs.h>
__RCSID("$NetBSD: t_sendrecv.c,v 1.8 2021/03/28 17:30:01 christos Exp $");

#include <atf-c.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/wait.h>

#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sched.h>
#include <unistd.h>
#include <signal.h>


#define COUNT 100

union packet {
	uint8_t buf[1316];
	uintmax_t seq;
};

static volatile sig_atomic_t rdied;

static void
handle_sigchld(__unused int pid)
{

	rdied = 1;
}

static void
sender(int sd)
{
	union packet p;
	ssize_t n;
	p.seq = 0;
	for (size_t i = 0; i < COUNT; i++) {
		for (; (n = send(sd, &p, sizeof(p), 0)) == sizeof(p);
		    p.seq++)
			continue;
//		printf(">>%zd %d %ju\n", n, errno, p.seq);
		ATF_REQUIRE_MSG(errno == ENOBUFS, "send %s", strerror(errno));
	}
	close(sd);
//	printf("sender done\n");
}

static void
receiver(int sd)
{
	union packet p;
	ssize_t n;
	uintmax_t seq = 0;

	for (size_t i = 0; i < COUNT; i++) {
		if (rdied)
			return;
		while ((n = recv(sd, &p, sizeof(p), 0), sizeof(p))
		    == sizeof(p))
		{
			if (rdied)
				return;
			if (p.seq != seq)
				printf("%ju != %ju\n", p.seq, seq);
			if (seq % 10 == 0)
				sched_yield();
			seq = p.seq + 1;
		}
//		printf("<<%zd %d %ju\n", n, errno, seq);
		if (n == 0)
			return;
		ATF_REQUIRE_EQ(n, -1);
		ATF_REQUIRE_MSG(errno == ENOBUFS, "recv %s", strerror(errno));
	}
	close(sd);
}

static void
sendrecv(int rerror)
{
	int fd[2], sd[2], error;
	char c = 0;
	struct sigaction sa;

	error = socketpair(AF_UNIX, SOCK_DGRAM, 0, sd);
	ATF_REQUIRE_MSG(error != -1, "socketpair failed (%s)", strerror(errno));
	error = pipe(fd);
	ATF_REQUIRE_MSG(error != -1, "pipe failed (%s)", strerror(errno));

	for (size_t i = 0; i < __arraycount(sd); i++) {
		error = setsockopt(sd[i], SOL_SOCKET, SO_RERROR, &rerror,
		    sizeof(rerror));
		ATF_REQUIRE_MSG(error != -1,
		    "setsockopt(SO_RERROR) failed (%s)", strerror(errno));
	}

	memset(&sa, 0, sizeof(sa));
	sa.sa_flags = 0;
	sa.sa_handler = &handle_sigchld;
	sigemptyset(&sa.sa_mask);
	error = sigaction(SIGCHLD, &sa, 0);
	ATF_REQUIRE_MSG(error != -1, "sigaction failed (%s)",
	    strerror(errno));

	switch (fork()) {
	case -1:
		ATF_REQUIRE_MSG(errno == 0,
		    "fork failed (%s)", strerror(errno));
		__unreachable();
		/*NOTREACHED*/
	case 0:
		read(fd[1], &c, sizeof(c));
		sender(sd[0]);
		close(sd[0]);
		exit(EXIT_SUCCESS);
		/*NOTREACHED*/
	default:
		write(fd[0], &c, sizeof(c));
		receiver(sd[1]);
		return;
	}
}

ATF_TC(sendrecv_basic);

ATF_TC_HEAD(sendrecv_basic, tc)
{
	atf_tc_set_md_var(tc, "descr", "A basic test of send/recv(2)");
}

ATF_TC_BODY(sendrecv_basic, tc)
{
	sendrecv(0);
}

ATF_TC(sendrecv_rerror);

ATF_TC_HEAD(sendrecv_rerror, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test send/recv(2) with receiver error");
}

ATF_TC_BODY(sendrecv_rerror, tc)
{
	sendrecv(1);
}

/*
 * A control buffer may hold several headers; every SCM_RIGHTS one must
 * be passed (CMSG_NXTHDR walks them; sendmsg() sends "the ancillary
 * data" as a whole).  Anything that is not SCM_RIGHTS is refused, in
 * any position.
 */
static int
count_received_fds(int s, int *fdsout, int max)
{
	char cbuf[CMSG_SPACE(8 * sizeof(int))];
	struct msghdr msg;
	struct cmsghdr *cm;
	struct iovec iov;
	char c;
	int n = 0;

	memset(&msg, 0, sizeof(msg));
	iov.iov_base = &c;
	iov.iov_len = 1;
	msg.msg_iov = &iov;
	msg.msg_iovlen = 1;
	msg.msg_control = cbuf;
	msg.msg_controllen = sizeof(cbuf);
	if (recvmsg(s, &msg, 0) != 1)
		return -1;
	for (cm = CMSG_FIRSTHDR(&msg); cm != NULL; cm = CMSG_NXTHDR(&msg, cm)) {
		if (cm->cmsg_level != SOL_SOCKET || cm->cmsg_type != SCM_RIGHTS)
			continue;
		for (size_t i = 0;
		    i < (cm->cmsg_len - CMSG_LEN(0)) / sizeof(int); i++)
			if (n < max)
				memcpy(&fdsout[n++],
				    CMSG_DATA(cm) + i * sizeof(int),
				    sizeof(int));
	}
	return n;
}

ATF_TC(sendmsg_several_rights);
ATF_TC_HEAD(sendmsg_several_rights, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "sendmsg passes the descriptors of every SCM_RIGHTS header");
}

ATF_TC_BODY(sendmsg_several_rights, tc)
{
	union {
		char buf[CMSG_SPACE(sizeof(int)) * 2];
		struct cmsghdr align;
	} u;
	struct msghdr msg;
	struct cmsghdr *cm;
	struct iovec iov;
	int sv[2], p0[2], fds[8], n;
	char c = 'x';

	ATF_REQUIRE(socketpair(AF_LOCAL, SOCK_STREAM, 0, sv) == 0);
	ATF_REQUIRE(pipe(p0) == 0);

	memset(&u, 0, sizeof(u));
	memset(&msg, 0, sizeof(msg));
	iov.iov_base = &c;
	iov.iov_len = 1;
	msg.msg_iov = &iov;
	msg.msg_iovlen = 1;
	msg.msg_control = u.buf;
	msg.msg_controllen = sizeof(u.buf);
	cm = CMSG_FIRSTHDR(&msg);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(cm), &p0[0], sizeof(int));
	cm = CMSG_NXTHDR(&msg, cm);
	ATF_REQUIRE(cm != NULL);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(cm), &p0[1], sizeof(int));

	ATF_REQUIRE(sendmsg(sv[0], &msg, 0) == 1);
	n = count_received_fds(sv[1], fds, 8);
	ATF_REQUIRE_EQ_MSG(n, 2, "received %d descriptors, expected 2", n);
	ATF_CHECK_MSG(write(fds[1], "y", 1) == 1 && read(fds[0], &c, 1) == 1 &&
	    c == 'y', "the received pipe ends are not read and write ends");

	/* A second header that is not SCM_RIGHTS is refused. */
	cm->cmsg_type = SCM_TIMESTAMP;
	ATF_CHECK_ERRNO(EINVAL, sendmsg(sv[0], &msg, 0) == -1);
}

/*
 * Descriptors that do not fit the receiver's control buffer are
 * dropped (MSG_CTRUNC) without ever appearing in its descriptor table.
 * Had they been installed and closed again, the close would have
 * released the receiver's own fcntl locks on the file (POSIX close():
 * "All outstanding record locks owned by the process on the file
 * associated with the file descriptor shall be removed") and could
 * have hit a descriptor another thread had opened in the meantime.
 */
ATF_TC(recvmsg_rights_truncated);
ATF_TC_HEAD(recvmsg_rights_truncated, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "SCM_RIGHTS that do not fit are dropped without being installed");
}

ATF_TC_BODY(recvmsg_rights_truncated, tc)
{
	union {
		char buf[CMSG_SPACE(sizeof(int))];
		struct cmsghdr align;
	} u;
	struct flock fl;
	struct msghdr msg;
	struct cmsghdr *cm;
	struct iovec iov;
	int sv[2], p[2], fd, lockfd, next, status;
	char c = 'x';
	pid_t pid;

	ATF_REQUIRE(socketpair(AF_LOCAL, SOCK_STREAM, 0, sv) == 0);
	ATF_REQUIRE(pipe(p) == 0);
	lockfd = open("lockfile", O_RDWR | O_CREAT, 0600);
	ATF_REQUIRE(lockfd != -1);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	ATF_REQUIRE(fcntl(lockfd, F_SETLK, &fl) == 0);

	/* Send the locked file and the pipe's write end. */
	memset(&u, 0, sizeof(u));
	memset(&msg, 0, sizeof(msg));
	iov.iov_base = &c;
	iov.iov_len = 1;
	msg.msg_iov = &iov;
	msg.msg_iovlen = 1;
	msg.msg_control = u.buf;
	msg.msg_controllen = CMSG_SPACE(sizeof(int));
	cm = CMSG_FIRSTHDR(&msg);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(cm), &lockfd, sizeof(int));
	ATF_REQUIRE(sendmsg(sv[0], &msg, 0) == 1);
	memcpy(CMSG_DATA(cm), &p[1], sizeof(int));
	ATF_REQUIRE(sendmsg(sv[0], &msg, 0) == 1);
	ATF_REQUIRE(close(p[1]) == 0);

	/* The lowest free descriptor before the receives. */
	ATF_REQUIRE((next = dup(0)) != -1);
	ATF_REQUIRE(close(next) == 0);

	/* Receive both with room for a header but no descriptor. */
	for (int i = 0; i < 2; i++) {
		memset(&u, 0, sizeof(u));
		msg.msg_control = u.buf;
		msg.msg_controllen = CMSG_LEN(0);
		msg.msg_flags = 0;
		ATF_REQUIRE(recvmsg(sv[1], &msg, 0) == 1);
		ATF_CHECK_MSG(msg.msg_flags & MSG_CTRUNC,
		    "receive %d: no MSG_CTRUNC", i);
		ATF_CHECK_EQ_MSG(msg.msg_controllen, 0,
		    "receive %d: msg_controllen %u", i,
		    (unsigned)msg.msg_controllen);
	}

	/* No descriptor was left behind... */
	ATF_REQUIRE((fd = dup(0)) != -1);
	ATF_CHECK_EQ(fd, next);
	ATF_REQUIRE(close(fd) == 0);
	/* ... the dropped write end is gone (EOF)... */
	ATF_CHECK_EQ(read(p[0], &c, 1), 0);

	/* ... and the lock taken through lockfd still holds. */
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		int cfd = open("lockfile", O_RDWR);

		fl.l_type = F_WRLCK;
		_exit(cfd != -1 && fcntl(cfd, F_SETLK, &fl) == -1 &&
		    (errno == EAGAIN || errno == EACCES) ? 0 : 1);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "the receiver's record lock was released");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, sendrecv_basic);
	ATF_TP_ADD_TC(tp, sendrecv_rerror);
	ATF_TP_ADD_TC(tp, sendmsg_several_rights);
	ATF_TP_ADD_TC(tp, recvmsg_rights_truncated);

	return atf_no_error();
}
