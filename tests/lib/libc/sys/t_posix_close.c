/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/socket.h>

#include <netinet/in.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

#if POSIX_CLOSE_RESTART != 0
#error "close() here never leaves the descriptor open"
#endif

static bool
is_open(int fd)
{

	return fcntl(fd, F_GETFD) != -1;
}

ATF_TC_WITHOUT_HEAD(basic);
ATF_TC_BODY(basic, tc)
{
	int fd;

	fd = open("/dev/null", O_RDONLY);
	ATF_REQUIRE(fd != -1);
	ATF_CHECK_EQ(posix_close(fd, 0), 0);
	ATF_CHECK(!is_open(fd));
	errno = 0;
	ATF_CHECK(posix_close(fd, 0) == -1 && errno == EBADF);

	/* an invalid flag still closes */
	fd = open("/dev/null", O_RDONLY);
	ATF_REQUIRE(fd != -1);
	errno = 0;
	ATF_CHECK(posix_close(fd, 1) == -1 && errno == EINVAL);
	ATF_CHECK(!is_open(fd));
}

/* A TCP connection whose peer reads nothing, its send buffer full. */
static int
stuck_connection(int linger, int *peer)
{
	struct sockaddr_in sin;
	socklen_t len = sizeof(sin);
	struct linger lg = { 1, linger };
	char buf[65536];
	int l, c;

	l = socket(AF_INET, SOCK_STREAM, 0);
	ATF_REQUIRE(l != -1);
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	ATF_REQUIRE(bind(l, (void *)&sin, sizeof(sin)) == 0);
	ATF_REQUIRE(listen(l, 1) == 0);
	ATF_REQUIRE(getsockname(l, (void *)&sin, &len) == 0);
	c = socket(AF_INET, SOCK_STREAM, 0);
	ATF_REQUIRE(c != -1);
	ATF_REQUIRE(connect(c, (void *)&sin, sizeof(sin)) == 0);
	*peer = accept(l, NULL, NULL);
	ATF_REQUIRE(*peer != -1);
	(void)close(l);

	ATF_REQUIRE(fcntl(c, F_SETFL, O_NONBLOCK) == 0);
	memset(buf, 'x', sizeof(buf));
	while (write(c, buf, sizeof(buf)) > 0)
		continue;
	ATF_REQUIRE(errno == EAGAIN);
	ATF_REQUIRE(fcntl(c, F_SETFL, 0) == 0);
	ATF_REQUIRE(setsockopt(c, SOL_SOCKET, SO_LINGER, &lg,
	    sizeof(lg)) == 0);
	return c;
}

ATF_TC_WITHOUT_HEAD(linger_expires);
ATF_TC_BODY(linger_expires, tc)
{
	int c, peer;

	/* the linger time running out is no error */
	c = stuck_connection(1, &peer);
	errno = 0;
	ATF_CHECK_MSG(close(c) == 0, "errno %d", errno);
	ATF_CHECK(!is_open(c));
	(void)close(peer);
}

static void
on_alarm(int signo)
{
}

ATF_TC_WITHOUT_HEAD(linger_interrupted);
ATF_TC_BODY(linger_interrupted, tc)
{
	struct sigaction sa;
	int c, peer;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_alarm;
	ATF_REQUIRE(sigaction(SIGALRM, &sa, NULL) == 0);

	/* interrupted: the descriptor is gone, so not EINTR */
	c = stuck_connection(30, &peer);
	(void)alarm(1);
	errno = 0;
	ATF_CHECK_MSG(posix_close(c, 0) == -1 && errno == EINPROGRESS,
	    "errno %d", errno);
	ATF_CHECK(!is_open(c));
	(void)close(peer);

	c = stuck_connection(30, &peer);
	(void)alarm(1);
	errno = 0;
	ATF_CHECK_MSG(close(c) == -1 && errno == EINPROGRESS,
	    "close: errno %d", errno);
	ATF_CHECK(!is_open(c));
	(void)close(peer);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, basic);
	ATF_TP_ADD_TC(tp, linger_expires);
	ATF_TP_ADD_TC(tp, linger_interrupted);
	return atf_no_error();
}
