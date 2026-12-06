/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * /dev/tty: the controlling terminal through its indirect device.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/ioctl.h>
#include <sys/ktrace.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <util.h>

/*
 * Run fn in a new session whose controlling terminal is a pty slave;
 * fn returns an exit status, 0 for success.
 */
static void
in_session(int (*fn)(const char *, int))
{
	char name[64];
	int m, s, status;
	pid_t pid;

	ATF_REQUIRE(openpty(&m, &s, name, NULL, NULL) == 0);
	close(s);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		int fd;

		if (setsid() == -1 || (fd = open(name, O_RDWR)) == -1 ||
		    ioctl(fd, TIOCSCTTY, 0) == -1)
			_exit(100);
		_exit(fn(name, fd));
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	close(m);
	ATF_REQUIRE(WIFEXITED(status));
	ATF_CHECK_EQ_MSG(WEXITSTATUS(status), 0, "check %d failed",
	    WEXITSTATUS(status));
}

static int
is_terminal(const char *name, int fd)
{
	struct stat st, tt;
	const char *n;
	int t;

	if ((t = open("/dev/tty", O_RDWR)) == -1)
		return 1;
	if (fstat(fd, &st) == -1 || fstat(t, &tt) == -1)
		return 2;
	if (tt.st_rdev != st.st_rdev)
		return 3;
	if ((n = ttyname(t)) == NULL || strcmp(n, name) != 0)
		return 4;
	if (write(t, "", 0) != 0)
		return 5;
	return close(t) == 0 ? 0 : 6;
}

ATF_TC(devtty_is_terminal);
ATF_TC_HEAD(devtty_is_terminal, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Opening /dev/tty gives a descriptor for the controlling terminal");
}
ATF_TC_BODY(devtty_is_terminal, tc)
{
	in_session(is_terminal);
}

static int
cloexec(const char *name, int fd)
{
	int t;

	if ((t = open("/dev/tty", O_RDWR | O_CLOEXEC)) == -1)
		return 1;
	if ((fcntl(t, F_GETFD) & FD_CLOEXEC) == 0)
		return 2;
	close(t);
	if ((t = open("/dev/tty", O_RDWR)) == -1)
		return 3;
	if ((fcntl(t, F_GETFD) & FD_CLOEXEC) != 0)
		return 4;
	return 0;
}

ATF_TC(devtty_cloexec);
ATF_TC_HEAD(devtty_cloexec, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "O_CLOEXEC on an open of /dev/tty applies to the descriptor");
}
ATF_TC_BODY(devtty_cloexec, tc)
{
	in_session(cloexec);
}

static int
notty(const char *name, int fd)
{
	pid_t pid;
	int t, status;

	/* The session leader cannot detach. */
	if ((t = open("/dev/tty", O_RDWR)) == -1)
		return 1;
	if (ioctl(t, TIOCNOTTY, 0) != -1 || errno != EINVAL)
		return 2;
	close(t);

	/* Another member can, and then has no /dev/tty. */
	pid = fork();
	if (pid == -1)
		return 3;
	if (pid == 0) {
		if ((t = open("/dev/tty", O_RDWR)) == -1)
			_exit(1);
		if (ioctl(t, TIOCNOTTY, 0) == -1)
			_exit(2);
		close(t);
		if (open("/dev/tty", O_RDWR) != -1 || errno != ENXIO)
			_exit(3);
		_exit(0);
	}
	if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status))
		return 4;
	if (WEXITSTATUS(status) != 0)
		return 10 + WEXITSTATUS(status);

	/* The leader still has it. */
	if ((t = open("/dev/tty", O_RDWR)) == -1)
		return 5;
	return 0;
}

ATF_TC(devtty_notty);
ATF_TC_HEAD(devtty_notty, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "TIOCNOTTY through /dev/tty detaches members, not the leader");
}
ATF_TC_BODY(devtty_notty, tc)
{
	in_session(notty);
}

ATF_TC(devtty_none);
ATF_TC_HEAD(devtty_none, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Without a controlling terminal, /dev/tty does not open");
}
ATF_TC_BODY(devtty_none, tc)
{
	pid_t pid;
	int status;

	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		if (setsid() == -1)
			_exit(1);
		if (open("/dev/tty", O_RDWR) != -1 || errno != ENXIO)
			_exit(2);
		_exit(0);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

ATF_TC(devtty_close_reaches_terminal);
ATF_TC_HEAD(devtty_close_reaches_terminal, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Closing a /dev/tty descriptor closes the terminal: after the "
	    "last close of the slave the pty master sees it closed");
}
ATF_TC_BODY(devtty_close_reaches_terminal, tc)
{
	char name[64], c;
	int m, s, p[2], q[2], st, n;
	struct pollfd pfd;
	pid_t pid;

	ATF_REQUIRE(openpty(&m, &s, name, NULL, NULL) == 0);
	close(s);
	ATF_REQUIRE(pipe(p) == 0 && pipe(q) == 0);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		int fd, i, t;

		close(p[0]); close(q[1]);
		if (setsid() == -1 || (fd = open(name, O_RDWR)) == -1 ||
		    ioctl(fd, TIOCSCTTY, 0) == -1)
			_exit(1);
		for (i = 0; i < 3; i++) {
			if ((t = open("/dev/tty", O_RDWR)) == -1)
				_exit(2);
			close(t);
		}
		close(fd);		/* the slave's last close */
		(void)write(p[1], "c", 1);
		(void)read(q[0], &c, 1);	/* stay alive: no exit revoke */
		_exit(0);
	}
	close(p[1]); close(q[0]);
	ATF_REQUIRE_EQ(read(p[0], &c, 1), 1);

	/* A closed slave: the master reads end of file or EIO at once. */
	pfd.fd = m;
	pfd.events = POLLIN;
	n = poll(&pfd, 1, 2000);
	if (n == 1) {
		ATF_REQUIRE(fcntl(m, F_SETFL, O_NONBLOCK) == 0);
		n = read(m, &c, 1);
		ATF_CHECK_MSG(n == 0 || (n == -1 && errno == EIO),
		    "master read %d errno %d: slave still open", n, errno);
	} else
		atf_tc_fail("master not readable: the slave is still open");

	(void)write(q[1], "x", 1);
	ATF_REQUIRE(waitpid(pid, &st, 0) == pid);
	ATF_CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);
	close(m);
}

static int
ktrace_devtty(const char *name, int fd)
{
	int before, after;

	/* ktrace(2) wants a regular file; it must leave no descriptor. */
	if ((before = dup(0)) == -1)
		return 1;
	close(before);
	if (ktrace("/dev/tty", KTROP_SET, KTRFAC_SYSCALL, getpid()) != -1)
		return 2;
	if ((after = dup(0)) == -1)
		return 3;
	return after == before ? 0 : 4;
}

ATF_TC(devtty_ktrace);
ATF_TC_HEAD(devtty_ktrace, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "ktrace(2) to /dev/tty fails without leaving a descriptor");
}
ATF_TC_BODY(devtty_ktrace, tc)
{
	in_session(ktrace_devtty);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, devtty_is_terminal);
	ATF_TP_ADD_TC(tp, devtty_cloexec);
	ATF_TP_ADD_TC(tp, devtty_notty);
	ATF_TP_ADD_TC(tp, devtty_none);
	ATF_TP_ADD_TC(tp, devtty_close_reaches_terminal);
	ATF_TP_ADD_TC(tp, devtty_ktrace);
	return atf_no_error();
}
