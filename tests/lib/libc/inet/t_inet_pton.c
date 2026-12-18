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
 * inet_pton(AF_INET) takes "ddd.ddd.ddd.ddd" only: one to three decimal
 * digits per part, leading zeros allowed and decimal (POSIX.1-2024).
 */

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <atf-c.h>
#include <string.h>

static const struct {
	const char *text;
	uint32_t addr;			/* host order */
} good[] = {
	{ "10.1.0.1",		0x0a010001 },
	{ "010.001.000.001",	0x0a010001 },	/* decimal, not octal */
	{ "0.0.0.0",		0x00000000 },
	{ "000.000.000.000",	0x00000000 },
	{ "255.255.255.255",	0xffffffff },
	{ "192.168.009.099",	0xc0a80963 },	/* 9s are not octal */
	{ "1.2.3.4",		0x01020304 },
};

static const char *const bad[] = {
	"", "1", "1.2", "1.2.3", "1.2.3.4.5",
	"0010.1.1.1",			/* four digits */
	"256.1.1.1", "1.1.1.256", "999.1.1.1",
	"0x1.1.1.1", "1.1.1.0x1",
	"1..1.1", ".1.1.1", "1.1.1.", "1.1.1.1 ", " 1.1.1.1",
	"1.1.1.1\n", "1.1.1.-1", "+1.1.1.1", "1.1.1.1a",
};

ATF_TC_WITHOUT_HEAD(ipv4);
ATF_TC_BODY(ipv4, tc)
{
	struct in_addr in;
	size_t i;

	for (i = 0; i < __arraycount(good); i++) {
		memset(&in, 0xa5, sizeof(in));
		ATF_CHECK_EQ_MSG(inet_pton(AF_INET, good[i].text, &in), 1,
		    "\"%s\" rejected", good[i].text);
		ATF_CHECK_EQ_MSG(ntohl(in.s_addr), good[i].addr,
		    "\"%s\" -> %08x", good[i].text, ntohl(in.s_addr));
	}
	for (i = 0; i < __arraycount(bad); i++) {
		memset(&in, 0xa5, sizeof(in));
		ATF_CHECK_EQ_MSG(inet_pton(AF_INET, bad[i], &in), 0,
		    "\"%s\" accepted", bad[i]);
		ATF_CHECK_EQ_MSG(in.s_addr, 0xa5a5a5a5,
		    "\"%s\" wrote the result", bad[i]);
	}
}

ATF_TC_WITHOUT_HEAD(ipv6_dotted_tail);
ATF_TC_BODY(ipv6_dotted_tail, tc)
{
	struct in6_addr a, b;

	ATF_REQUIRE_EQ(inet_pton(AF_INET6, "::ffff:010.001.000.001", &a), 1);
	ATF_REQUIRE_EQ(inet_pton(AF_INET6, "::ffff:10.1.0.1", &b), 1);
	ATF_CHECK(memcmp(&a, &b, sizeof(a)) == 0);
	ATF_CHECK_EQ(inet_pton(AF_INET6, "::ffff:0010.1.0.1", &a), 0);
	ATF_CHECK_EQ(inet_pton(AF_INET6, "::ffff:1.2.3", &a), 0);
}

ATF_TC_WITHOUT_HEAD(aton_unchanged);
ATF_TC_BODY(aton_unchanged, tc)
{
	struct in_addr in;

	/* inet_aton keeps the historical forms: octal, hex, shorthand */
	ATF_REQUIRE(inet_aton("010.1.0.1", &in) == 1);
	ATF_CHECK_EQ(ntohl(in.s_addr), 0x08010001);
	ATF_REQUIRE(inet_aton("0x7f.1", &in) == 1);
	ATF_CHECK_EQ(ntohl(in.s_addr), 0x7f000001);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, ipv4);
	ATF_TP_ADD_TC(tp, ipv6_dotted_tail);
	ATF_TP_ADD_TC(tp, aton_unchanged);
	return atf_no_error();
}
