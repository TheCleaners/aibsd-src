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


#include <sys/socket.h>
#include <sys/un.h>

#include <netinet/in.h>

#include <errno.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

/*
 * POSIX shutdown(): "[ENOTCONN] The socket is not connected."  A stream
 * socket that is not connected is left as it was, so it can still
 * connect afterwards.
 */
ATF_TC(shutdown_tcp_unconnected);
ATF_TC_HEAD(shutdown_tcp_unconnected, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "shutdown on an unconnected TCP socket gives ENOTCONN and "
	    "leaves it able to connect");
}

ATF_TC_BODY(shutdown_tcp_unconnected, tc)
{
	struct sockaddr_in sin;
	socklen_t len;
	int l, s, a;

	l = socket(AF_INET, SOCK_STREAM, 0);
	ATF_REQUIRE(l != -1);
	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	ATF_REQUIRE(bind(l, (struct sockaddr *)&sin, sizeof(sin)) == 0);
	ATF_REQUIRE(listen(l, 1) == 0);
	len = sizeof(sin);
	ATF_REQUIRE(getsockname(l, (struct sockaddr *)&sin, &len) == 0);

	s = socket(AF_INET, SOCK_STREAM, 0);
	ATF_REQUIRE(s != -1);
	ATF_CHECK_ERRNO(ENOTCONN, shutdown(s, SHUT_WR) == -1);
	ATF_CHECK_ERRNO(ENOTCONN, shutdown(s, SHUT_RDWR) == -1);
	ATF_CHECK_MSG(connect(s, (struct sockaddr *)&sin, sizeof(sin)) == 0,
	    "connect after a refused shutdown: %s", strerror(errno));
	a = accept(l, NULL, NULL);
	ATF_CHECK(a != -1);
	ATF_CHECK(shutdown(s, SHUT_WR) == 0);

	/* A listening socket: ENOTCONN as well. */
	ATF_CHECK_ERRNO(ENOTCONN, shutdown(l, SHUT_RDWR) == -1);
	(void)close(a);
	(void)close(s);
	(void)close(l);
}

ATF_TC(shutdown_udp_unconnected);
ATF_TC_HEAD(shutdown_udp_unconnected, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "shutdown on an unconnected UDP socket gives ENOTCONN");
}

ATF_TC_BODY(shutdown_udp_unconnected, tc)
{
	char c;
	int s;

	s = socket(AF_INET, SOCK_DGRAM, 0);
	ATF_REQUIRE(s != -1);
	ATF_CHECK_ERRNO(ENOTCONN, shutdown(s, SHUT_RD) == -1);
	/* Shut down all the same: reading finds the end, not EAGAIN. */
	ATF_CHECK_MSG(recv(s, &c, 1, MSG_DONTWAIT) == 0,
	    "recv after shutdown(SHUT_RD): %s", strerror(errno));
	(void)close(s);
}

/*
 * A raw IP socket belongs to a connectionless protocol: ping(8) shuts
 * its send-only socket down for reading so that it queues nothing.  It
 * is shut down, then ENOTCONN.
 */
ATF_TC(shutdown_raw_unconnected);
ATF_TC_HEAD(shutdown_raw_unconnected, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "shutdown(SHUT_RD) on an unconnected raw IP socket shuts it "
	    "down and gives ENOTCONN");
	atf_tc_set_md_var(tc, "require.user", "root");
}

ATF_TC_BODY(shutdown_raw_unconnected, tc)
{
	char c;
	int s;

	s = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
	ATF_REQUIRE(s != -1);
	ATF_CHECK_ERRNO(ENOTCONN, shutdown(s, SHUT_RD) == -1);
	ATF_CHECK_MSG(recv(s, &c, 1, MSG_DONTWAIT) == 0,
	    "recv after shutdown(SHUT_RD): %s", strerror(errno));
	(void)close(s);
}

/*
 * A routing socket is connected from the start (it has its one peer,
 * the kernel), so shutdown(SHUT_RD) succeeds; route(8) uses it so that
 * the socket queues nothing.
 */
ATF_TC(shutdown_route);
ATF_TC_HEAD(shutdown_route, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "shutdown(SHUT_RD) on a routing socket succeeds and stops input");
}

ATF_TC_BODY(shutdown_route, tc)
{
	char c;
	int s;

	s = socket(PF_ROUTE, SOCK_RAW, 0);
	ATF_REQUIRE(s != -1);
	ATF_CHECK_MSG(shutdown(s, SHUT_RD) == 0, "shutdown: %s",
	    strerror(errno));
	ATF_CHECK_MSG(recv(s, &c, 1, MSG_DONTWAIT) == 0,
	    "recv after shutdown(SHUT_RD): %s", strerror(errno));
	(void)close(s);
}

ATF_TC(shutdown_local);
ATF_TC_HEAD(shutdown_local, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "shutdown on AF_LOCAL: ENOTCONN when unconnected, 0 when "
	    "connected");
}

ATF_TC_BODY(shutdown_local, tc)
{
	int s, sv[2];

	s = socket(AF_LOCAL, SOCK_STREAM, 0);
	ATF_REQUIRE(s != -1);
	ATF_CHECK_ERRNO(ENOTCONN, shutdown(s, SHUT_WR) == -1);
	(void)close(s);

	ATF_REQUIRE(socketpair(AF_LOCAL, SOCK_STREAM, 0, sv) == 0);
	ATF_CHECK(shutdown(sv[0], SHUT_WR) == 0);
	ATF_CHECK(shutdown(sv[0], SHUT_RD) == 0);
	(void)close(sv[0]);
	(void)close(sv[1]);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, shutdown_tcp_unconnected);
	ATF_TP_ADD_TC(tp, shutdown_udp_unconnected);
	ATF_TP_ADD_TC(tp, shutdown_raw_unconnected);
	ATF_TP_ADD_TC(tp, shutdown_route);
	ATF_TP_ADD_TC(tp, shutdown_local);

	return atf_no_error();
}
