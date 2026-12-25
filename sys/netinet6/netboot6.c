/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Network boot over IPv6: the packets and URLs that configure it.  See
 * netboot6.h.  Compiled into the boot loaders, the kernel and a test
 * program.  Packets are read octet by octet: they have no alignment.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>

#if defined(_KERNEL)
#include <sys/systm.h>
#elif defined(_STANDALONE)
#include <lib/libkern/libkern.h>
#else
#include <stdbool.h>
#include <string.h>
#endif

#include <netinet/in.h>

#include <netinet6/netboot6.h>

static uint16_t
get16(const uint8_t *p)
{

	return (uint16_t)(p[0] << 8 | p[1]);
}

static uint32_t
get32(const uint8_t *p)
{

	return (uint32_t)get16(p) << 16 | get16(p + 2);
}

static void
put16(uint8_t *p, uint32_t v)
{

	p[0] = (uint8_t)(v >> 8);
	p[1] = (uint8_t)v;
}

static void
put32(uint8_t *p, uint32_t v)
{

	put16(p, v >> 16);
	put16(p + 2, v);
}

/* ------------------------------------------------------------------ */
/* Text */

static int
digit(char c, int base)
{
	int d;

	if (c >= '0' && c <= '9')
		d = c - '0';
	else if (c >= 'a' && c <= 'f')
		d = c - 'a' + 10;
	else if (c >= 'A' && c <= 'F')
		d = c - 'A' + 10;
	else
		return -1;
	return d < base ? d : -1;
}

/* A decimal number of at most max; how many characters it has, or 0. */
static size_t
decimal(const char *s, size_t len, uint32_t max, uint32_t *vp)
{
	uint32_t v = 0;
	size_t i;

	for (i = 0; i < len && digit(s[i], 10) >= 0; i++) {
		v = v * 10 + (uint32_t)digit(s[i], 10);
		if (v > max || i >= 9)
			return 0;
	}
	*vp = v;
	return i;
}

/* The dotted quad at the end of an address (RFC 4291, 2.2, form 3). */
static bool
parse_quad(const char *s, size_t len, uint8_t *out)
{
	uint32_t v;
	size_t n;
	int i;

	for (i = 0; i < 4; i++) {
		if (i > 0) {
			if (len == 0 || *s != '.')
				return false;
			s++;
			len--;
		}
		n = decimal(s, len, 255, &v);
		if (n == 0 || n > 3)
			return false;
		out[i] = (uint8_t)v;
		s += n;
		len -= n;
	}
	return len == 0;
}

/* An address as text, all len characters of it. */
bool
nb6_addr_parse(const char *s, size_t len, struct in6_addr *addr)
{
	uint8_t b[16];
	size_t i, n, at = 0, gap = sizeof(b) + 1;	/* no "::" yet */
	uint32_t v;

	memset(b, 0, sizeof(b));
	i = 0;
	if (len >= 2 && s[0] == ':' && s[1] == ':') {
		gap = 0;
		i = 2;
	}
	while (i < len) {
		for (n = 0, v = 0; i + n < len && n < 4 &&
		    digit(s[i + n], 16) >= 0; n++)
			v = v << 4 | (uint32_t)digit(s[i + n], 16);
		if (n == 0 || at + 2 > sizeof(b))
			return false;
		if (i + n < len && s[i + n] == '.') {
			if (at + 4 > sizeof(b) ||
			    !parse_quad(s + i, len - i, b + at))
				return false;
			at += 4;
			break;
		}
		put16(b + at, v);
		at += 2;
		i += n;
		if (i == len)
			break;
		if (s[i++] != ':' || i == len)
			return false;
		if (s[i] == ':') {
			if (gap <= sizeof(b))
				return false;
			gap = at;
			i++;
		}
	}
	if (gap <= sizeof(b)) {
		/* "::" stands for at least one group */
		if (at + 2 > sizeof(b))
			return false;
		n = at - gap;
		memmove(b + sizeof(b) - n, b + gap, n);
		memset(b + gap, 0, sizeof(b) - at);
	} else if (at != sizeof(b))
		return false;
	memcpy(addr, b, sizeof(b));
	return true;
}

/*
 * An address as RFC 5952 wants it written.  Returns its length; the
 * buffer, NB6_ADDRSTRLEN or larger, is always terminated.
 */
size_t
nb6_addr_format(char *buf, size_t size, const struct in6_addr *addr)
{
	static const char hex[] = "0123456789abcdef";
	uint8_t b[16];
	u_int g, v, run, start = 8, longest = 1;
	size_t at = 0;
	int shift;
	bool some;

	if (size < NB6_ADDRSTRLEN) {
		if (size > 0)
			buf[0] = '\0';
		return 0;
	}
	memcpy(b, addr, sizeof(b));
	for (g = 0; g < 8; g += run + 1) {
		for (run = 0; g + run < 8 && get16(b + 2 * (g + run)) == 0;)
			run++;
		if (run > longest) {
			longest = run;
			start = g;
		}
	}
	for (g = 0; g < 8; g++) {
		if (g == start) {
			buf[at++] = ':';
			buf[at++] = ':';
			g += longest - 1;
			continue;
		}
		if (g > 0 && buf[at - 1] != ':')
			buf[at++] = ':';
		v = get16(b + 2 * g);
		some = false;
		for (shift = 12; shift >= 0; shift -= 4) {
			if (some || (v >> shift & 0xf) != 0 || shift == 0) {
				buf[at++] = hex[v >> shift & 0xf];
				some = true;
			}
		}
	}
	buf[at] = '\0';
	return at;
}

/* Whether a host can have this address and others can reach it there. */
bool
nb6_unicast(const struct in6_addr *addr)
{
	static const uint8_t zero[15];
	uint8_t b[16];

	memcpy(b, addr, sizeof(b));
	if (b[0] == 0xff)			/* multicast */
		return false;
	if (memcmp(b, zero, 15) == 0 && b[15] <= 1)	/* ::, ::1 */
		return false;
	if (memcmp(b, zero, 10) == 0 && b[10] == 0xff && b[11] == 0xff)
		return false;			/* an IPv4 address */
	return true;
}

static bool
prefixed(const char *s, size_t len, const char *what)
{
	size_t i;
	char c;

	for (i = 0; what[i] != '\0'; i++) {
		if (i >= len)
			return false;
		c = s[i];
		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		if (c != what[i])
			return false;
	}
	return true;
}

/*
 * A boot file URL, or an NFS root written as a mount would show it:
 *	tftp://[2001:db8::1]/path	(RFC 3617)
 *	nfs://[2001:db8::1]:2049/path	(RFC 2224)
 *	http://[2001:db8::1]/path
 *	nfs:[2001:db8::1]:/path
 * The host must be an address: nothing here can ask a name server.
 * A zone identifier (RFC 6874) is accepted and dropped, there being one
 * interface; it means nothing on another machine anyway.
 */
bool
nb6_url_parse(const char *s, size_t len, struct nb6_url *url)
{
	size_t i, at, hostlen;
	uint32_t port = 0;
	bool slashes;
	int hi, lo;
	char c;

	memset(url, 0, sizeof(*url));

	/* A string option may have its NUL counted. */
	while (len > 0 && s[len - 1] == '\0')
		len--;

	if (prefixed(s, len, "tftp:")) {
		url->nu_scheme = NB6_TFTP;
		i = 5;
	} else if (prefixed(s, len, "nfs:")) {
		url->nu_scheme = NB6_NFS;
		i = 4;
	} else if (prefixed(s, len, "http:")) {
		url->nu_scheme = NB6_HTTP;
		i = 5;
	} else
		return false;
	s += i;
	len -= i;
	slashes = prefixed(s, len, "//");
	if (slashes) {
		s += 2;
		len -= 2;
	} else if (url->nu_scheme != NB6_NFS)
		return false;

	if (len == 0 || *s != '[')
		return false;
	s++;
	len--;
	for (hostlen = 0; hostlen < len && s[hostlen] != ']';)
		hostlen++;
	if (hostlen == len)
		return false;
	for (i = 0; i < hostlen && s[i] != '%';)
		i++;
	if (!nb6_addr_parse(s, i, &url->nu_host) || !nb6_unicast(&url->nu_host))
		return false;
	s += hostlen + 1;
	len -= hostlen + 1;

	if (len > 0 && *s == ':') {
		s++;
		len--;
		i = decimal(s, len, 65535, &port);
		if (i == 0 && (slashes ? len != 0 && *s != '/' :
		    len == 0 || *s != '/'))
			return false;
		if (i != 0 && port == 0)
			return false;
		s += i;
		len -= i;
		url->nu_port = (uint16_t)port;
	} else if (!slashes)
		return false;
	if (len > 0 && *s != '/')
		return false;

	for (i = at = 0; i < len; i++) {
		c = s[i];
		if (slashes) {
			if (c == '?' || c == '#')
				break;
			if (url->nu_scheme == NB6_TFTP &&
			    prefixed(s + i, len - i, ";mode="))
				break;
			if (c == '%') {
				if (len - i < 3 ||
				    (hi = digit(s[i + 1], 16)) < 0 ||
				    (lo = digit(s[i + 2], 16)) < 0)
					return false;
				c = (char)(hi << 4 | lo);
				i += 2;
			}
		}
		/* It is printed and passed on: no control characters. */
		if ((unsigned char)c < ' ' || c == 0x7f ||
		    at + 1 >= sizeof(url->nu_path))
			return false;
		url->nu_path[at++] = c;
	}
	url->nu_path[at] = '\0';
	return true;
}

/* ------------------------------------------------------------------ */
/* Neighbour discovery */

#define	ICMP6_RS	133
#define	ICMP6_RA	134
#define	ICMP6_NS	135
#define	ICMP6_NA	136

#define	NDOPT_SRC_LLADDR	1
#define	NDOPT_TGT_LLADDR	2
#define	NDOPT_PREFIX		3
#define	NDOPT_MTU		5

#define	IP6_MINMTU	1280

/*
 * Step through the options, from *offp on: the option's type, or -1 at
 * the end, or -2 when they are malformed (one without a length, which
 * would never end, or one that passes the packet's end).
 */
static int
nd_option(const uint8_t *pkt, size_t len, size_t *offp, const uint8_t **optp,
    size_t *optlenp)
{
	size_t off = *offp, optlen;

	if (off == len)
		return -1;
	if (len - off < 8)
		return -2;
	optlen = (size_t)pkt[off + 1] * 8;
	if (optlen == 0 || optlen > len - off)
		return -2;
	*optp = pkt + off;
	*optlenp = optlen;
	*offp = off + optlen;
	return pkt[off];
}

/*
 * A router advertisement, from its ICMPv6 header on.  That it came with
 * a hop limit of 255, from a link-local address and with the right
 * checksum is for the caller to see (RFC 4861, 6.1.2).
 */
bool
nb6_ra_parse(const void *pkt, size_t len, struct nb6_ra *ra)
{
	const uint8_t *p = pkt, *opt = NULL;
	struct nb6_prefix *np;
	size_t off, optlen = 0;
	int type;

	memset(ra, 0, sizeof(*ra));
	if (len < 16 || p[0] != ICMP6_RA || p[1] != 0)
		return false;
	ra->ra_managed = (p[5] & 0x80) != 0;
	ra->ra_other = (p[5] & 0x40) != 0;
	ra->ra_lifetime = get16(p + 6);

	off = 16;
	while ((type = nd_option(p, len, &off, &opt, &optlen)) >= 0) {
		switch (type) {
		case NDOPT_SRC_LLADDR:
			if (optlen != 8)
				break;
			memcpy(ra->ra_lladdr, opt + 2, NB6_LLADDRLEN);
			ra->ra_haslladdr = true;
			break;
		case NDOPT_MTU:
			if (optlen == 8 && get32(opt + 4) >= IP6_MINMTU)
				ra->ra_mtu = get32(opt + 4);
			break;
		case NDOPT_PREFIX:
			if (optlen != 32 || opt[2] > 128 ||
			    ra->ra_nprefix == NB6_RA_NPREFIX)
				break;
			np = &ra->ra_prefix[ra->ra_nprefix];
			memcpy(&np->np_prefix, opt + 16, 16);
			/* RFC 4861, 6.3.4: the link-local one is ignored. */
			if (opt[16] == 0xff ||
			    (opt[16] == 0xfe && (opt[17] & 0xc0) == 0x80))
				break;
			np->np_len = opt[2];
			np->np_onlink = (opt[3] & 0x80) != 0;
			np->np_auto = (opt[3] & 0x40) != 0;
			np->np_vltime = get32(opt + 4);
			np->np_pltime = get32(opt + 8);
			ra->ra_nprefix++;
			break;
		default:
			break;
		}
	}
	return type == -1;
}

/* A neighbour solicitation or advertisement; the same applies. */
bool
nb6_nd_parse(const void *pkt, size_t len, struct nb6_nd *nd)
{
	const uint8_t *p = pkt, *opt = NULL;
	size_t off, optlen = 0;
	int type, want;

	memset(nd, 0, sizeof(*nd));
	if (len < 24 || (p[0] != ICMP6_NS && p[0] != ICMP6_NA) || p[1] != 0)
		return false;
	nd->nd_type = p[0];
	if (p[0] == ICMP6_NA)
		nd->nd_flags = p[4];
	memcpy(&nd->nd_target, p + 8, 16);
	if (p[8] == 0xff)		/* no neighbour is a group */
		return false;

	want = p[0] == ICMP6_NS ? NDOPT_SRC_LLADDR : NDOPT_TGT_LLADDR;
	off = 24;
	while ((type = nd_option(p, len, &off, &opt, &optlen)) >= 0) {
		if (type != want || optlen != 8)
			continue;
		memcpy(nd->nd_lladdr, opt + 2, NB6_LLADDRLEN);
		nd->nd_haslladdr = true;
	}
	return type == -1;
}

/* These leave the checksum 0, for whoever adds the IPv6 header. */
size_t
nb6_rs_build(void *buf, size_t size, const uint8_t *lladdr)
{
	uint8_t *p = buf;
	size_t len = lladdr != NULL ? 16 : 8;

	if (size < len)
		return 0;
	memset(p, 0, len);
	p[0] = ICMP6_RS;
	if (lladdr != NULL) {
		p[8] = NDOPT_SRC_LLADDR;
		p[9] = 1;
		memcpy(p + 10, lladdr, NB6_LLADDRLEN);
	}
	return len;
}

static size_t
nd_build(uint8_t *p, size_t size, int type, const struct in6_addr *target,
    const uint8_t *lladdr, uint8_t flags)
{
	size_t len = lladdr != NULL ? 32 : 24;

	if (size < len)
		return 0;
	memset(p, 0, len);
	p[0] = (uint8_t)type;
	p[4] = flags;
	memcpy(p + 8, target, 16);
	if (lladdr != NULL) {
		p[24] = type == ICMP6_NS ? NDOPT_SRC_LLADDR : NDOPT_TGT_LLADDR;
		p[25] = 1;
		memcpy(p + 26, lladdr, NB6_LLADDRLEN);
	}
	return len;
}

/* Without lladdr: from the unspecified address, to detect duplicates. */
size_t
nb6_ns_build(void *buf, size_t size, const struct in6_addr *target,
    const uint8_t *lladdr)
{

	return nd_build(buf, size, ICMP6_NS, target, lladdr, 0);
}

size_t
nb6_na_build(void *buf, size_t size, const struct in6_addr *target,
    const uint8_t *lladdr, uint8_t flags)
{

	return nd_build(buf, size, ICMP6_NA, target, lladdr, flags);
}

/* The interface identifier from an Ethernet address (RFC 2464, 4). */
static void
eui64(const uint8_t *lladdr, uint8_t *id)
{

	id[0] = lladdr[0] ^ 0x02;
	id[1] = lladdr[1];
	id[2] = lladdr[2];
	id[3] = 0xff;
	id[4] = 0xfe;
	id[5] = lladdr[3];
	id[6] = lladdr[4];
	id[7] = lladdr[5];
}

void
nb6_linklocal(const uint8_t *lladdr, struct in6_addr *addr)
{
	uint8_t b[16] = { 0xfe, 0x80 };

	eui64(lladdr, b + 8);
	memcpy(addr, b, sizeof(b));
}

void
nb6_solicited_node(const struct in6_addr *addr, struct in6_addr *group)
{
	uint8_t b[16] = { [0] = 0xff, [1] = 0x02, [11] = 1, [12] = 0xff };

	memcpy(b + 13, (const uint8_t *)addr + 13, 3);
	memcpy(group, b, sizeof(b));
}

/* Whether the first plen bits of the two are the same. */
bool
nb6_prefix_match(const struct in6_addr *a, const struct in6_addr *b,
    u_int plen)
{
	const uint8_t *pa = (const uint8_t *)a, *pb = (const uint8_t *)b;
	u_int n = plen / 8;

	if (plen > 128 || memcmp(pa, pb, n) != 0)
		return false;
	return plen % 8 == 0 ||
	    ((pa[n] ^ pb[n]) & (0xff00 >> (plen % 8)) & 0xff) == 0;
}

/*
 * The checksum of an upper-layer packet with the pseudo header of RFC
 * 8200, 8.1, in network byte order as an integer read with ntohs();
 * over a packet that has its checksum the result is 0.
 */
uint16_t
nb6_cksum(const struct in6_addr *src, const struct in6_addr *dst,
    uint8_t proto, const void *pkt, size_t len)
{
	const uint8_t *p = pkt;
	uint32_t sum;
	size_t i;

	sum = (uint32_t)(len >> 16) + (uint32_t)(len & 0xffff) + proto;
	for (i = 0; i < 16; i += 2) {
		sum += get16((const uint8_t *)src + i);
		sum += get16((const uint8_t *)dst + i);
	}
	for (i = 0; i + 1 < len; i += 2) {
		sum += get16(p + i);
		if (sum >= 0x80000000U)
			sum = (sum & 0xffff) + (sum >> 16);
	}
	if (i < len)
		sum += (uint32_t)p[i] << 8;
	while (sum > 0xffff)
		sum = (sum & 0xffff) + (sum >> 16);
	return (uint16_t)~sum;
}

/* ------------------------------------------------------------------ */
/* DHCPv6 */

#define	OPT_CLIENTID	1
#define	OPT_SERVERID	2
#define	OPT_IA_NA	3
#define	OPT_IAADDR	5
#define	OPT_ORO		6
#define	OPT_PREFERENCE	7
#define	OPT_ELAPSED	8
#define	OPT_STATUS	13
#define	OPT_USER_CLASS	15
#define	OPT_BOOTFILE_URL 59
#define	OPT_BOOTFILE_PARAM 60

/* As nd_option(). */
static int
dhcp_option(const uint8_t *p, size_t len, size_t *offp, const uint8_t **optp,
    size_t *optlenp)
{
	size_t off = *offp, optlen;

	if (off == len)
		return -1;
	if (len - off < 4)
		return -2;
	optlen = get16(p + off + 2);
	if (optlen > len - off - 4)
		return -2;
	*optp = p + off + 4;
	*optlenp = optlen;
	*offp = off + 4 + optlen;
	return get16(p + off);
}

/*
 * The options in an address option or an identity association: false
 * when malformed, or when a status in them says that this one failed.
 */
static bool
dhcp_status_ok(const uint8_t *p, size_t len)
{
	const uint8_t *opt = NULL;
	size_t off = 0, optlen = 0;
	int code;

	while ((code = dhcp_option(p, len, &off, &opt, &optlen)) >= 0) {
		if (code == OPT_STATUS && (optlen < 2 || get16(opt) != 0))
			return false;
	}
	return code == -1;
}

/* An IA_NA: take the first address that can be used. */
static void
dhcp_ia(const uint8_t *p, size_t len, struct nb6_dhcp *dh)
{
	const uint8_t *opt = NULL;
	struct in6_addr addr;
	size_t off = 0, optlen = 0;
	uint32_t pltime, vltime;
	int code;

	if (dh->dh_hasaddr || len < 12 || !dhcp_status_ok(p + 12, len - 12))
		return;
	while ((code = dhcp_option(p + 12, len - 12, &off, &opt,
	    &optlen)) >= 0) {
		if (code != OPT_IAADDR || optlen < 24 ||
		    !dhcp_status_ok(opt + 24, optlen - 24))
			continue;
		memcpy(&addr, opt, 16);
		pltime = get32(opt + 16);
		vltime = get32(opt + 20);
		if (vltime == 0 || pltime > vltime || !nb6_unicast(&addr))
			continue;
		dh->dh_hasaddr = true;
		dh->dh_iaid = get32(p);
		dh->dh_addr = addr;
		dh->dh_pltime = pltime;
		dh->dh_vltime = vltime;
		return;
	}
}

/*
 * A message from a server.  One whose options do not fit it is refused
 * whole; of an option that may occur once, the first counts.
 */
bool
nb6_dhcp_parse(const void *pkt, size_t len, struct nb6_dhcp *dh)
{
	const uint8_t *p = pkt, *opt = NULL;
	size_t off, optlen = 0;
	bool status = false;
	int code;

	memset(dh, 0, sizeof(*dh));
	if (len < 4)
		return false;
	dh->dh_type = p[0];
	dh->dh_xid = get32(p) & 0xffffff;

	off = 4;
	while ((code = dhcp_option(p, len, &off, &opt, &optlen)) >= 0) {
		switch (code) {
		case OPT_CLIENTID:
			if (dh->dh_clientid == NULL && optlen > 2 &&
			    optlen <= NB6_DUIDLEN) {
				dh->dh_clientid = opt;
				dh->dh_clientidlen = optlen;
			}
			break;
		case OPT_SERVERID:
			if (dh->dh_serverid == NULL && optlen > 2 &&
			    optlen <= NB6_DUIDLEN) {
				dh->dh_serverid = opt;
				dh->dh_serveridlen = optlen;
			}
			break;
		case OPT_IA_NA:
			dhcp_ia(opt, optlen, dh);
			break;
		case OPT_PREFERENCE:
			if (optlen == 1)
				dh->dh_preference = opt[0];
			break;
		case OPT_STATUS:
			if (!status) {
				status = true;
				dh->dh_status = optlen < 2 ? 1 : get16(opt);
			}
			break;
		case OPT_BOOTFILE_URL:
			if (dh->dh_url == NULL && optlen > 0) {
				dh->dh_url = opt;
				dh->dh_urllen = optlen;
			}
			break;
		case OPT_BOOTFILE_PARAM:
			if (dh->dh_param == NULL && optlen > 0) {
				dh->dh_param = opt;
				dh->dh_paramlen = optlen;
			}
			break;
		default:
			break;
		}
	}
	return code == -1;
}

struct dhcp_out {
	uint8_t	*p;
	size_t	size;
	size_t	at;
	bool	full;
};

/* Append an option of len octets; where its contents go, or NULL. */
static uint8_t *
dhcp_put(struct dhcp_out *o, int code, size_t len)
{
	uint8_t *p;

	if (o->full || len > 0xffff || o->size - o->at < 4 ||
	    o->size - o->at - 4 < len) {
		o->full = true;
		return NULL;
	}
	p = o->p + o->at;
	put16(p, (uint32_t)code);
	put16(p + 2, (uint32_t)len);
	o->at += 4 + len;
	return p + 4;
}

/* A message to the servers; its length, or 0 when it does not fit. */
size_t
nb6_dhcp_build(void *buf, size_t size, const struct nb6_dhcp_req *dr)
{
	struct dhcp_out o = { .p = buf, .size = size, .at = 4 };
	size_t n;
	uint8_t *p;

	if (size < 4)
		return 0;
	put32(o.p, dr->dr_xid);
	o.p[0] = dr->dr_type;

	if (dr->dr_clientidlen != 0 &&
	    (p = dhcp_put(&o, OPT_CLIENTID, dr->dr_clientidlen)) != NULL)
		memcpy(p, dr->dr_clientid, dr->dr_clientidlen);
	if (dr->dr_serveridlen != 0 &&
	    (p = dhcp_put(&o, OPT_SERVERID, dr->dr_serveridlen)) != NULL)
		memcpy(p, dr->dr_serverid, dr->dr_serveridlen);
	if ((p = dhcp_put(&o, OPT_ELAPSED, 2)) != NULL)
		put16(p, dr->dr_elapsed);
	if ((p = dhcp_put(&o, OPT_ORO, 4)) != NULL) {
		put16(p, OPT_BOOTFILE_URL);
		put16(p + 2, OPT_BOOTFILE_PARAM);
	}
	if (dr->dr_userclass != NULL) {
		n = strlen(dr->dr_userclass);
		if ((p = dhcp_put(&o, OPT_USER_CLASS, 2 + n)) != NULL) {
			put16(p, (uint32_t)n);
			memcpy(p + 2, dr->dr_userclass, n);
		}
	}
	if (dr->dr_type != NB6_DHCP_INFOREQ) {
		n = dr->dr_addr != NULL ? 4 + 24 : 0;
		if ((p = dhcp_put(&o, OPT_IA_NA, 12 + n)) != NULL) {
			memset(p, 0, 12 + n);
			put32(p, dr->dr_iaid);
			if (dr->dr_addr != NULL) {
				put16(p + 12, OPT_IAADDR);
				put16(p + 14, 24);
				memcpy(p + 16, dr->dr_addr, 16);
			}
		}
	}
	return o.full ? 0 : o.at;
}

/* The identity of a client that keeps nothing: DUID-LL (11.4). */
size_t
nb6_duid_ll(uint8_t *duid, size_t size, const uint8_t *lladdr)
{

	if (size < 4 + NB6_LLADDRLEN)
		return 0;
	put16(duid, 3);
	put16(duid + 2, 1);		/* Ethernet */
	memcpy(duid + 4, lladdr, NB6_LLADDRLEN);
	return 4 + NB6_LLADDRLEN;
}

bool
nb6_dhcp_bootfile(const struct nb6_dhcp *dh, struct nb6_url *url)
{

	return dh->dh_url != NULL &&
	    nb6_url_parse((const char *)dh->dh_url, dh->dh_urllen, url);
}

/*
 * The root file system a server names: a parameter "root=nfs://...", or
 * a boot file URL that is of NFS (RFC 5970, 3.1: it takes the place of
 * DHCP's root path option).
 */
bool
nb6_dhcp_root(const struct nb6_dhcp *dh, struct nb6_url *url)
{
	const uint8_t *p = dh->dh_param;
	size_t len = p != NULL ? dh->dh_paramlen : 0, n;

	while (len >= 2) {
		n = get16(p);
		p += 2;
		len -= 2;
		if (n > len)
			break;
		if (prefixed((const char *)p, n, "root=") &&
		    nb6_url_parse((const char *)p + 5, n - 5, url) &&
		    url->nu_scheme == NB6_NFS && url->nu_path[0] != '\0')
			return true;
		p += n;
		len -= n;
	}
	return nb6_dhcp_bootfile(dh, url) && url->nu_scheme == NB6_NFS &&
	    url->nu_path[0] != '\0';
}

/* ------------------------------------------------------------------ */
/* rpcbind */

/*
 * The arguments of GETADDR (struct rpcb): program, version, and three
 * strings, the network identifier, an address and an owner, the last
 * two empty.  The server answers for the transport it was asked over.
 */
size_t
nb6_rpcb_args(void *buf, size_t size, uint32_t prog, uint32_t vers, bool tcp)
{
	uint8_t *p = buf;

	if (size < 24)
		return 0;
	put32(p, prog);
	put32(p + 4, vers);
	put32(p + 8, 4);
	memcpy(p + 12, tcp ? "tcp6" : "udp6", 4);
	put32(p + 16, 0);
	put32(p + 20, 0);
	return 24;
}

/*
 * The port from the reply, a string "address.high.low" (RFC 5665, 5.2.3.4);
 * an empty one says that the program is not registered.
 */
bool
nb6_rpcb_port(const void *reply, size_t len, uint16_t *portp)
{
	const uint8_t *p = reply;
	const char *s;
	uint32_t hi, lo;
	size_t n, i;

	if (len < 4)
		return false;
	n = get32(p);
	if (n == 0 || n > len - 4)
		return false;
	s = (const char *)p + 4;
	for (i = n; i > 0 && s[i - 1] != '.';)
		i--;
	if (i < 2 || i == n || decimal(s + i, n - i, 255, &lo) != n - i)
		return false;
	n = i - 1;
	for (i = n; i > 0 && s[i - 1] != '.';)
		i--;
	if (i == 0 || i == n || decimal(s + i, n - i, 255, &hi) != n - i)
		return false;
	if (hi == 0 && lo == 0)
		return false;
	*portp = (uint16_t)(hi << 8 | lo);
	return true;
}

/* ------------------------------------------------------------------ */
/* What is known of the network and the root */

void
nb6_info_init(struct nb6_info *ni)
{

	memset(ni, 0, sizeof(*ni));
	ni->nbi_magic = htonl(NB6_INFO_MAGIC);
	ni->nbi_size = htonl(sizeof(*ni));
}

/*
 * Take a loader's record, which may be shorter or longer than ours, and
 * drop what cannot be right in it.
 */
bool
nb6_info_load(struct nb6_info *ni, const void *rec, size_t len)
{
	uint32_t flags, size;

	nb6_info_init(ni);
	if (len < offsetof(struct nb6_info, nbi_path))
		return false;
	memcpy(ni, rec, len < sizeof(*ni) ? len : sizeof(*ni));
	size = ntohl(ni->nbi_size);
	if (ni->nbi_magic != htonl(NB6_INFO_MAGIC) ||
	    size < offsetof(struct nb6_info, nbi_path) || size > len) {
		nb6_info_init(ni);
		return false;
	}
	ni->nbi_size = htonl(sizeof(*ni));
	ni->nbi_path[sizeof(ni->nbi_path) - 1] = '\0';

	flags = ntohl(ni->nbi_flags);
	if (!nb6_unicast(&ni->nbi_addr) || ni->nbi_vltime == 0)
		flags &= ~(NB6_INFO_ADDR | NB6_INFO_DHCP);
	if (ni->nbi_plen == 0 || ni->nbi_plen > 128)
		flags &= ~NB6_INFO_PREFIX;
	if (!nb6_unicast(&ni->nbi_router))
		flags &= ~NB6_INFO_ROUTER;
	if (!nb6_unicast(&ni->nbi_server) || ni->nbi_path[0] == '\0')
		flags &= ~NB6_INFO_ROOT;
	if (ni->nbi_duidlen > NB6_DUIDLEN)
		ni->nbi_duidlen = 0;
	if (ntohl(ni->nbi_mtu) < IP6_MINMTU)
		ni->nbi_mtu = 0;
	ni->nbi_flags = htonl(flags);
	return true;
}

/* An address and the identity it was given to, from a server's reply. */
void
nb6_info_dhcp(struct nb6_info *ni, const struct nb6_dhcp *dh)
{

	if (dh->dh_clientid != NULL) {
		ni->nbi_duidlen = (uint8_t)dh->dh_clientidlen;
		memcpy(ni->nbi_duid, dh->dh_clientid, dh->dh_clientidlen);
	}
	if (dh->dh_hasaddr) {
		ni->nbi_addr = dh->dh_addr;
		ni->nbi_iaid = htonl(dh->dh_iaid);
		ni->nbi_vltime = htonl(dh->dh_vltime);
		ni->nbi_pltime = htonl(dh->dh_pltime);
		ni->nbi_flags |= htonl(NB6_INFO_ADDR | NB6_INFO_DHCP);
	}
}

/*
 * What a router says: itself, unless it does not want to be a default
 * router, the MTU, and which prefix is on the link: the one our address
 * is in, else the first.
 */
void
nb6_info_ra(struct nb6_info *ni, const struct nb6_ra *ra,
    const struct in6_addr *router)
{
	const struct nb6_prefix *np;
	bool ours, have = (ni->nbi_flags & htonl(NB6_INFO_PREFIX)) != 0;
	u_int i;

	if (ra->ra_lifetime != 0 &&
	    (ni->nbi_flags & htonl(NB6_INFO_ROUTER)) == 0) {
		ni->nbi_router = *router;
		ni->nbi_flags |= htonl(NB6_INFO_ROUTER);
	}
	if (ra->ra_mtu != 0)
		ni->nbi_mtu = htonl(ra->ra_mtu);
	for (i = 0; i < ra->ra_nprefix; i++) {
		np = &ra->ra_prefix[i];
		if (!np->np_onlink || np->np_len == 0 || np->np_vltime == 0)
			continue;
		ours = (ni->nbi_flags & htonl(NB6_INFO_ADDR)) != 0 &&
		    nb6_prefix_match(&ni->nbi_addr, &np->np_prefix, np->np_len);
		if (have && !ours)
			continue;
		ni->nbi_prefix = np->np_prefix;
		ni->nbi_plen = np->np_len;
		ni->nbi_flags |= htonl(NB6_INFO_PREFIX);
		have = true;
		if (ours)
			break;
	}
}

/* The number of leading bits that two addresses share. */
static u_int
common_bits(const struct in6_addr *a, const struct in6_addr *b)
{
	u_int i, n;
	uint8_t x;

	for (i = 0; i < 16; i++) {
		x = a->s6_addr[i] ^ b->s6_addr[i];
		if (x != 0) {
			for (n = 0; (x & 0x80) == 0; n++)
				x = (uint8_t)(x << 1);
			return i * 8 + n;
		}
	}
	return 128;
}

/*
 * An address of our own making, where a router allows it (RFC 4862).
 * Of several prefixes take the one nearest to the server, if that is
 * known: a server with a unique local address may well serve only such
 * addresses, and the network may not carry others to it.  As the kinds
 * of address differ in their first bits, this also puts like to like
 * (RFC 6724, rules 6 and 8).
 */
bool
nb6_info_auto(struct nb6_info *ni, const struct nb6_ra *ra,
    const uint8_t *lladdr, const struct in6_addr *server)
{
	const struct nb6_prefix *np;
	struct in6_addr addr;
	u_int bits, best = 0, i;
	bool found = false;

	for (i = 0; i < ra->ra_nprefix; i++) {
		np = &ra->ra_prefix[i];
		if (!np->np_auto || np->np_len != 64 || np->np_pltime == 0 ||
		    np->np_pltime > np->np_vltime)
			continue;
		addr = np->np_prefix;
		eui64(lladdr, &addr.s6_addr[8]);
		if (!nb6_unicast(&addr))
			continue;
		bits = server != NULL ? common_bits(&addr, server) : 0;
		if (found && bits <= best)
			continue;
		found = true;
		best = bits;
		ni->nbi_addr = addr;
		ni->nbi_vltime = htonl(np->np_vltime);
		ni->nbi_pltime = htonl(np->np_pltime);
		ni->nbi_flags &= htonl(~(uint32_t)NB6_INFO_DHCP);
		ni->nbi_flags |= htonl(NB6_INFO_ADDR);
	}
	return found;
}

void
nb6_info_root(struct nb6_info *ni, const struct nb6_url *url)
{

	ni->nbi_server = url->nu_host;
	ni->nbi_port = htons(url->nu_port);
	memcpy(ni->nbi_path, url->nu_path, sizeof(ni->nbi_path));
	ni->nbi_flags |= htonl(NB6_INFO_ROOT);
}
