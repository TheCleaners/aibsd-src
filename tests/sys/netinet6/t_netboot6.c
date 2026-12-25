/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The packets and URLs that configure a network boot over IPv6
 * (sys/netinet6/netboot6.c), well formed and not.  Every packet is
 * parsed in a heap buffer of exactly its size, at an odd address, so
 * that a sanitizer sees any read beyond it; and every truncation and
 * every change of one octet of it is parsed as well.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "netinet6/netboot6.c"

#include <atf-c.h>

static struct in6_addr
addr(const char *s)
{
	struct in6_addr a;

	ATF_REQUIRE_MSG(nb6_addr_parse(s, strlen(s), &a), "%s", s);
	return a;
}

static bool
same(const struct in6_addr *a, const char *s)
{
	struct in6_addr b = addr(s);

	return memcmp(a, &b, sizeof(b)) == 0;
}

/* Results must point into the packet. */
static void
within(const uint8_t *p, size_t len, const uint8_t *q, size_t qlen)
{

	if (q == NULL)
		ATF_CHECK_EQ(qlen, 0);
	else
		ATF_CHECK(q >= p && qlen <= len &&
		    (size_t)(q - p) <= len - qlen);
}

static void
parse_all(const uint8_t *pkt, size_t len)
{
	struct nb6_ra ra;
	struct nb6_nd nd;
	struct nb6_dhcp dh;
	struct nb6_url url;
	struct nb6_info ni;
	uint8_t *buf, *p;
	uint16_t port;

	buf = malloc(len + 1);
	ATF_REQUIRE(buf != NULL);
	p = buf + 1;
	memcpy(p, pkt, len);

	(void)nb6_ra_parse(p, len, &ra);
	ATF_CHECK(ra.ra_nprefix <= NB6_RA_NPREFIX);
	(void)nb6_nd_parse(p, len, &nd);
	if (nb6_dhcp_parse(p, len, &dh)) {
		within(p, len, dh.dh_clientid, dh.dh_clientidlen);
		within(p, len, dh.dh_serverid, dh.dh_serveridlen);
		within(p, len, dh.dh_url, dh.dh_urllen);
		within(p, len, dh.dh_param, dh.dh_paramlen);
		if (nb6_dhcp_root(&dh, &url))
			ATF_CHECK(memchr(url.nu_path, 0, NB6_PATHLEN) != NULL);
		nb6_info_init(&ni);
		nb6_info_dhcp(&ni, &dh);
	}
	(void)nb6_url_parse((char *)p, len, &url);
	(void)nb6_rpcb_port(p, len, &port);
	(void)nb6_info_load(&ni, p, len);
	(void)nb6_cksum(&ni.nbi_addr, &ni.nbi_addr, 17, p, len);
	free(buf);
}

/* All truncations, and each octet with some telling values. */
static void
mutilate(const uint8_t *pkt, size_t len)
{
	static const uint8_t val[] = { 0, 1, 2, 3, 4, 0x7f, 0x80, 0xff };
	uint8_t *copy;
	size_t i, j;

	for (i = 0; i <= len; i++)
		parse_all(pkt, i);
	copy = malloc(len);
	ATF_REQUIRE(copy != NULL);
	for (i = 0; i < len; i++) {
		memcpy(copy, pkt, len);
		for (j = 0; j < __arraycount(val); j++) {
			copy[i] = val[j];
			parse_all(copy, len);
		}
	}
	free(copy);
}

ATF_TC(address);
ATF_TC_HEAD(address, tc)
{

	atf_tc_set_md_var(tc, "descr", "addresses to and from text");
}

ATF_TC_BODY(address, tc)
{
	static const struct {
		const char *in, *out;
	} good[] = {
		{ "::", "::" },
		{ "::1", "::1" },
		{ "1::", "1::" },
		{ "2001:db8::1", "2001:db8::1" },
		{ "2001:DB8:0:0:0:0:0:1", "2001:db8::1" },
		/* RFC 5952: the longest run, the first of equal ones, and
		 * no run of one */
		{ "2001:db8:0:0:1:0:0:1", "2001:db8::1:0:0:1" },
		{ "2001:0:0:1:0:0:0:1", "2001:0:0:1::1" },
		{ "2001:db8:0:1:1:1:1:1", "2001:db8:0:1:1:1:1:1" },
		{ "1:2:3:4:5:6:7::", "1:2:3:4:5:6:7:0" },
		{ "::2:3:4:5:6:7:8", "0:2:3:4:5:6:7:8" },
		{ "fe80::0123:00ff:fe00:4567", "fe80::123:ff:fe00:4567" },
		{ "::ffff:192.0.2.1", "::ffff:c000:201" },
		{ "64:ff9b::192.0.2.33", "64:ff9b::c000:221" },
		{ "ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff",
		  "ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff" },
	};
	static const char *const bad[] = {
		"", ":", ":::", "1", "1:", ":1", "1:2:3:4:5:6:7",
		"1:2:3:4:5:6:7:8:9", "1:2:3:4:5:6:7:8:", "1::2::3",
		"1:2:3:4::5:6:7:8", "12345::", "g::", "::1%em0", "::1 ",
		"192.0.2.1", "::192.0.2", "::192.0.2.256", "::192.0.2.1.1",
		"::192.0.2.1:1", "1:2:3:4:5:6:7:192.0.2.1", "::0001.0.0.1",
		"[::1]", "1::2:", "1:::2",
	};
	char buf[NB6_ADDRSTRLEN];
	struct in6_addr a;
	size_t i;

	for (i = 0; i < __arraycount(good); i++) {
		a = addr(good[i].in);
		ATF_CHECK_EQ(nb6_addr_format(buf, sizeof(buf), &a),
		    strlen(good[i].out));
		ATF_CHECK_STREQ(buf, good[i].out);
	}
	for (i = 0; i < __arraycount(bad); i++)
		ATF_CHECK_MSG(!nb6_addr_parse(bad[i], strlen(bad[i]), &a),
		    "\"%s\" accepted", bad[i]);
	ATF_CHECK_EQ(nb6_addr_format(buf, 10, &a), 0);

	a = addr("2001:db8:ffff::");
	ATF_CHECK(nb6_unicast(&a));
	a = addr("::");
	ATF_CHECK(!nb6_unicast(&a));
	a = addr("::1");
	ATF_CHECK(!nb6_unicast(&a));
	a = addr("ff02::1");
	ATF_CHECK(!nb6_unicast(&a));
	a = addr("::ffff:192.0.2.1");
	ATF_CHECK(!nb6_unicast(&a));
}

ATF_TC(url);
ATF_TC_HEAD(url, tc)
{

	atf_tc_set_md_var(tc, "descr", "boot file URLs");
}

ATF_TC_BODY(url, tc)
{
	static const struct {
		const char *in;
		enum nb6_scheme scheme;
		const char *host;
		uint16_t port;
		const char *path;
	} good[] = {
		{ "tftp://[2001:db8::1]/a/boot.efi", NB6_TFTP,
		  "2001:db8::1", 0, "/a/boot.efi" },
		{ "TFTP://[2001:db8::1]:6969/b;mode=octet", NB6_TFTP,
		  "2001:db8::1", 6969, "/b" },
		/* RFC 3986, 3.2.3: a port may be empty */
		{ "tftp://[2001:db8::1]:/x:", NB6_TFTP,
		  "2001:db8::1", 0, "/x:" },
		{ "nfs://[2001:db8::1]/export/root", NB6_NFS,
		  "2001:db8::1", 0, "/export/root" },
		{ "nfs://[2001:db8::1]:/export/root", NB6_NFS,
		  "2001:db8::1", 0, "/export/root" },
		{ "nfs:[2001:db8::1]:/export/a%20b", NB6_NFS,
		  "2001:db8::1", 0, "/export/a%20b" },
		{ "nfs://[fe80::1%25em0]/export/a%20b", NB6_NFS,
		  "fe80::1", 0, "/export/a b" },
		{ "http://[2001:db8::1]:8080/x?y=z", NB6_HTTP,
		  "2001:db8::1", 8080, "/x" },
		{ "tftp://[2001:db8::1]", NB6_TFTP, "2001:db8::1", 0, "" },
	};
	static const char *const bad[] = {
		"", "tftp", "tftp:", "tftp:/", "tftp://", "tftp://[", "nfs:",
		"tftp://server/x", "tftp://192.0.2.1/x", "tftp://[]/x",
		"tftp://[2001:db8::1", "tftp://[2001:db8::1]x",
		"tftp://[2001:db8::1]:0/x",
		"tftp://[2001:db8::1]:65536/x", "tftp://[2001:db8::1]:1x/y",
		"tftp://[ff02::1]/x", "tftp://[::1]/x", "tftp://[::]/x",
		"tftp:[2001:db8::1]:/x", "nfs:[2001:db8::1]/x",
		"nfs:[2001:db8::1]:x", "nfs:[2001:db8::1]:",
		"nfs://[2001:db8::1]/a%0", "nfs://[2001:db8::1]/a%zz",
		"nfs://[2001:db8::1]/a%00b", "nfs://[2001:db8::1]/a%0ab",
		"nfs://[2001:db8::1]/a\nb", "https://[2001:db8::1]/x",
		"file:///x",
	};
	char buf[256];
	struct nb6_url u;
	size_t i, n;

	for (i = 0; i < __arraycount(good); i++) {
		if (!nb6_url_parse(good[i].in, strlen(good[i].in), &u)) {
			atf_tc_fail_nonfatal("%s refused", good[i].in);
			continue;
		}
		ATF_CHECK_EQ(u.nu_scheme, good[i].scheme);
		ATF_CHECK(same(&u.nu_host, good[i].host));
		ATF_CHECK_EQ(u.nu_port, good[i].port);
		ATF_CHECK_STREQ(u.nu_path, good[i].path);
		mutilate((const uint8_t *)good[i].in, strlen(good[i].in));
	}
	for (i = 0; i < __arraycount(bad); i++)
		ATF_CHECK_MSG(!nb6_url_parse(bad[i], strlen(bad[i]), &u),
		    "\"%s\" accepted", bad[i]);
	/* a counted NUL is dropped, one within is not */
	ATF_CHECK(nb6_url_parse("tftp://[1::2]/x\0", 16, &u));
	ATF_CHECK_STREQ(u.nu_path, "/x");
	ATF_CHECK(!nb6_url_parse("tftp://[1::2]/x\0y", 17, &u));

	/* the longest path that fits, and one more */
	n = strlen(strcpy(buf, "nfs://[1::2]"));
	memset(buf + n, '/', sizeof(buf) - n);
	ATF_CHECK(nb6_url_parse(buf, n + NB6_PATHLEN - 1, &u));
	ATF_CHECK_EQ(strlen(u.nu_path), NB6_PATHLEN - 1);
	ATF_CHECK(!nb6_url_parse(buf, n + NB6_PATHLEN, &u));
}

static const uint8_t ra_good[] = {
	134, 0, 0, 0, 64, 0xc0, 0x07, 0x08, 0, 0, 0, 0, 0, 0, 0, 0,
	1, 1, 2, 0, 0, 0, 0, 1,
	5, 1, 0, 0, 0, 0, 0x05, 0xdc,
	25, 3, 0, 0, 0, 0, 1, 0, 0x20, 1, 0xd, 0xb8, 0, 0, 0, 0,
	    0, 0, 0, 0, 0, 0, 0, 0x53,
	3, 4, 64, 0xc0, 0, 0, 0x0e, 0x10, 0, 0, 0x07, 0x08, 0, 0, 0, 0,
	    0x20, 1, 0xd, 0xb8, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0,
};

ATF_TC(router_advert);
ATF_TC_HEAD(router_advert, tc)
{

	atf_tc_set_md_var(tc, "descr", "router advertisements");
}

ATF_TC_BODY(router_advert, tc)
{
	static const uint8_t lladdr[6] = { 2, 0, 0, 0, 0, 2 };
	uint8_t pkt[sizeof(ra_good) + 6 * 32];
	const struct in6_addr router = addr("fe80::1");
	struct nb6_info ni;
	struct nb6_ra ra;
	size_t i;

	ATF_REQUIRE(nb6_ra_parse(ra_good, sizeof(ra_good), &ra));
	ATF_CHECK(ra.ra_managed);
	ATF_CHECK(ra.ra_other);
	ATF_CHECK_EQ(ra.ra_lifetime, 1800);
	ATF_CHECK_EQ(ra.ra_mtu, 1500);
	ATF_CHECK(ra.ra_haslladdr);
	ATF_CHECK_EQ(ra.ra_lladdr[5], 1);
	ATF_REQUIRE_EQ(ra.ra_nprefix, 1);
	ATF_CHECK_EQ(ra.ra_prefix[0].np_len, 64);
	ATF_CHECK(ra.ra_prefix[0].np_onlink);
	ATF_CHECK(ra.ra_prefix[0].np_auto);
	ATF_CHECK_EQ(ra.ra_prefix[0].np_vltime, 3600);
	ATF_CHECK_EQ(ra.ra_prefix[0].np_pltime, 1800);
	mutilate(ra_good, sizeof(ra_good));

	nb6_info_init(&ni);
	ATF_REQUIRE(nb6_info_auto(&ni, &ra, lladdr, NULL));
	ATF_CHECK(same(&ni.nbi_addr, "2001:db8:0:1::ff:fe00:2"));
	nb6_info_ra(&ni, &ra, &router);
	ATF_CHECK_EQ(ni.nbi_flags,
	    htonl(NB6_INFO_ADDR | NB6_INFO_PREFIX | NB6_INFO_ROUTER));
	ATF_CHECK_EQ(ni.nbi_plen, 64);
	ATF_CHECK_EQ(ni.nbi_mtu, htonl(1500));
	ATF_CHECK(same(&ni.nbi_router, "fe80::1"));

	/* not a default router: no route by way of it */
	memcpy(pkt, ra_good, sizeof(ra_good));
	pkt[6] = pkt[7] = 0;
	ATF_REQUIRE(nb6_ra_parse(pkt, sizeof(ra_good), &ra));
	nb6_info_init(&ni);
	nb6_info_ra(&ni, &ra, &router);
	ATF_CHECK_EQ(ni.nbi_flags, htonl(NB6_INFO_PREFIX));

	/* an option without a length would never end */
	memcpy(pkt, ra_good, sizeof(ra_good));
	pkt[17] = 0;
	ATF_CHECK(!nb6_ra_parse(pkt, sizeof(ra_good), &ra));
	/* one that passes the end */
	memcpy(pkt, ra_good, sizeof(ra_good));
	pkt[sizeof(ra_good) - 31] = 5;
	ATF_CHECK(!nb6_ra_parse(pkt, sizeof(ra_good), &ra));

	/* an MTU below IPv6's least, a prefix longer than an address */
	memcpy(pkt, ra_good, sizeof(ra_good));
	pkt[30] = 0x04;
	pkt[sizeof(ra_good) - 30] = 129;
	ATF_REQUIRE(nb6_ra_parse(pkt, sizeof(ra_good), &ra));
	ATF_CHECK_EQ(ra.ra_mtu, 0);
	ATF_CHECK_EQ(ra.ra_nprefix, 0);

	/* more prefixes than are kept */
	memcpy(pkt, ra_good, sizeof(ra_good));
	for (i = 0; i < 6; i++)
		memcpy(pkt + sizeof(ra_good) + i * 32,
		    ra_good + sizeof(ra_good) - 32, 32);
	ATF_REQUIRE(nb6_ra_parse(pkt, sizeof(pkt), &ra));
	ATF_CHECK_EQ(ra.ra_nprefix, NB6_RA_NPREFIX);
}

/* A global prefix, not on the link, then a unique local one. */
static const uint8_t ra_two[] = {
	134, 0, 0, 0, 64, 0, 0x01, 0x68, 0, 0, 0, 0, 0, 0, 0, 0,
	3, 4, 64, 0x40, 0, 0, 0x0e, 0x10, 0, 0, 0x07, 0x08, 0, 0, 0, 0,
	    0x20, 1, 0xd, 0xb8, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0,
	3, 4, 64, 0xc0, 0, 0, 0x0e, 0x10, 0, 0, 0x07, 0x08, 0, 0, 0, 0,
	    0xfd, 0x42, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0,
};

ATF_TC(prefixes);
ATF_TC_HEAD(prefixes, tc)
{

	atf_tc_set_md_var(tc, "descr", "the right one of several prefixes");
}

ATF_TC_BODY(prefixes, tc)
{
	static const uint8_t lladdr[6] = { 2, 0, 0, 0, 0, 2 };
	const struct in6_addr router = addr("fe80::1");
	const struct in6_addr local = addr("fd42:0:0:1::1");
	const struct in6_addr global = addr("2001:db8:0:9::1");
	uint8_t pkt[sizeof(ra_two)];
	struct nb6_info ni;
	struct nb6_ra ra;

	ATF_REQUIRE(nb6_ra_parse(ra_two, sizeof(ra_two), &ra));
	ATF_REQUIRE_EQ(ra.ra_nprefix, 2);

	/* the address goes with the server */
	nb6_info_init(&ni);
	ATF_REQUIRE(nb6_info_auto(&ni, &ra, lladdr, &local));
	ATF_CHECK(same(&ni.nbi_addr, "fd42::1:0:ff:fe00:2"));
	nb6_info_ra(&ni, &ra, &router);
	ATF_CHECK_EQ(ni.nbi_flags,
	    htonl(NB6_INFO_ADDR | NB6_INFO_PREFIX | NB6_INFO_ROUTER));
	ATF_CHECK(same(&ni.nbi_prefix, "fd42:0:0:1::"));

	/* chosen again, once the server is known */
	nb6_info_init(&ni);
	ATF_REQUIRE(nb6_info_auto(&ni, &ra, lladdr, NULL));
	ATF_CHECK(same(&ni.nbi_addr, "2001:db8:0:1:0:ff:fe00:2"));
	ATF_REQUIRE(nb6_info_auto(&ni, &ra, lladdr, &local));
	ATF_CHECK(same(&ni.nbi_addr, "fd42::1:0:ff:fe00:2"));
	ATF_REQUIRE(nb6_info_auto(&ni, &ra, lladdr, &global));
	ATF_CHECK(same(&ni.nbi_addr, "2001:db8:0:1:0:ff:fe00:2"));

	/* neither on the link: all goes by way of the router */
	memcpy(pkt, ra_two, sizeof(pkt));
	pkt[16 + 32 + 3] = 0x40;
	ATF_REQUIRE(nb6_ra_parse(pkt, sizeof(pkt), &ra));
	nb6_info_init(&ni);
	ATF_REQUIRE(nb6_info_auto(&ni, &ra, lladdr, &local));
	nb6_info_ra(&ni, &ra, &router);
	ATF_CHECK_EQ(ni.nbi_flags, htonl(NB6_INFO_ADDR | NB6_INFO_ROUTER));
}

ATF_TC(neighbour);
ATF_TC_HEAD(neighbour, tc)
{

	atf_tc_set_md_var(tc, "descr", "neighbour discovery");
}

ATF_TC_BODY(neighbour, tc)
{
	static const uint8_t lladdr[6] = { 0x52, 0x54, 0, 1, 2, 3 };
	const struct in6_addr src = addr("fe80::1"), dst = addr("ff02::1");
	const struct in6_addr target = addr("2001:db8::a:b");
	uint8_t buf[NB6_ND_MAXLEN + 1];
	struct in6_addr a;
	struct nb6_nd nd;
	size_t len;
	uint16_t sum;

	len = nb6_ns_build(buf, sizeof(buf), &target, lladdr);
	ATF_REQUIRE_EQ(len, 32);
	ATF_REQUIRE(nb6_nd_parse(buf, len, &nd));
	ATF_CHECK_EQ(nd.nd_type, 135);
	ATF_CHECK(nd.nd_haslladdr);
	ATF_CHECK(memcmp(nd.nd_lladdr, lladdr, 6) == 0);
	ATF_CHECK(same(&nd.nd_target, "2001:db8::a:b"));
	mutilate(buf, len);

	sum = nb6_cksum(&src, &dst, 58, buf, len);
	buf[2] = (uint8_t)(sum >> 8);
	buf[3] = (uint8_t)(sum & 0xff);
	ATF_CHECK_EQ(nb6_cksum(&src, &dst, 58, buf, len), 0);
	buf[9] ^= 1;
	ATF_CHECK(nb6_cksum(&src, &dst, 58, buf, len) != 0);

	len = nb6_ns_build(buf, sizeof(buf), &target, NULL);
	ATF_CHECK_EQ(len, 24);
	ATF_REQUIRE(nb6_nd_parse(buf, len, &nd));
	ATF_CHECK(!nd.nd_haslladdr);
	ATF_CHECK_EQ(nb6_ns_build(buf, 23, &target, NULL), 0);

	len = nb6_na_build(buf, sizeof(buf), &target, lladdr,
	    NB6_NA_SOLICITED | NB6_NA_OVERRIDE);
	ATF_REQUIRE(nb6_nd_parse(buf, len, &nd));
	ATF_CHECK_EQ(nd.nd_type, 136);
	ATF_CHECK_EQ(nd.nd_flags, NB6_NA_SOLICITED | NB6_NA_OVERRIDE);
	ATF_CHECK(nd.nd_haslladdr);

	ATF_CHECK_EQ(nb6_rs_build(buf, sizeof(buf), lladdr), 16);
	ATF_CHECK_EQ(nb6_rs_build(buf, sizeof(buf), NULL), 8);
	ATF_CHECK_EQ(nb6_rs_build(buf, 15, lladdr), 0);

	nb6_linklocal(lladdr, &a);
	ATF_CHECK(same(&a, "fe80::5054:ff:fe01:203"));
	nb6_solicited_node(&a, &a);
	ATF_CHECK(same(&a, "ff02::1:ff01:203"));

	a = addr("2001:db8:80::");
	ATF_CHECK(nb6_prefix_match(&a, &target, 32));
	ATF_CHECK(nb6_prefix_match(&a, &target, 40));
	ATF_CHECK(!nb6_prefix_match(&a, &target, 41));
	ATF_CHECK(nb6_prefix_match(&a, &target, 0));
	ATF_CHECK(nb6_prefix_match(&a, &a, 128));
	ATF_CHECK(!nb6_prefix_match(&a, &a, 129));
}

/* Compose a server's message. */
struct msg {
	uint8_t	b[1024];
	size_t	len;
};

static size_t
opt(struct msg *m, int code, const void *data, size_t len)
{
	size_t at = m->len;

	put16(m->b + at, (uint32_t)code);
	put16(m->b + at + 2, (uint32_t)len);
	memcpy(m->b + at + 4, data, len);
	m->len += 4 + len;
	return at;
}

static void
reply(struct msg *m, const char *a, uint32_t pltime, uint32_t vltime,
    int status, const char *url)
{
	static const uint8_t cid[] = { 0, 3, 0, 1, 2, 0, 0, 0, 0, 2 };
	static const uint8_t sid[] = { 0, 3, 0, 1, 2, 0, 0, 0, 0, 1 };
	struct msg ia = { .len = 12 }, in = { .len = 24 };
	struct in6_addr ad;
	uint8_t st[2];

	memset(m, 0, sizeof(*m));
	put32(m->b, 0x123456);
	m->b[0] = NB6_DHCP_REPLY;
	m->len = 4;
	opt(m, 1, cid, sizeof(cid));
	opt(m, 2, sid, sizeof(sid));
	if (a != NULL) {
		ad = addr(a);
		memcpy(in.b, &ad, 16);
		put32(in.b + 16, pltime);
		put32(in.b + 20, vltime);
		put32(ia.b, 0xabcdef01);
		opt(&ia, 5, in.b, in.len);
		if (status >= 0) {
			put16(st, (uint32_t)status);
			opt(&ia, 13, st, sizeof(st));
		}
		opt(m, 3, ia.b, ia.len);
	}
	if (url != NULL)
		opt(m, 59, url, strlen(url));
}

ATF_TC(dhcp);
ATF_TC_HEAD(dhcp, tc)
{

	atf_tc_set_md_var(tc, "descr", "DHCPv6 messages");
}

ATF_TC_BODY(dhcp, tc)
{
	static const char root[] = "\0\0050x100\0\034root=nfs://[2001:db8::9]/r/x";
	static const uint8_t notok[] = { 0, 1, 'n', 'o' };
	struct nb6_dhcp_req dr;
	struct nb6_dhcp dh;
	struct nb6_info ni;
	struct nb6_url url;
	struct in6_addr a;
	struct msg m;
	uint8_t duid[16];
	size_t len;

	reply(&m, "2001:db8::77", 100, 200, 0,
	    "tftp://[2001:db8::1]/boot.efi");
	ATF_REQUIRE(nb6_dhcp_parse(m.b, m.len, &dh));
	ATF_CHECK_EQ(dh.dh_type, NB6_DHCP_REPLY);
	ATF_CHECK_EQ(dh.dh_xid, 0x123456);
	ATF_CHECK_EQ(dh.dh_status, 0);
	ATF_CHECK_EQ(dh.dh_clientidlen, 10);
	ATF_CHECK_EQ(dh.dh_serveridlen, 10);
	ATF_REQUIRE(dh.dh_hasaddr);
	ATF_CHECK(same(&dh.dh_addr, "2001:db8::77"));
	ATF_CHECK_EQ(dh.dh_iaid, 0xabcdef01);
	ATF_CHECK_EQ(dh.dh_pltime, 100);
	ATF_CHECK_EQ(dh.dh_vltime, 200);
	ATF_CHECK(!nb6_dhcp_root(&dh, &url));
	ATF_CHECK(nb6_dhcp_bootfile(&dh, &url));
	ATF_CHECK_STREQ(url.nu_path, "/boot.efi");
	mutilate(m.b, m.len);

	nb6_info_init(&ni);
	nb6_info_dhcp(&ni, &dh);
	ATF_CHECK_EQ(ni.nbi_flags, htonl(NB6_INFO_ADDR | NB6_INFO_DHCP));
	ATF_CHECK_EQ(ni.nbi_duidlen, 10);

	/* every truncation cuts an option, but those between options */
	for (len = 5; len < m.len; len++)
		ATF_CHECK_EQ(nb6_dhcp_parse(m.b, len, &dh),
		    len == 18 || len == 32 || len == 82);

	/* the root in the URL, and in the parameters */
	reply(&m, NULL, 0, 0, -1, "nfs://[2001:db8::1]/export");
	ATF_REQUIRE(nb6_dhcp_parse(m.b, m.len, &dh));
	ATF_CHECK(!dh.dh_hasaddr);
	ATF_REQUIRE(nb6_dhcp_root(&dh, &url));
	ATF_CHECK_STREQ(url.nu_path, "/export");
	reply(&m, NULL, 0, 0, -1, "tftp://[2001:db8::1]/boot.efi");
	opt(&m, 60, root, sizeof(root) - 1);
	ATF_REQUIRE(nb6_dhcp_parse(m.b, m.len, &dh));
	ATF_REQUIRE(nb6_dhcp_root(&dh, &url));
	ATF_CHECK(same(&url.nu_host, "2001:db8::9"));
	ATF_CHECK_STREQ(url.nu_path, "/r/x");
	mutilate(m.b, m.len);

	/* addresses that are none */
	reply(&m, "2001:db8::77", 100, 200, 2, NULL);
	ATF_REQUIRE(nb6_dhcp_parse(m.b, m.len, &dh));
	ATF_CHECK_MSG(!dh.dh_hasaddr, "refused association");
	reply(&m, "2001:db8::77", 201, 200, -1, NULL);
	ATF_REQUIRE(nb6_dhcp_parse(m.b, m.len, &dh));
	ATF_CHECK_MSG(!dh.dh_hasaddr, "preferred longer than valid");
	reply(&m, "2001:db8::77", 0, 0, -1, NULL);
	ATF_REQUIRE(nb6_dhcp_parse(m.b, m.len, &dh));
	ATF_CHECK_MSG(!dh.dh_hasaddr, "expired");
	reply(&m, "ff02::1", 100, 200, -1, NULL);
	ATF_REQUIRE(nb6_dhcp_parse(m.b, m.len, &dh));
	ATF_CHECK_MSG(!dh.dh_hasaddr, "multicast");

	reply(&m, NULL, 0, 0, -1, NULL);
	opt(&m, 13, notok, sizeof(notok));
	ATF_REQUIRE(nb6_dhcp_parse(m.b, m.len, &dh));
	ATF_CHECK_EQ(dh.dh_status, 1);

	/* requests: as a server would read them */
	ATF_REQUIRE_EQ(nb6_duid_ll(duid, sizeof(duid),
	    (const uint8_t *)"\2\0\0\0\0\2"), 10);
	ATF_CHECK_EQ(nb6_duid_ll(duid, 9, duid), 0);
	a = addr("2001:db8::77");
	memset(&dr, 0, sizeof(dr));
	dr.dr_type = NB6_DHCP_REQUEST;
	dr.dr_xid = 0xff123456;
	dr.dr_clientid = duid;
	dr.dr_clientidlen = 10;
	dr.dr_serverid = duid;
	dr.dr_serveridlen = 10;
	dr.dr_iaid = 7;
	dr.dr_addr = &a;
	dr.dr_userclass = "NetBSD:test";
	len = nb6_dhcp_build(m.b, sizeof(m.b), &dr);
	ATF_REQUIRE(len != 0);
	ATF_REQUIRE(nb6_dhcp_parse(m.b, len, &dh));
	ATF_CHECK_EQ(dh.dh_type, NB6_DHCP_REQUEST);
	ATF_CHECK_EQ(dh.dh_xid, 0x123456);
	ATF_CHECK_EQ(dh.dh_clientidlen, 10);
	ATF_CHECK_EQ(dh.dh_serveridlen, 10);
	/* one octet less is never enough */
	ATF_CHECK_EQ(nb6_dhcp_build(m.b, len, &dr), len);
	ATF_CHECK_EQ(nb6_dhcp_build(m.b, len - 1, &dr), 0);
}

ATF_TC(rpcbind);
ATF_TC_HEAD(rpcbind, tc)
{

	atf_tc_set_md_var(tc, "descr", "universal addresses");
}

ATF_TC_BODY(rpcbind, tc)
{
	static const struct {
		const char *s;
		uint16_t port;
	} t[] = {
		{ "::.8.1", 2049 }, { "fe80::1%em0.3.255", 1023 },
		{ "192.0.2.1.0.111", 111 },
		{ "", 0 }, { ".", 0 }, { "..", 0 }, { "::.0.0", 0 },
		{ "::.8", 0 }, { "::.8.", 0 }, { "::..8", 0 },
		{ "::.256.1", 0 }, { "::.8.x", 0 },
	};
	uint8_t b[64];
	uint16_t port;
	size_t i, n;

	for (i = 0; i < __arraycount(t); i++) {
		n = strlen(t[i].s);
		memset(b, 0, sizeof(b));
		put32(b, (uint32_t)n);
		memcpy(b + 4, t[i].s, n);
		port = 0;
		ATF_CHECK_EQ_MSG(nb6_rpcb_port(b, 4 + n, &port),
		    t[i].port != 0, "\"%s\"", t[i].s);
		ATF_CHECK_EQ_MSG(port, t[i].port, "\"%s\"", t[i].s);
		ATF_CHECK(!nb6_rpcb_port(b, 3 + n, &port));
		mutilate(b, 4 + n);
	}
	ATF_CHECK_EQ(nb6_rpcb_args(b, sizeof(b), 100005, 3, false), 24);
	ATF_CHECK_EQ(nb6_rpcb_args(b, 23, 100005, 3, false), 0);
}

ATF_TC(record);
ATF_TC_HEAD(record, tc)
{

	atf_tc_set_md_var(tc, "descr", "the loader's record");
}

ATF_TC_BODY(record, tc)
{
	uint8_t big[sizeof(struct nb6_info) + 32];
	struct nb6_info ni, in;
	struct nb6_url url;

	nb6_info_init(&ni);
	ni.nbi_addr = addr("2001:db8::2");
	ni.nbi_vltime = ni.nbi_pltime = htonl(100);
	ni.nbi_flags = htonl(NB6_INFO_ADDR);
	ATF_REQUIRE(nb6_url_parse("nfs://[1::2]/x", 14, &url));
	nb6_info_root(&ni, &url);
	ATF_REQUIRE(nb6_info_load(&in, &ni, sizeof(ni)));
	ATF_CHECK(memcmp(&in, &ni, sizeof(ni)) == 0);

	/* from a newer loader, and shorter than it says */
	memset(big, 0xff, sizeof(big));
	memcpy(big, &ni, sizeof(ni));
	put32(big + offsetof(struct nb6_info, nbi_size), sizeof(big));
	ATF_CHECK(nb6_info_load(&in, big, sizeof(big)));
	ATF_CHECK(memcmp(&in, &ni, sizeof(ni)) == 0);
	ATF_CHECK(!nb6_info_load(&in, big, sizeof(big) - 1));
	ATF_CHECK_EQ(in.nbi_flags, 0);

	/* nonsense is dropped */
	ni.nbi_vltime = 0;
	ni.nbi_plen = 200;
	ni.nbi_duidlen = 255;
	ni.nbi_mtu = htonl(68);
	ni.nbi_flags |= htonl(NB6_INFO_PREFIX | NB6_INFO_ROUTER);
	memset(ni.nbi_path, 'x', sizeof(ni.nbi_path));
	ATF_REQUIRE(nb6_info_load(&in, &ni, sizeof(ni)));
	ATF_CHECK_EQ(in.nbi_flags, htonl(NB6_INFO_ROOT));
	ATF_CHECK_EQ(in.nbi_duidlen, 0);
	ATF_CHECK_EQ(in.nbi_mtu, 0);
	ATF_CHECK_EQ(strlen(in.nbi_path), sizeof(in.nbi_path) - 1);
}

ATF_TC(noise);
ATF_TC_HEAD(noise, tc)
{

	atf_tc_set_md_var(tc, "descr", "arbitrary octets");
}

ATF_TC_BODY(noise, tc)
{
	static const uint8_t first[] = { 134, 135, 136, 2, 7 };
	uint32_t x = 1;
	uint8_t b[200];
	size_t i, j, len;

	for (i = 0; i < 200000; i++) {
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		len = x % sizeof(b);
		for (j = 0; j < len; j++) {
			x ^= x << 13; x ^= x >> 17; x ^= x << 5;
			/* small numbers often, for lengths that fit */
			b[j] = (x & 0x300) != 0 ? x & 0x07 : x & 0xff;
		}
		if (len > 1) {
			b[0] = first[i % sizeof(first)];
			b[1] = 0;
		}
		parse_all(b, len);
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, address);
	ATF_TP_ADD_TC(tp, url);
	ATF_TP_ADD_TC(tp, router_advert);
	ATF_TP_ADD_TC(tp, prefixes);
	ATF_TP_ADD_TC(tp, neighbour);
	ATF_TP_ADD_TC(tp, dhcp);
	ATF_TP_ADD_TC(tp, rpcbind);
	ATF_TP_ADD_TC(tp, record);
	ATF_TP_ADD_TC(tp, noise);
	return atf_no_error();
}
