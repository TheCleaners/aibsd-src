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

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/socket.h>

#include <netinet/in.h>

#include <atf-c.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>

#include "h_macros.h"

static void
check(int domain, int type, int proto, int wproto)
{
	int s, v;
	socklen_t len;

	s = socket(domain, type, 0);
	if (s == -1 && (errno == EAFNOSUPPORT || errno == EPROTONOSUPPORT)) {
		printf("domain %d type %d unsupported, skipped\n", domain, type);
		return;
	}
	RL(s);

	len = sizeof(v);
	RL(getsockopt(s, SOL_SOCKET, SO_DOMAIN, &v, &len));
	ATF_CHECK_EQ_MSG(v, domain, "SO_DOMAIN %d, wanted %d", v, domain);
	ATF_CHECK_EQ(len, sizeof(v));

	len = sizeof(v);
	RL(getsockopt(s, SOL_SOCKET, SO_PROTOCOL, &v, &len));
	ATF_CHECK_EQ_MSG(v, wproto, "SO_PROTOCOL %d, wanted %d", v, wproto);

	len = sizeof(v);
	RL(getsockopt(s, SOL_SOCKET, SO_TYPE, &v, &len));
	ATF_CHECK_EQ(v, type);

	/* read-only options */
	v = domain;
	ATF_CHECK_ERRNO(ENOPROTOOPT,
	    setsockopt(s, SOL_SOCKET, SO_DOMAIN, &v, sizeof(v)) == -1);
	v = proto;
	ATF_CHECK_ERRNO(ENOPROTOOPT,
	    setsockopt(s, SOL_SOCKET, SO_PROTOCOL, &v, sizeof(v)) == -1);

	RL(close(s));
}

ATF_TC(domain_protocol);
ATF_TC_HEAD(domain_protocol, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "SO_DOMAIN and SO_PROTOCOL report the socket's family and "
	    "protocol (POSIX.1-2024)");
}
ATF_TC_BODY(domain_protocol, tc)
{
	check(AF_LOCAL, SOCK_STREAM, 0, 0);
	check(AF_LOCAL, SOCK_DGRAM, 0, 0);
	check(AF_LOCAL, SOCK_SEQPACKET, 0, 0);
	check(AF_INET, SOCK_STREAM, 0, IPPROTO_TCP);
	check(AF_INET, SOCK_DGRAM, 0, IPPROTO_UDP);
	check(AF_INET6, SOCK_STREAM, 0, IPPROTO_TCP);
	check(AF_INET6, SOCK_DGRAM, 0, IPPROTO_UDP);
}

ATF_TC(acceptconn);
ATF_TC_HEAD(acceptconn, tc)
{
	atf_tc_set_md_var(tc, "descr", "SO_ACCEPTCONN follows listen()");
}
ATF_TC_BODY(acceptconn, tc)
{
	struct sockaddr_in sin = {
		.sin_len = sizeof(sin),
		.sin_family = AF_INET,
		.sin_addr.s_addr = htonl(INADDR_LOOPBACK),
	};
	int s, v;
	socklen_t len;

	RL(s = socket(AF_INET, SOCK_STREAM, 0));
	len = sizeof(v);
	RL(getsockopt(s, SOL_SOCKET, SO_ACCEPTCONN, &v, &len));
	ATF_CHECK_EQ(v, 0);
	RL(bind(s, (struct sockaddr *)&sin, sizeof(sin)));
	RL(listen(s, 1));
	len = sizeof(v);
	RL(getsockopt(s, SOL_SOCKET, SO_ACCEPTCONN, &v, &len));
	ATF_CHECK(v != 0);
	RL(close(s));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, domain_protocol);
	ATF_TP_ADD_TC(tp, acceptconn);
	return atf_no_error();
}
