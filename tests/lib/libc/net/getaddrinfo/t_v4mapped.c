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

/*
 * getaddrinfo AI_V4MAPPED and AI_ALL (POSIX): with AF_INET6, IPv4
 * results come back as IPv4-mapped IPv6 addresses when there are no
 * IPv6 ones, or always with AI_ALL; other families ignore the flags.
 */

#include <sys/socket.h>

#include <netinet/in.h>

#include <arpa/inet.h>
#include <atf-c.h>
#include <netdb.h>
#include <string.h>

static int
lookup(const char *host, int family, int flags, struct addrinfo **res)
{
	struct addrinfo h;

	memset(&h, 0, sizeof(h));
	h.ai_family = family;
	h.ai_flags = flags | AI_NUMERICSERV;
	h.ai_socktype = SOCK_STREAM;
	return getaddrinfo(host, "80", &h, res);
}

/* The address of an entry as text, and its port. */
static const char *
addr(const struct addrinfo *ai, int *port)
{
	static char buf[INET6_ADDRSTRLEN];
	const struct sockaddr_in6 *s6;
	const struct sockaddr_in *s4;

	if (ai->ai_family == AF_INET6) {
		ATF_CHECK_EQ(ai->ai_addrlen, sizeof(*s6));
		s6 = (const void *)ai->ai_addr;
		ATF_CHECK_EQ(s6->sin6_family, AF_INET6);
		*port = ntohs(s6->sin6_port);
		return inet_ntop(AF_INET6, &s6->sin6_addr, buf, sizeof(buf));
	}
	s4 = (const void *)ai->ai_addr;
	*port = ntohs(s4->sin_port);
	return inet_ntop(AF_INET, &s4->sin_addr, buf, sizeof(buf));
}

ATF_TC(v4mapped_numeric);
ATF_TC_HEAD(v4mapped_numeric, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "an IPv4 literal asked for as AF_INET6 with AI_V4MAPPED "
	    "comes back mapped");
}
ATF_TC_BODY(v4mapped_numeric, tc)
{
	struct addrinfo *res;
	int e, port;

	e = lookup("192.0.2.1", AF_INET6, AI_V4MAPPED, &res);
	ATF_REQUIRE_MSG(e == 0, "%s", gai_strerror(e));
	ATF_CHECK_EQ(res->ai_family, AF_INET6);
	ATF_CHECK_STREQ(addr(res, &port), "::ffff:192.0.2.1");
	ATF_CHECK_EQ(port, 80);
	ATF_CHECK(res->ai_next == NULL);
	freeaddrinfo(res);

	/*
	 * Without the flag: no IPv6 address for it, and no DNS query
	 * either (without a reachable server that gave EAI_AGAIN).  The
	 * same for an IPv6 literal asked for as AF_INET.
	 */
	ATF_CHECK_EQ(lookup("192.0.2.1", AF_INET6, 0, &res), EAI_NONAME);
	ATF_CHECK_EQ(lookup("2001:db8::1", AF_INET, 0, &res), EAI_NONAME);
	ATF_CHECK_EQ(lookup("fe80::1%lo0", AF_INET, 0, &res), EAI_NONAME);

	/* an IPv6 literal is unchanged */
	e = lookup("2001:db8::1", AF_INET6, AI_V4MAPPED | AI_ALL, &res);
	ATF_REQUIRE_MSG(e == 0, "%s", gai_strerror(e));
	ATF_CHECK_STREQ(addr(res, &port), "2001:db8::1");
	ATF_CHECK(res->ai_next == NULL);
	freeaddrinfo(res);
}

ATF_TC(v4mapped_other_family);
ATF_TC_HEAD(v4mapped_other_family, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "AI_V4MAPPED and AI_ALL are accepted and ignored with "
	    "families other than AF_INET6");
}
ATF_TC_BODY(v4mapped_other_family, tc)
{
	struct addrinfo *res;
	int e, port;

	e = lookup("192.0.2.1", AF_INET, AI_V4MAPPED | AI_ALL, &res);
	ATF_REQUIRE_MSG(e == 0, "%s", gai_strerror(e));
	ATF_CHECK_EQ(res->ai_family, AF_INET);
	ATF_CHECK_STREQ(addr(res, &port), "192.0.2.1");
	freeaddrinfo(res);

	e = lookup("192.0.2.1", AF_UNSPEC, AI_ALL, &res);
	ATF_REQUIRE_MSG(e == 0, "%s", gai_strerror(e));
	ATF_CHECK_EQ(res->ai_family, AF_INET);
	freeaddrinfo(res);
}

/* Does the list hold this address? */
static int
has(const struct addrinfo *ai, const char *want)
{
	int port;

	for (; ai != NULL; ai = ai->ai_next)
		if (strcmp(addr(ai, &port), want) == 0)
			return 1;
	return 0;
}

ATF_TC(v4mapped_all);
ATF_TC_HEAD(v4mapped_all, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a name with both families: AI_V4MAPPED gives the IPv6 "
	    "address only, AI_ALL adds the mapped IPv4 one");
}
ATF_TC_BODY(v4mapped_all, tc)
{
	struct addrinfo *res;
	int e;

	if (lookup("localhost", AF_INET6, 0, &res) != 0)
		atf_tc_skip("no IPv6 address for localhost");
	freeaddrinfo(res);
	if (lookup("localhost", AF_INET, 0, &res) != 0)
		atf_tc_skip("no IPv4 address for localhost");
	freeaddrinfo(res);

	e = lookup("localhost", AF_INET6, AI_V4MAPPED, &res);
	ATF_REQUIRE_MSG(e == 0, "%s", gai_strerror(e));
	ATF_CHECK(has(res, "::1"));
	ATF_CHECK(!has(res, "::ffff:127.0.0.1"));
	freeaddrinfo(res);

	e = lookup("localhost", AF_INET6, AI_V4MAPPED | AI_ALL, &res);
	ATF_REQUIRE_MSG(e == 0, "%s", gai_strerror(e));
	ATF_CHECK(has(res, "::1"));
	ATF_CHECK(has(res, "::ffff:127.0.0.1"));
	for (; res != NULL; res = res->ai_next)
		ATF_CHECK_EQ(res->ai_family, AF_INET6);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, v4mapped_numeric);
	ATF_TP_ADD_TC(tp, v4mapped_other_family);
	ATF_TP_ADD_TC(tp, v4mapped_all);
	return atf_no_error();
}
