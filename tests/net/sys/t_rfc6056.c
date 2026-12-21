/* $NetBSD: t_rfc6056.c,v 1.3 2012/06/22 14:54:35 christos Exp $ */

/*-
 * Copyright (c) 2011 The NetBSD Foundation, Inc.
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
__RCSID("$NetBSD: t_rfc6056.c,v 1.3 2012/06/22 14:54:35 christos Exp $");

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/udp.h>
#include <arpa/inet.h>
#include <string.h>
#include <strings.h>
#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <netdb.h>
#include <err.h>

#include <atf-c.h>

static void
test(const char *hostname, const char *service, int family, int al)
{
	static const char hello[] = "hello\n";
	int s, error, proto, option;
	struct sockaddr_storage ss;
	struct addrinfo hints, *res;
	
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = SOCK_DGRAM;

	switch (family) {
	case AF_INET:
		proto = IPPROTO_IP;
		option = IP_PORTALGO;
		break;
	case AF_INET6:
		proto = IPPROTO_IPV6;
		option = IPV6_PORTALGO;
		break;
	default:
		abort();
	}

	error = getaddrinfo(hostname, service, &hints, &res);
	if (error)
		errx(EXIT_FAILURE, "Cannot get address for %s (%s)",
		    hostname, gai_strerror(error));
	
	s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
	if (s == -1)
		err(EXIT_FAILURE, "socket");
	
	if (setsockopt(s, proto, option, &al, sizeof(al)) == -1)
		err(EXIT_FAILURE, "setsockopt");

	memset(&ss, 0, sizeof(ss));
	ss.ss_len = res->ai_addrlen;
	ss.ss_family = res->ai_family;

	if (bind(s, (struct sockaddr *)&ss, ss.ss_len) == -1)
		err(EXIT_FAILURE, "bind");
		
	if (sendto(s, hello, sizeof(hello) - 1, 0,
	    res->ai_addr, res->ai_addrlen) == -1)
		err(EXIT_FAILURE, "sendto");

	if (close(s) == -1)
		err(EXIT_FAILURE, "close");

	s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
	if (s == -1)
		err(EXIT_FAILURE, "socket");

	if (setsockopt(s, proto, option, &al, sizeof(al)) == -1)
		err(EXIT_FAILURE, "setsockopt");

	if (connect(s, res->ai_addr, res->ai_addrlen) == -1)
		err(EXIT_FAILURE, "connect");

	if (send(s, hello, sizeof(hello) - 1, 0) == -1)
		err(EXIT_FAILURE, "send");

	if (close(s) == -1)
		err(EXIT_FAILURE, "close");

	freeaddrinfo(res);
}

ATF_TC(inet4);
ATF_TC_HEAD(inet4, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks random port allocation "
	    "for ipv4");
}

ATF_TC_BODY(inet4, tc)
{
	for (int i = 0; i < 6; i++)
		test("localhost", "http", AF_INET, i);
}

ATF_TC(inet6);
ATF_TC_HEAD(inet6, tc)
{
	atf_tc_set_md_var(tc, "descr", "Checks random port allocation "
	    "for ipv6");
}

ATF_TC_BODY(inet6, tc)
{
	for (int i = 0; i < 6; i++)
		test("localhost", "http", AF_INET6, i);
}

/*
 * An unconnected socket's first datagram carries a source port the
 * receiver can answer, whichever algorithm picks it, bound to port 0
 * before or not, and later datagrams keep it.
 */
static void
source_port(int family, int al, bool dobind)
{
	struct sockaddr_storage dst, any, from, self;
	struct timeval tv = { .tv_sec = 5 };
	socklen_t len, fromlen, selflen;
	in_port_t port, first = 0;
	int r, s, proto, option;
	char c;

	memset(&dst, 0, sizeof(dst));
	memset(&any, 0, sizeof(any));
	if (family == AF_INET) {
		struct sockaddr_in *sin = (struct sockaddr_in *)&dst;

		len = sizeof(*sin);
		sin->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		proto = IPPROTO_IP;
		option = IP_PORTALGO;
	} else {
		struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)&dst;

		len = sizeof(*sin6);
		sin6->sin6_addr = in6addr_loopback;
		proto = IPPROTO_IPV6;
		option = IPV6_PORTALGO;
	}
	dst.ss_family = any.ss_family = family;
	dst.ss_len = any.ss_len = len;

	ATF_REQUIRE((r = socket(family, SOCK_DGRAM, 0)) != -1);
	ATF_REQUIRE(bind(r, (struct sockaddr *)&dst, len) == 0);
	ATF_REQUIRE(getsockname(r, (struct sockaddr *)&dst, &len) == 0);
	ATF_REQUIRE(setsockopt(r, SOL_SOCKET, SO_RCVTIMEO, &tv,
	    sizeof(tv)) == 0);

	ATF_REQUIRE((s = socket(family, SOCK_DGRAM, 0)) != -1);
	ATF_REQUIRE(setsockopt(s, proto, option, &al, sizeof(al)) == 0);
	if (dobind)
		ATF_REQUIRE(bind(s, (struct sockaddr *)&any, len) == 0);

	for (int i = 0; i < 2; i++) {
		ATF_REQUIRE(sendto(s, "x", 1, 0, (struct sockaddr *)&dst,
		    len) == 1);
		fromlen = sizeof(from);
		ATF_REQUIRE(recvfrom(r, &c, 1, 0, (struct sockaddr *)&from,
		    &fromlen) == 1);
		port = family == AF_INET ?
		    ((struct sockaddr_in *)&from)->sin_port :
		    ((struct sockaddr_in6 *)&from)->sin6_port;
		ATF_CHECK_MSG(port != 0, "algorithm %d%s: source port 0", al,
		    dobind ? ", bound" : "");
		if (i == 0)
			first = port;
		ATF_CHECK_EQ_MSG(port, first, "algorithm %d%s: port changed",
		    al, dobind ? ", bound" : "");
	}

	/* The socket is not left connected to the destination. */
	selflen = sizeof(self);
	ATF_CHECK_ERRNO(ENOTCONN, getpeername(s, (struct sockaddr *)&self,
	    &selflen) == -1);

	ATF_REQUIRE(close(s) == 0);
	ATF_REQUIRE(close(r) == 0);
}

ATF_TC(source_port4);
ATF_TC_HEAD(source_port4, tc)
{
	atf_tc_set_md_var(tc, "descr", "An unconnected IPv4 UDP socket never "
	    "sends from port 0");
}
ATF_TC_BODY(source_port4, tc)
{
	for (int i = 0; i < 6; i++) {
		source_port(AF_INET, i, false);
		source_port(AF_INET, i, true);
	}
}

ATF_TC(source_port6);
ATF_TC_HEAD(source_port6, tc)
{
	atf_tc_set_md_var(tc, "descr", "An unconnected IPv6 UDP socket never "
	    "sends from port 0");
}
ATF_TC_BODY(source_port6, tc)
{
	for (int i = 0; i < 6; i++) {
		source_port(AF_INET6, i, false);
		source_port(AF_INET6, i, true);
	}
}

/*
 * A port picked for one family is not one that a socket of the other
 * family holds, when the IPv6 one takes IPv4 as well.
 */
static int
auto_bind(int family, int type, in_port_t *port)
{
	struct sockaddr_storage ss;
	socklen_t len;
	int s, off = 0;

	memset(&ss, 0, sizeof(ss));
	ss.ss_family = family;
	ss.ss_len = len = family == AF_INET ? sizeof(struct sockaddr_in) :
	    sizeof(struct sockaddr_in6);
	ATF_REQUIRE((s = socket(family, type, 0)) != -1);
	if (family == AF_INET6)
		ATF_REQUIRE(setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, &off,
		    sizeof(off)) == 0);
	ATF_REQUIRE(bind(s, (struct sockaddr *)&ss, len) == 0);
	ATF_REQUIRE(getsockname(s, (struct sockaddr *)&ss, &len) == 0);
	*port = ntohs(family == AF_INET ?
	    ((struct sockaddr_in *)&ss)->sin_port :
	    ((struct sockaddr_in6 *)&ss)->sin6_port);
	return s;
}

static void
dual_stack(int family, int type)
{
	/* The default algorithm goes through all the ports in turn. */
	enum { HELD = 20, TRIES = IPPORT_ANONMAX - IPPORT_ANONMIN + 100 };
	static bool held[65536];
	int s[HELD], t, taken = 0;
	in_port_t port;

	for (int i = 0; i < HELD; i++) {
		s[i] = auto_bind(family, type, &port);
		if (type == SOCK_STREAM)
			ATF_REQUIRE(listen(s[i], 1) == 0);
		held[port] = true;
	}
	for (int i = 0; i < TRIES; i++) {
		t = auto_bind(family == AF_INET ? AF_INET6 : AF_INET, type,
		    &port);
		taken += held[port];
		ATF_REQUIRE(close(t) == 0);
	}
	ATF_CHECK_EQ_MSG(taken, 0, "got a held port %d times", taken);
	for (int i = 0; i < HELD; i++)
		ATF_REQUIRE(close(s[i]) == 0);
}

#define DUAL_STACK(name, family, type, what)				\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr",					\
	    "Automatic ports avoid those of " what);			\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	dual_stack(family, type);					\
}

DUAL_STACK(dual_stack_tcp4, AF_INET, SOCK_STREAM, "IPv4 TCP listeners")
DUAL_STACK(dual_stack_tcp6, AF_INET6, SOCK_STREAM, "dual-stack TCP listeners")
DUAL_STACK(dual_stack_udp4, AF_INET, SOCK_DGRAM, "IPv4 UDP sockets")
DUAL_STACK(dual_stack_udp6, AF_INET6, SOCK_DGRAM, "dual-stack UDP sockets")

ATF_TP_ADD_TCS(tp)
{
        ATF_TP_ADD_TC(tp, inet4);
        ATF_TP_ADD_TC(tp, inet6);
        ATF_TP_ADD_TC(tp, source_port4);
        ATF_TP_ADD_TC(tp, source_port6);
        ATF_TP_ADD_TC(tp, dual_stack_tcp4);
        ATF_TP_ADD_TC(tp, dual_stack_tcp6);
        ATF_TP_ADD_TC(tp, dual_stack_udp4);
        ATF_TP_ADD_TC(tp, dual_stack_udp6);

	return atf_no_error();
}
