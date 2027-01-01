/*-
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Print what a netlink route socket says, one line per object, so that the
 * test can compare it with what the system's own tools say.
 *
 *	h_netlink_dump link | addr | route | neigh [4 | 6]
 *	h_netlink_dump getlink <name>
 *	h_netlink_dump getroute <address>
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_netlink_common.h"

#define	NLINKS	512

static struct {
	int index;
	char name[16];
} links[NLINKS];
static int nlinks;

static void
out_name(int index)
{
	int i;

	for (i = 0; i < nlinks; i++)
		if (links[i].index == index) {
			out_s(links[i].name);
			return;
		}
	out_c('#');
	out_u(index);
}

static void
out_mac(const uint8_t *p, size_t len)
{
	size_t i;

	for (i = 0; i < len; i++) {
		if (i != 0)
			out_c(':');
		out_x(p[i], 2);
	}
}

/* An IPv6 address the way RFC 5952 writes it. */
static void
out_ip6(const uint8_t *a)
{
	uint16_t w[8];
	int i, j, best = -1, bestlen = 1;

	for (i = 0; i < 8; i++)
		w[i] = a[2 * i] << 8 | a[2 * i + 1];
	for (i = 0; i < 8; i = j + 1) {
		for (j = i; j < 8 && w[j] == 0; j++)
			continue;
		if (j - i > bestlen) {
			best = i;
			bestlen = j - i;
		}
	}
	/* Addresses that embed an IPv4 one end in its notation. */
	if (best == 0 && (bestlen == 6 || (bestlen == 7 && w[7] != 1) ||
	    (bestlen == 5 && w[5] == 0xffff))) {
		out_s(bestlen == 5 ? "::ffff:" : "::");
		for (i = 12; i < 16; i++) {
			out_u(a[i]);
			if (i != 15)
				out_c('.');
		}
		return;
	}
	for (i = 0; i < 8; i++) {
		if (i == best) {
			out_s("::");
			i += bestlen - 1;
			continue;
		}
		if (i != 0 && i != best + bestlen)
			out_c(':');
		out_x(w[i], 1);
	}
}

static void
out_ip(int family, const void *p)
{
	const uint8_t *a = p;
	int i;

	if (family == L_AF_INET6) {
		out_ip6(a);
		return;
	}
	for (i = 0; i < 4; i++) {
		if (i != 0)
			out_c('.');
		out_u(a[i]);
	}
}

static void
out_field(const char *name, unsigned long v)
{
	out_c(' ');
	out_s(name);
	out_c(' ');
	out_u(v);
}

static void
out_flags(const char *name, unsigned long v)
{
	out_c(' ');
	out_s(name);
	out_s(" 0x");
	out_x(v, 1);
}

static void
note_link(const struct nlh *h, void *arg __unused)
{
	const struct ifinfo *ifi = DATA(h);
	const char *name;
	size_t len;

	CHECK(h->type == RTM_NEWLINK_);
	attr_check(h, sizeof(*ifi));
	name = attr_find(h, sizeof(*ifi), IFLA_IFNAME_, &len);
	CHECK(name != NULL && len <= sizeof(links[0].name));
	CHECK(nlinks < NLINKS);
	links[nlinks].index = ifi->index;
	memcpy(links[nlinks].name, name, len);
	nlinks++;
}

static void
print_link(const struct nlh *h, void *arg __unused)
{
	const struct ifinfo *ifi = DATA(h);
	const uint8_t *p;
	size_t len;

	CHECK(h->type == RTM_NEWLINK_);
	attr_check(h, sizeof(*ifi));
	out_s("link ");
	p = attr_find(h, sizeof(*ifi), IFLA_IFNAME_, &len);
	CHECK(p != NULL);
	out_s((const char *)p);
	out_field("index", ifi->index);
	out_flags("flags", ifi->flags);
	out_field("type", ifi->type);
	out_field("mtu", attr_u32(h, sizeof(*ifi), IFLA_MTU_, 0));
	p = attr_find(h, sizeof(*ifi), IFLA_OPERSTATE_, &len);
	if (p != NULL)
		out_field("state", *p);
	p = attr_find(h, sizeof(*ifi), IFLA_ADDRESS_, &len);
	if (p != NULL && len != 0) {
		out_s(" addr ");
		out_mac(p, len);
	}
	p = attr_find(h, sizeof(*ifi), IFLA_BROADCAST_, &len);
	if (p != NULL && len != 0) {
		out_s(" brd ");
		out_mac(p, len);
	}
	/* The counters: 32 bits in one, 64 in the other. */
	p = attr_find(h, sizeof(*ifi), IFLA_STATS_, &len);
	if (p != NULL)
		CHECK(len >= 23 * sizeof(uint32_t));
	p = attr_find(h, sizeof(*ifi), IFLA_STATS64_, &len);
	if (p != NULL) {
		uint64_t c[4];

		CHECK(len >= 23 * sizeof(uint64_t));
		memcpy(c, p, sizeof(c));
		out_field("rxpackets", c[0]);
		out_field("txpackets", c[1]);
		out_field("rxbytes", c[2]);
		out_field("txbytes", c[3]);
	}
	out_c('\n');
}

static void
print_addr(const struct nlh *h, void *arg __unused)
{
	const struct ifamsg *ifa = DATA(h);
	const uint8_t *addr, *local;
	const void *p;
	size_t len;

	CHECK(h->type == RTM_NEWADDR_);
	attr_check(h, sizeof(*ifa));
	addr = attr_find(h, sizeof(*ifa), IFA_ADDRESS_, &len);
	local = attr_find(h, sizeof(*ifa), IFA_LOCAL_, &len);
	CHECK(addr != NULL);
	if (local == NULL)
		local = addr;
	out_s("addr ");
	out_name(ifa->index);
	out_s(ifa->family == L_AF_INET ? " inet " : " inet6 ");
	out_ip(ifa->family, local);
	out_c('/');
	out_u(ifa->prefixlen);
	out_field("scope", ifa->scope);
	out_flags("flags", attr_u32(h, sizeof(*ifa), IFA_FLAGS_, ifa->flags));
	if (memcmp(local, addr, ifa->family == L_AF_INET ? 4 : 16) != 0) {
		out_s(" peer ");
		out_ip(ifa->family, addr);
	}
	p = attr_find(h, sizeof(*ifa), IFA_BROADCAST_, &len);
	if (p != NULL) {
		out_s(" brd ");
		out_ip(ifa->family, p);
	}
	p = attr_find(h, sizeof(*ifa), IFA_CACHEINFO_, &len);
	if (p != NULL) {
		uint32_t ci[4];

		CHECK(len == sizeof(ci));
		memcpy(ci, p, sizeof(ci));
		CHECK(ci[0] <= ci[1]);
		if (ci[1] != 0xffffffffU) {
			out_field("preferred", ci[0]);
			out_field("valid", ci[1]);
		}
	}
	out_c('\n');
}

static void
print_route(const struct nlh *h, void *arg __unused)
{
	static const uint8_t zero[16];
	const struct rtm *rtm = DATA(h);
	const void *p;
	size_t len;

	CHECK(h->type == RTM_NEWROUTE_);
	attr_check(h, sizeof(*rtm));
	out_s(rtm->family == L_AF_INET ? "route inet " : "route inet6 ");
	p = attr_find(h, sizeof(*rtm), RTA_DST_, &len);
	CHECK(p != NULL || rtm->dst_len == 0);
	out_ip(rtm->family, p != NULL ? p : zero);
	out_c('/');
	out_u(rtm->dst_len);
	p = attr_find(h, sizeof(*rtm), RTA_GATEWAY_, &len);
	if (p != NULL) {
		out_s(" via ");
		out_ip(rtm->family, p);
	}
	out_s(" dev ");
	out_name(attr_u32(h, sizeof(*rtm), RTA_OIF_, 0));
	out_field("table", attr_u32(h, sizeof(*rtm), RTA_TABLE_, rtm->table));
	out_field("type", rtm->type);
	out_field("scope", rtm->scope);
	out_field("proto", rtm->protocol);
	p = attr_find(h, sizeof(*rtm), RTA_PREFSRC_, &len);
	if (p != NULL) {
		out_s(" src ");
		out_ip(rtm->family, p);
	}
	p = attr_find(h, sizeof(*rtm), RTA_METRICS_, &len);
	if (p != NULL) {
		const struct attr *a = p;

		CHECK(len >= sizeof(*a) + sizeof(uint32_t));
		if (a->type == RTAX_MTU_) {
			uint32_t mtu;

			memcpy(&mtu, a + 1, sizeof(mtu));
			out_field("mtu", mtu);
		}
	}
	out_c('\n');
}

static void
print_neigh(const struct nlh *h, void *arg __unused)
{
	const struct ndm *ndm = DATA(h);
	const void *p;
	size_t len;

	CHECK(h->type == RTM_NEWNEIGH_);
	attr_check(h, sizeof(*ndm));
	out_s(ndm->family == L_AF_INET ? "neigh inet " : "neigh inet6 ");
	p = attr_find(h, sizeof(*ndm), NDA_DST_, &len);
	CHECK(p != NULL);
	out_ip(ndm->family, p);
	out_s(" dev ");
	out_name(ndm->ifindex);
	p = attr_find(h, sizeof(*ndm), NDA_LLADDR_, &len);
	if (p != NULL) {
		out_s(" lladdr ");
		out_mac(p, len);
	}
	out_flags("state", ndm->state);
	out_flags("flags", ndm->flags);
	out_c('\n');
}

static int
hexval(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	return -1;
}

/* "a.b.c.d" or a plain IPv6 address; returns the family. */
static int
parse_ip(const char *s, uint8_t *a)
{
	uint16_t w[8];
	const char *p;
	int n = 0, gap = -1, i;

	for (p = s; *p != '\0' && *p != ':'; p++)
		continue;
	if (*p == '\0') {
		for (i = 0; i < 4; i++) {
			unsigned v = 0;

			CHECK(*s >= '0' && *s <= '9');
			while (*s >= '0' && *s <= '9')
				v = v * 10 + *s++ - '0';
			a[i] = v;
			CHECK(*s++ == (i == 3 ? '\0' : '.'));
		}
		return L_AF_INET;
	}
	if (s[0] == ':' && s[1] == ':') {
		gap = 0;
		s += 2;
	}
	while (*s != '\0') {
		unsigned v = 0;

		CHECK(n < 8 && hexval(*s) >= 0);
		while (hexval(*s) >= 0)
			v = v << 4 | hexval(*s++);
		w[n++] = v;
		if (*s == ':') {
			s++;
			if (*s == ':') {
				CHECK(gap < 0);
				gap = n;
				s++;
			}
		} else
			CHECK(*s == '\0');
	}
	CHECK(gap >= 0 ? n < 8 : n == 8);
	memset(a, 0, 16);
	for (i = 0; i < n; i++) {
		int j = gap >= 0 && i >= gap ? i + 8 - n : i;

		a[2 * j] = w[i] >> 8;
		a[2 * j + 1] = w[i] & 0xff;
	}
	return L_AF_INET6;
}

/* Print the single answer to a request, or "error <errno>". */
static int
single(int s, struct req *r, uint32_t port,
    void (*fn)(const struct nlh *, void *))
{
	const struct nlh *h = (const struct nlh *)dump_buf;
	long n;

	nl_send(s, r);
	CHECK((n = l_recv(s, dump_buf, sizeof(dump_buf), 0)) >= (long)HDRLEN);
	CHECK(h->len <= (size_t)n && h->pid == port && h->seq == r->u.h.seq);
	if (h->type == T_ERROR) {
		int e;

		memcpy(&e, DATA(h), sizeof(e));
		out_s("error ");
		out_u(-e);
		out_c('\n');
		return 2;
	}
	(*fn)(h, NULL);
	return 0;
}

int
nl_main(int argc, char **argv)
{
	static const struct {
		const char *name;
		int type;
		void (*fn)(const struct nlh *, void *);
	} kinds[] = {
		{ "link", RTM_GETLINK_, print_link },
		{ "addr", RTM_GETADDR_, print_addr },
		{ "route", RTM_GETROUTE_, print_route },
		{ "neigh", RTM_GETNEIGH_, print_neigh },
	};
	struct req r;
	uint32_t port;
	unsigned i;
	int s, family = L_AF_UNSPEC;

	CHECK(argc >= 2);
	s = nl_open(&port);
	nl_dump_request(s, RTM_GETLINK_, L_AF_UNSPEC, 1);
	CHECK(nl_dump_read(s, 1, port, note_link, NULL) > 0);

	if (strcmp(argv[1], "getlink") == 0) {
		struct ifinfo ifi;

		CHECK(argc == 3);
		memset(&ifi, 0, sizeof(ifi));
		req_init(&r, RTM_GETLINK_, F_REQUEST, 2, &ifi, sizeof(ifi));
		req_attr(&r, IFLA_IFNAME_, argv[2], strlen(argv[2]) + 1);
		return single(s, &r, port, print_link);
	}
	if (strcmp(argv[1], "getroute") == 0) {
		struct rtm rtm;
		uint8_t a[16];
		size_t alen;

		CHECK(argc == 3);
		memset(&rtm, 0, sizeof(rtm));
		rtm.family = parse_ip(argv[2], a);
		alen = rtm.family == L_AF_INET ? 4 : 16;
		rtm.dst_len = alen * 8;
		req_init(&r, RTM_GETROUTE_, F_REQUEST, 2, &rtm, sizeof(rtm));
		req_attr(&r, RTA_DST_, a, alen);
		return single(s, &r, port, print_route);
	}

	if (argc == 3)
		family = parse_u(argv[2]) == 4 ? L_AF_INET : L_AF_INET6;
	for (i = 0; i < __arraycount(kinds); i++) {
		if (strcmp(argv[1], kinds[i].name) != 0)
			continue;
		nl_dump_request(s, kinds[i].type, family, 3);
		CHECK(nl_dump_read(s, 3, port, kinds[i].fn, NULL) >= 0);
		return 0;
	}
	CHECK(!"known kind");
	return 1;
}
