/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * As much of IPv6 as a boot loader needs: UDP datagrams to and from one
 * server, neighbour discovery on the way there, and finding out from
 * the network what the firmware did not tell.  The packets of the
 * latter are read by netboot6.c.
 *
 * There is one interface, and at most two addresses on it: a link-local
 * one and the one in net6_info.
 */

#include <sys/param.h>
#include <sys/socket.h>

#ifdef _STANDALONE
#include <lib/libkern/libkern.h>
#else
#include <string.h>
#endif

#include <net/if.h>
#include <net/if_ether.h>

#include <netinet/in.h>
#include <netinet/in_systm.h>
#include <netinet/ip6.h>
#include <netinet/icmp6.h>
#include <netinet/udp.h>

#include "stand.h"
#include "net.h"
#include "netif.h"
#include "net6.h"

struct nb6_info net6_info;
struct nb6_url net6_file;
struct nb6_url net6_kroot;
bool net6_active;

static struct in6_addr net6_ll;		/* our link-local address */

static const struct in6_addr allnodes = IN6ADDR_LINKLOCAL_ALLNODES_INIT;
static const struct in6_addr allrouters = IN6ADDR_LINKLOCAL_ALLROUTERS_INIT;
static const struct in6_addr alldhcp = {{{	/* ff02::1:2 */
	0xff, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 2 }}};
static const struct in6_addr allmld = {{{	/* ff02::16 */
	0xff, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x16 }}};

/* The neighbours: a server, a router, perhaps another server. */
#define	ND_NUM	4
static struct nd_entry {
	struct in6_addr	addr;
	u_char		ea[ETHER_ADDR_LEN];
	bool		valid;
} nd_cache[ND_NUM];
static u_int nd_next;
static struct nd_entry *nd_pending;	/* being asked for */

/* Of the configuration by net6_config(). */
static enum { C6_IDLE, C6_INFO, C6_SOLICIT, C6_REQUEST } c6_state;
static bool c6_ra;			/* a router answered */
static struct nb6_ra c6_lastra;
static uint8_t c6_duid[NB6_DUIDLEN], c6_serverid[NB6_DUIDLEN];
static size_t c6_duidlen, c6_serveridlen;
static uint32_t c6_xid, c6_iaid;
static satime_t c6_start;
static bool c6_auto;			/* the address is of our own making */
static u_char c6_ea[ETHER_ADDR_LEN];

static bool
net6_flag(uint32_t flag)
{

	return (net6_info.nbi_flags & htonl(flag)) != 0;
}

/* Which of our addresses to use towards dst. */
static struct in6_addr
nd_source(const struct in6_addr *dst)
{

	if (IN6_IS_ADDR_MULTICAST(dst) || IN6_IS_ADDR_LINKLOCAL(dst) ||
	    !net6_flag(NB6_INFO_ADDR))
		return net6_ll;
	return net6_info.nbi_addr;
}

static bool
nd_ours(const struct in6_addr *addr)
{

	return IN6_ARE_ADDR_EQUAL(addr, &net6_ll) ||
	    (net6_flag(NB6_INFO_ADDR) &&
	    IN6_ARE_ADDR_EQUAL(addr, &net6_info.nbi_addr));
}

/*
 * Send a packet of len octets, before which there is room for the IPv6
 * and Ethernet headers, on this link.
 */
static ssize_t
ip6_put(struct iodesc *d, void *pkt, size_t len, uint8_t proto, uint8_t hlim,
    const struct in6_addr *src, const struct in6_addr *dst, u_char *ea)
{
	struct ip6_hdr *ip6 = (struct ip6_hdr *)pkt - 1;
	u_char group[ETHER_ADDR_LEN];
	ssize_t cc;

	memset(ip6, 0, sizeof(*ip6));
	ip6->ip6_vfc = IPV6_VERSION;
	ip6->ip6_plen = htons(len);
	ip6->ip6_nxt = proto;
	ip6->ip6_hlim = hlim;
	ip6->ip6_src = *src;
	ip6->ip6_dst = *dst;
	if (ea == NULL) {
		group[0] = group[1] = 0x33;
		memcpy(group + 2, &dst->s6_addr[12], 4);
		ea = group;
	}
	cc = sendether(d, ip6, sizeof(*ip6) + len, ea, ETHERTYPE_IPV6);
	if (cc == -1 || (size_t)cc != sizeof(*ip6) + len)
		return -1;
	return len;
}

/* A neighbour discovery packet, built by netboot6.c. */
struct nd_buf {
	u_char	header[2 + ETHERNET_HEADER_SIZE + IP6_HEADER_SIZE];
	uint8_t	pkt[NB6_ND_MAXLEN];
} __aligned(4);

static ssize_t
nd_put(struct iodesc *d, struct nd_buf *b, size_t len,
    const struct in6_addr *src, const struct in6_addr *dst, u_char *ea)
{
	uint16_t sum;

	if (len == 0)
		return -1;
	sum = nb6_cksum(src, dst, IPPROTO_ICMPV6, b->pkt, len);
	b->pkt[2] = sum >> 8;
	b->pkt[3] = sum & 0xff;
	return ip6_put(d, b->pkt, len, IPPROTO_ICMPV6, 255, src, dst, ea);
}

/*
 * Say which groups we listen to (MLDv2, RFC 3810): without it a switch
 * that looks at such reports does not pass on the solicitations for our
 * addresses, and nobody finds us.
 */
static void
mld_report(struct iodesc *d, const struct in6_addr *groups, u_int n)
{
	static const uint8_t alert[8] = {	/* hop-by-hop options */
		IPPROTO_ICMPV6, 0, 5, 2, 0, 0, 1, 0
	};
	struct {
		u_char	header[2 + ETHERNET_HEADER_SIZE + IP6_HEADER_SIZE];
		uint8_t	pkt[8 + 8 + 2 * 20];
	} __aligned(4) b;
	uint8_t *p = b.pkt + 8;
	uint16_t sum;
	size_t len = 8 + n * 20;
	u_int i;

	memset(&b, 0, sizeof(b));
	memcpy(b.pkt, alert, sizeof(alert));
	p[0] = MLDV2_LISTENER_REPORT;
	p[7] = n;
	for (i = 0; i < n; i++) {
		p[8 + i * 20] = 4;		/* to exclude {}: all */
		memcpy(p + 8 + i * 20 + 4, &groups[i], 16);
	}
	sum = nb6_cksum(&net6_ll, &allmld, IPPROTO_ICMPV6, p, len);
	p[2] = sum >> 8;
	p[3] = sum & 0xff;
	(void)ip6_put(d, b.pkt, 8 + len, IPPROTO_HOPOPTS, 1, &net6_ll,
	    &allmld, NULL);
}

/* Listen to the groups of our addresses. */
static int
net6_join(struct iodesc *d)
{
	struct netif *nif = d->io_netif;
	struct in6_addr groups[2];
	u_char ea[3][ETHER_ADDR_LEN];
	u_int i, n = 0;

	nb6_solicited_node(&net6_ll, &groups[n++]);
	if (net6_flag(NB6_INFO_ADDR)) {
		nb6_solicited_node(&net6_info.nbi_addr, &groups[n]);
		if (!IN6_ARE_ADDR_EQUAL(&groups[0], &groups[n]))
			n++;
	}
	if (nif->nif_driver->netif_multicast != NULL) {
		for (i = 0; i <= n; i++) {
			ea[i][0] = ea[i][1] = 0x33;
			memcpy(&ea[i][2],
			    &(i < n ? &groups[i] : &allnodes)->s6_addr[12], 4);
		}
		if ((*nif->nif_driver->netif_multicast)(d,
		    (const u_char (*)[ETHER_ADDR_LEN])ea, n + 1) != 0)
			return -1;
	}
	mld_report(d, groups, n);
	return 0;
}

static void
nd_enter(struct nd_entry *e, const uint8_t *lladdr)
{

	MACPY(lladdr, e->ea);
	e->valid = true;
}

/* Neighbour discovery's packets, whatever we are waiting for. */
static void
nd_input(struct iodesc *d, const struct ip6_hdr *ip6, const uint8_t *pkt,
    size_t len)
{
	struct in6_addr src = ip6->ip6_src, dst;
	struct nb6_nd nd;
	struct nd_buf b;
	u_char ea[ETHER_ADDR_LEN];
	size_t n;

	if (ip6->ip6_hlim != 255 || len < sizeof(struct icmp6_hdr) ||
	    nb6_cksum(&src, &ip6->ip6_dst, IPPROTO_ICMPV6, pkt, len) != 0)
		return;

	switch (pkt[0]) {
	case ND_NEIGHBOR_SOLICIT:
		if (!nb6_nd_parse(pkt, len, &nd) || !nd_ours(&nd.nd_target))
			return;
		if (IN6_IS_ADDR_UNSPECIFIED(&src)) {
			/* Somebody wants this address: it is taken. */
			dst = allnodes;
			n = nb6_na_build(b.pkt, sizeof(b.pkt), &nd.nd_target,
			    d->myea, NB6_NA_OVERRIDE);
			(void)nd_put(d, &b, n, &nd.nd_target, &dst, NULL);
			return;
		}
		if (nd.nd_haslladdr)
			MACPY(nd.nd_lladdr, ea);
		else
			MACPY(((const struct ether_header *)
			    (const void *)ip6 - 1)->ether_shost, ea);
		dst = src;
		n = nb6_na_build(b.pkt, sizeof(b.pkt), &nd.nd_target, d->myea,
		    NB6_NA_SOLICITED | NB6_NA_OVERRIDE);
		(void)nd_put(d, &b, n, &nd.nd_target, &dst, ea);
		return;

	case ND_NEIGHBOR_ADVERT:
		if (nd_pending == NULL || !nb6_nd_parse(pkt, len, &nd) ||
		    !nd.nd_haslladdr ||
		    !IN6_ARE_ADDR_EQUAL(&nd.nd_target, &nd_pending->addr))
			return;
		nd_enter(nd_pending, nd.nd_lladdr);
		return;

	case ND_ROUTER_ADVERT:
		if (c6_ra || !IN6_IS_ADDR_LINKLOCAL(&src) ||
		    !nb6_ra_parse(pkt, len, &c6_lastra))
			return;
		c6_ra = true;
		nb6_info_ra(&net6_info, &c6_lastra, &src);
		return;
	}
}

/*
 * Receive a UDP datagram, from its UDP header on, from d->destip if
 * that is one host; see to neighbour discovery on the way.  Returns its
 * length, or -1 if what came is anything else.
 */
ssize_t
readip6(struct iodesc *d, void *pkt, size_t len, saseconds_t tleft)
{
	struct ip6_hdr *ip6 = IPFRAME_PKT;
	const struct ip6_frag *fr;
	const struct udphdr *uh;
	const uint8_t *p = (const uint8_t *)(ip6 + 1);
	struct netaddr src;
	struct in6_addr dst;
	size_t plen;
	ssize_t n;
	u_int16_t etype, off;

	n = readether(d, ip6, IPFRAME_LEN, tleft, &etype);
	if (n == -1 || (size_t)n < sizeof(*ip6) || etype != ETHERTYPE_IPV6 ||
	    (ip6->ip6_vfc & IPV6_VERSION_MASK) != IPV6_VERSION)
		return -1;
	plen = ntohs(ip6->ip6_plen);
	if (plen > (size_t)n - sizeof(*ip6))
		return -1;

	if (ip6->ip6_nxt == IPPROTO_ICMPV6) {
		nd_input(d, ip6, p, plen);
		return -1;
	}

	/* Configuration is by multicast, but the answers are to us. */
	if (!nd_ours(&ip6->ip6_dst) || !nb6_unicast(&ip6->ip6_src))
		return -1;
	if (!IN6_IS_ADDR_MULTICAST(&d->destip.na_in6) &&
	    !IN6_ARE_ADDR_EQUAL(&d->destip.na_in6, &ip6->ip6_src))
		return -1;
	src.na_family = AF_INET6;
	src.na_in6 = ip6->ip6_src;
	dst = ip6->ip6_dst;

	if (ip6->ip6_nxt == IPPROTO_UDP) {
		if (plen > len)
			return -1;
		memcpy(pkt, p, plen);
		n = plen;
	} else if (ip6->ip6_nxt == IPPROTO_FRAGMENT && plen > sizeof(*fr)) {
		fr = (const struct ip6_frag *)(const void *)p;
		if (fr->ip6f_nxt != IPPROTO_UDP)
			return -1;
		off = ntohs(fr->ip6f_offlg);
		n = ip_reass(pkt, len, &src, fr->ip6f_ident, off & 0xfff8,
		    off & 1, fr + 1, plen - sizeof(*fr));
		if (n == -1)
			return -1;
	} else
		return -1;

	/* The checksum is not optional (RFC 8200, 8.1). */
	uh = pkt;
	if ((size_t)n < sizeof(*uh) || uh->uh_sum == 0 ||
	    ntohs(uh->uh_ulen) != n ||
	    nb6_cksum(&src.na_in6, &dst, IPPROTO_UDP, pkt, n) != 0)
		return -1;
	return n;
}

static ssize_t
nd_sendns(struct iodesc *d, void *arg, size_t len)
{
	struct nd_entry *e = arg;
	struct in6_addr src = nd_source(&e->addr), group;
	struct nd_buf b;

	nb6_solicited_node(&e->addr, &group);
	if (nd_put(d, &b, nb6_ns_build(b.pkt, sizeof(b.pkt), &e->addr,
	    d->myea), &src, &group, NULL) == -1)
		return -1;
	return len;
}

static ssize_t
nd_recvna(struct iodesc *d, void *pkt, size_t len, saseconds_t tleft)
{

	(void)readip6(d, pkt, len, tleft);
	errno = 0;
	return nd_pending->valid ? 0 : -1;
}

/* The Ethernet address of a neighbour, or NULL if there is no answer. */
static u_char *
nd_resolve(struct iodesc *d, const struct in6_addr *addr)
{
	struct nd_entry *e;
	uint8_t scrap[8];
	ssize_t cc;

	for (e = nd_cache; e < &nd_cache[ND_NUM]; e++) {
		if (e->valid && IN6_ARE_ADDR_EQUAL(&e->addr, addr))
			return e->ea;
	}
	e = &nd_cache[nd_next++ % ND_NUM];
	e->valid = false;
	e->addr = *addr;

	nd_pending = e;
	net_settimeout(3000);
	cc = sendrecv(d, nd_sendns, e, 0, nd_recvna, scrap, sizeof(scrap));
	net_settimeout(0);
	nd_pending = NULL;
	if (cc == -1) {
		errno = EHOSTUNREACH;
		return NULL;
	}
	return e->ea;
}

/*
 * Send a UDP datagram to d->destip.  A destination not known to be on
 * the link goes to the router; without one it is tried on the link, for
 * no router may be there to say what is.
 */
ssize_t
sendip6(struct iodesc *d, void *pkt, size_t len, u_int8_t proto)
{
	struct in6_addr dst = d->destip.na_in6, src = nd_source(&dst), hop;
	struct udphdr *uh = pkt;
	uint16_t sum;
	u_char *ea = NULL;

	uh->uh_sum = 0;
	sum = nb6_cksum(&src, &dst, proto, pkt, len);
	uh->uh_sum = htons(sum == 0 ? 0xffff : sum);

	if (!IN6_IS_ADDR_MULTICAST(&dst)) {
		hop = dst;
		if (!IN6_IS_ADDR_LINKLOCAL(&dst) &&
		    net6_flag(NB6_INFO_ROUTER) &&
		    !(net6_flag(NB6_INFO_PREFIX) &&
		    nb6_prefix_match(&dst, &net6_info.nbi_prefix,
		    net6_info.nbi_plen)))
			hop = net6_info.nbi_router;
		ea = nd_resolve(d, &hop);
		if (ea == NULL)
			return -1;
	}
	return ip6_put(d, pkt, len, proto, 64, &src, &dst, ea);
}

/* ---- Configuration ---- */

struct c6_buf {
	u_char	header[2 + UDP_TOTAL_HEADER_SIZE];
	uint8_t	pkt[1500];
} __aligned(4);

/* Ask for all that is still missing, routers and servers together. */
static ssize_t
c6_send(struct iodesc *d, void *arg, size_t len)
{
	struct nb6_dhcp_req dr;
	struct c6_buf *b = arg;
	struct nd_buf rs;
	char class[64];
	satime_t t;
	ssize_t cc = -1;
	size_t n;

	if (!c6_ra)
		cc = nd_put(d, &rs, nb6_rs_build(rs.pkt, sizeof(rs.pkt),
		    d->myea), &net6_ll, &allrouters, NULL);
	if (c6_state != C6_IDLE) {
		snprintf(class, sizeof(class), "NetBSD:%s:libsa", MACHINE);
		memset(&dr, 0, sizeof(dr));
		dr.dr_type = c6_state == C6_INFO ? NB6_DHCP_INFOREQ :
		    c6_state == C6_SOLICIT ? NB6_DHCP_SOLICIT :
		    NB6_DHCP_REQUEST;
		dr.dr_xid = c6_xid;
		t = getsecs() - c6_start;
		dr.dr_elapsed = MIN(t, 600) * 100;
		dr.dr_clientid = c6_duid;
		dr.dr_clientidlen = c6_duidlen;
		if (c6_state == C6_REQUEST) {
			dr.dr_serverid = c6_serverid;
			dr.dr_serveridlen = c6_serveridlen;
			dr.dr_addr = &net6_info.nbi_addr;
		}
		dr.dr_iaid = c6_iaid;
		dr.dr_userclass = class;
		n = nb6_dhcp_build(b->pkt, NB6_DHCP_MAXLEN, &dr);
		if (n != 0)
			cc = sendudp(d, b->pkt, n);
	}
	return cc == -1 ? -1 : (ssize_t)len;
}

/* 0 once the question of the state has its answer. */
static ssize_t
c6_recv(struct iodesc *d, void *arg, size_t len, saseconds_t tleft)
{
	struct c6_buf *b = arg;
	struct nb6_dhcp dh;
	struct nb6_url url;
	ssize_t n;

	n = readudp(d, b->pkt, sizeof(b->pkt), tleft);
	errno = 0;
	if (c6_state == C6_IDLE)
		return c6_ra ? 0 : -1;
	if (n <= 0 || !nb6_dhcp_parse(b->pkt, n, &dh) ||
	    dh.dh_xid != c6_xid || dh.dh_serverid == NULL ||
	    dh.dh_clientidlen != c6_duidlen ||
	    memcmp(dh.dh_clientid, c6_duid, c6_duidlen) != 0)
		return -1;

	if (c6_state == C6_SOLICIT) {
		if (dh.dh_type != NB6_DHCP_ADVERTISE || dh.dh_status != 0 ||
		    !dh.dh_hasaddr)
			return -1;
		/* The address is only wanted yet: no flag. */
		net6_info.nbi_addr = dh.dh_addr;
		c6_serveridlen = dh.dh_serveridlen;
		memcpy(c6_serverid, dh.dh_serverid, c6_serveridlen);
		return 0;
	}
	if (dh.dh_type != NB6_DHCP_REPLY)
		return -1;
	if (c6_state == C6_REQUEST) {
		if (dh.dh_status != 0 || !dh.dh_hasaddr ||
		    dh.dh_serveridlen != c6_serveridlen ||
		    memcmp(dh.dh_serverid, c6_serverid, c6_serveridlen) != 0)
			return -1;
		nb6_info_dhcp(&net6_info, &dh);
	}
	if (dh.dh_status == 0) {
		if (nb6_dhcp_root(&dh, &url))
			nb6_info_root(&net6_info, &url);
		else if (nb6_dhcp_bootfile(&dh, &url) &&
		    url.nu_scheme == NB6_TFTP)
			net6_file = url;
	}
	return 0;
}

static int
c6_ask(struct iodesc *d, int state, u_int msec)
{
	static struct c6_buf b;		/* large for some stacks */
	ssize_t cc;

	c6_state = state;
	c6_xid = (c6_xid + 1) & 0xffffff;
	d->destip.na_family = AF_INET6;
	d->destip.na_in6 = alldhcp;
	d->destport = htons(NB6_DHCP_SERVER_PORT);
	d->myport = htons(NB6_DHCP_CLIENT_PORT);
	net_settimeout(msec);
	cc = sendrecv(d, c6_send, &b, 0, c6_recv, &b, 0);
	net_settimeout(0);
	c6_state = C6_IDLE;
	return cc == -1 ? -1 : 0;
}

/* Make an address, one that suits the server if we know it. */
static bool
c6_autoconf(struct nb6_info *ni, const u_char *ea,
    const struct in6_addr *server)
{

	if (!nb6_info_auto(ni, &c6_lastra, ea, server))
		return false;
	nb6_info_ra(ni, &c6_lastra, &ni->nbi_router);
	return true;
}

/*
 * Ask the network for what we do not know: a root, and an address if
 * the firmware has given none.  Returns when that is answered, or after
 * about 3 seconds of silence; an answer may say that there is no root.
 * Nothing is decided here: IPv4 may still be used.  An address is used
 * without looking for a duplicate; the kernel, which keeps it, looks.
 */
int
net6_config(int sock)
{
	struct iodesc *d;
	int error;

	if ((d = socktodesc(sock)) == NULL)
		return -1;
	if (net6_info.nbi_magic == 0)
		nb6_info_init(&net6_info);
	nb6_linklocal(d->myea, &net6_ll);
	if (net6_join(d) != 0) {
		printf("net: no IPv6 multicast\n");
		return -1;
	}
	c6_start = getsecs();
	c6_ra = false;
	c6_xid = ((uint32_t)c6_start * 2654435761U ^
	    (d->myea[4] << 8 | d->myea[5])) & 0xffffff;
	c6_duidlen = net6_info.nbi_duidlen;
	if (c6_duidlen != 0)
		memcpy(c6_duid, net6_info.nbi_duid, c6_duidlen);
	else
		c6_duidlen = nb6_duid_ll(c6_duid, sizeof(c6_duid), d->myea);
	memcpy(&c6_iaid, d->myea + 2, sizeof(c6_iaid));

	if (net6_flag(NB6_INFO_ADDR))
		return c6_ask(d, C6_INFO, 3000);

	/* The firmware has no address: the routers say how to get one. */
	(void)c6_ask(d, C6_IDLE, 3000);
	if (c6_ra && !c6_lastra.ra_managed &&
	    c6_autoconf(&net6_info, d->myea, NULL)) {
		c6_auto = true;
		memcpy(c6_ea, d->myea, sizeof(c6_ea));
		/*
		 * That the router knows of no DHCPv6 server does not
		 * mean that there is none for us.
		 */
		error = c6_ask(d, C6_INFO, 3000);
		if (net6_flag(NB6_INFO_ROOT))
			(void)c6_autoconf(&net6_info, c6_ea,
			    &net6_info.nbi_server);
		else if (net6_file.nu_scheme == NB6_TFTP)
			(void)c6_autoconf(&net6_info, c6_ea,
			    &net6_file.nu_host);
		if (net6_join(d) != 0)
			return -1;
		return error;
	}
	if (c6_ask(d, C6_SOLICIT, 3000) != 0 ||
	    c6_ask(d, C6_REQUEST, 3000) != 0)
		return -1;
	/* Again, for the prefix that this address is in. */
	nb6_info_ra(&net6_info, &c6_lastra, &net6_info.nbi_router);
	return net6_join(d);
}

/*
 * Use IPv6 from here on; again after the interface was closed.  The
 * way to a server beyond the link needs a router, which may be slow to
 * answer (it need not do so more often than every 3 seconds): only now
 * is it worth waiting for.
 */
int
net6_activate(int sock)
{
	const struct in6_addr *server;
	struct iodesc *d;

	if ((d = socktodesc(sock)) == NULL || !net6_flag(NB6_INFO_ADDR))
		return -1;
	server = net6_flag(NB6_INFO_ROOT) ? &net6_info.nbi_server :
	    &net6_file.nu_host;
	if (!nb6_unicast(server))
		return -1;
	if (net6_join(d) != 0)
		return -1;
	if (!c6_ra && !net6_active && !IN6_IS_ADDR_LINKLOCAL(server) &&
	    c6_ask(d, C6_IDLE, 4000) != 0)
		printf("net: no IPv6 router\n");
	d->myip.na_family = AF_INET6;
	d->myip.na_in6 = net6_info.nbi_addr;
	net6_active = true;
	return 0;
}

/* "root nfs://[address]/path", or false for anything else. */
bool
net6_setroot(const char *arg)
{
	struct nb6_url url;

	if (!nb6_url_parse(arg, strlen(arg), &url) ||
	    url.nu_scheme != NB6_NFS || url.nu_path[0] == '\0')
		return false;
	net6_kroot = url;
	return true;
}

/*
 * What to tell the kernel, if anything: a kernel loaded over IPv4 has
 * to find its own way, as ever, unless the user said something else.
 */
bool
net6_record(struct nb6_info *ni)
{

	if (net6_active)
		*ni = net6_info;
	else
		nb6_info_init(ni);
	if (net6_kroot.nu_scheme == NB6_NFS) {
		nb6_info_root(ni, &net6_kroot);
		if (net6_active && c6_auto)
			(void)c6_autoconf(ni, c6_ea, &net6_kroot.nu_host);
	}
	return net6_active || net6_kroot.nu_scheme == NB6_NFS;
}

void
net6_show(void)
{
	char buf[NB6_ADDRSTRLEN];

	nb6_addr_format(buf, sizeof(buf), &net6_info.nbi_addr);
	printf("net: address %s", buf);
	if (net6_flag(NB6_INFO_PREFIX))
		printf(", prefix length %u", net6_info.nbi_plen);
	if (net6_flag(NB6_INFO_ROUTER)) {
		nb6_addr_format(buf, sizeof(buf), &net6_info.nbi_router);
		printf(", router %s", buf);
	}
	if (net6_flag(NB6_INFO_ROOT)) {
		nb6_addr_format(buf, sizeof(buf), &net6_info.nbi_server);
		printf("\nnet: root nfs://[%s]%s\n", buf, net6_info.nbi_path);
	} else {
		nb6_addr_format(buf, sizeof(buf), &net6_file.nu_host);
		printf("\nnet: files from tftp://[%s]\n", buf);
	}
}
