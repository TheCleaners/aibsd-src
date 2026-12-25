/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The steps through the options of a neighbour discovery packet and of
 * a DHCPv6 message (nd_option and dhcp_option in
 * sys/netinet6/netboot6.c, copied here), and the parser of an address
 * in a URL (nb6_addr_parse), over any octets of any length up to the
 * bound.  Boot loaders and the kernel run these on what anybody on the
 * link may send.
 *
 *   inside	an option lies within the packet;
 *   progress	each step ends beyond the one before, so the walk ends;
 *   group	the address parser stores within the address.
 *
 * Variant NO_ND_ZERO breaks: progress
 *	an option of length 0 is taken.
 * Variant NO_ND_END breaks: inside
 *	an ND option's length is not held against the packet's end.
 * Variant NO_DHCP_END breaks: inside
 *	nor a DHCPv6 option's.
 * Variant NO_FULL breaks: group
 *	a ninth group is not refused.
 */

typedef unsigned char uint8_t;
typedef unsigned int uint32_t;
typedef __SIZE_TYPE__ size_t;
typedef _Bool bool;
#define	true	1
#define	false	0
#define	NULL	((void *)0)

#define	PKTLEN	40
#define	TEXTLEN	20

size_t	nondet_size(void);

static uint8_t pkt[PKTLEN];	/* filled with any values by main() */
static char text[TEXTLEN];

static uint32_t
get16(const uint8_t *p)
{

	return (uint32_t)(p[0] << 8 | p[1]);
}

static int
nd_option(const uint8_t *p, size_t len, size_t *offp, const uint8_t **optp,
    size_t *optlenp)
{
	size_t off = *offp, optlen;

	if (off == len)
		return -1;
	if (len - off < 8)
		return -2;
	optlen = (size_t)p[off + 1] * 8;
#ifndef NO_ND_ZERO
	if (optlen == 0)
		return -2;
#endif
#ifndef NO_ND_END
	if (optlen > len - off)
		return -2;
#endif
	*optp = p + off;
	*optlenp = optlen;
	*offp = off + optlen;
	return p[off];
}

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
#ifndef NO_DHCP_END
	if (optlen > len - off - 4)
		return -2;
#endif
	*optp = p + off + 4;
	*optlenp = optlen;
	*offp = off + 4 + optlen;
	return (int)get16(p + off);
}

static void
walk(bool nd)
{
	const uint8_t *opt = NULL;
	size_t len, off, prev, optlen = 0;
	int i, type;

	len = nondet_size();
	off = nondet_size();
	__CPROVER_assume(len <= PKTLEN && off <= len);
	for (i = 0; i < PKTLEN / 4 + 1; i++) {
		prev = off;
		type = nd ? nd_option(pkt, len, &off, &opt, &optlen) :
		    dhcp_option(pkt, len, &off, &opt, &optlen);
		if (type < 0)
			return;
		__CPROVER_assert(off > prev, "progress");
		__CPROVER_assert(off <= len &&
		    (size_t)(opt - pkt) + optlen <= len, "inside");
		if (off <= prev || off > len)
			return;
	}
	__CPROVER_assert(false, "progress");
}

static int
hexdigit(char c)
{

	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	return -1;
}

/* The groups only: the dotted quad has its own check of the room. */
static void
addr_parse(const char *s, size_t len)
{
	size_t i = 0, j, n, at = 0, gap = 17;

	if (len >= 2 && s[0] == ':' && s[1] == ':') {
		gap = 0;
		i = 2;
	}
	/* "while (i < len)", with a bound for the checker: i grows by 1 */
	for (j = 0; j < TEXTLEN && i < len; j++) {
		for (n = 0; n < 4 && i + n < len && hexdigit(s[i + n]) >= 0;)
			n++;
		if (n == 0)
			return;
#ifndef NO_FULL
		if (at + 2 > 16)
			return;
#endif
		__CPROVER_assert(at + 2 <= 16, "group");
		at += 2;
		i += n;
		if (i == len)
			break;
		if (s[i++] != ':' || i == len)
			return;
		if (s[i] == ':') {
			if (gap <= 16)
				return;
			gap = at;
			i++;
		}
	}
	if (gap <= 16) {
		if (at + 2 > 16)
			return;
		__CPROVER_assert(gap <= at && at <= 16, "group");
	}
}

int
main(void)
{
	size_t len;

	__CPROVER_havoc_object(pkt);
	__CPROVER_havoc_object(text);
	walk(true);
	walk(false);
	len = nondet_size();
	__CPROVER_assume(len <= TEXTLEN);
	addr_parse(text, len);
	return 0;
}
