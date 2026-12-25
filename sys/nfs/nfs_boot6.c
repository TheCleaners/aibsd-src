/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A root on NFS over IPv6.
 *
 * What is needed is an address, a way to the server, and the root: the
 * server's address and a path on it.  They come from, in this order:
 *
 *  - the boot loader, which leaves a record (struct nb6_info) of what it
 *    learnt as the property "netboot6" of the interface it used;
 *  - the kernel's configuration (NFS_BOOTSTATIC_ROOT6 and the others);
 *  - a boot argument "root=nfs://[address]/path", for the root alone;
 *  - the network: router advertisements, and DHCPv6 for an address, if
 *    the router says so or none answers, and for the root.
 *
 * DHCPv6 has no option for a root path.  We take it from the URL of the
 * boot file (RFC 5970) if that is nfs://[address]/path, or else from a
 * parameter "root=nfs://[address]/path" next to it.  A server that sends
 * another file to the firmware tells us apart by the user class.
 *
 * The kernel configures no more than the root needs, and nothing here
 * expires: the root would go with the address.  Userland takes over
 * later, for which this leaves things as dhcpcd(8) would make them: an
 * address of our own making has the length of its prefix, one from
 * DHCPv6 has 128 and a route for the prefix next to it (the length of an
 * address cannot be changed afterwards).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#ifdef _KERNEL_OPT
#include "opt_nfs_boot.h"
#endif

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/cprng.h>
#include <sys/device.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/mbuf.h>
#include <sys/mount.h>
#include <sys/proc.h>
#include <sys/psref.h>
#include <sys/socket.h>
#include <sys/socketvar.h>

#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_types.h>
#include <net/route.h>

#include <netinet/in.h>
#include <netinet/in_var.h>
#include <netinet/icmp6.h>
#include <netinet/ip6.h>
#include <netinet6/in6_var.h>
#include <netinet6/ip6_var.h>
#include <netinet6/nd6.h>
#include <netinet6/netboot6.h>
#include <netinet6/scope6_var.h>

#include <nfs/rpcv2.h>
#include <nfs/nfsproto.h>
#include <nfs/nfs.h>
#include <nfs/nfsmount.h>
#include <nfs/nfsdiskless.h>

#define	B6_DAD_MS	6000	/* a random delay, probes, an answer */
#define	B6_RA_MS	4000	/* a router may take 0.5 s, or 3 (RFC 4861) */
#define	B6_SOLICIT_MS	8000
#define	B6_REPLY_MS	4000
#define	B6_RESEND_MS	500	/* first interval; it doubles */
#define	B6_POLL_MS	100
#define	B6_MAXPKT	1500

/* What the root's path is made of; stays for nfs_bootroot.c. */
static struct nb6_info b6_info;

struct b6 {
	struct ifnet	*b_ifp;
	struct lwp	*b_lwp;
	const uint8_t	*b_lladdr;
	uint8_t		*b_buf;		/* B6_MAXPKT, one packet */
	size_t		b_len;
	struct sockaddr_in6 b_from;
	int		b_hlim;

	bool		b_hasra;
	struct nb6_ra	b_ra;
	struct in6_addr	b_router;

	uint8_t		b_type;		/* DHCPv6: what we send */
	uint32_t	b_xid;
	uint32_t	b_iaid;
	uint8_t		b_duid[NB6_DUIDLEN];
	size_t		b_duidlen;
	uint8_t		b_serverid[NB6_DUIDLEN];
	size_t		b_serveridlen;
	uint8_t		b_pref;
	struct in6_addr	b_addr;		/* offered */
	char		b_class[64];
};

/* What a received packet means to who asked. */
enum b6_take {
	B6_IGNORE,
	B6_GOOD,			/* will do, unless a better one comes */
	B6_DONE
};

struct b6_question {
	size_t		(*q_build)(struct b6 *, int);
	enum b6_take	(*q_take)(struct b6 *);
	int		q_ms;
};

static bool
b6_flag(uint32_t flag)
{

	return (b6_info.nbi_flags & htonl(flag)) != 0;
}

static int
b6_elapsed_ms(int since)
{

	return (int)((u_int)getticks() - (u_int)since) * (1000 / hz) +
	    (int)(((u_int)getticks() - (u_int)since) * (1000 % hz) / hz);
}

/* ---- Packets ---- */

static int
b6_send(struct b6 *b, struct socket *so, struct sockaddr_in6 *to, size_t len)
{
	struct mbuf *m;

	m = m_gethdr(M_WAIT, MT_DATA);
	MCLAIM(m, &nfs_mowner);
	m->m_len = 0;
	m->m_pkthdr.len = 0;
	m_copyback(m, 0, (int)len, b->b_buf);
	if (m->m_pkthdr.len != (int)len) {
		m_freem(m);
		return ENOBUFS;
	}
	return (*so->so_send)(so, sin6tosa(to), NULL, m, NULL, 0, b->b_lwp);
}

/* One packet into b_buf, or EWOULDBLOCK after B6_POLL_MS. */
static int
b6_recv(struct b6 *b, struct socket *so)
{
	struct mbuf *m = NULL, *from = NULL, *control = NULL, *c;
	struct cmsghdr *cm;
	struct uio uio;
	int error, flags = 0;

	memset(&uio, 0, sizeof(uio));
	uio.uio_resid = 1 << 16;
	error = (*so->so_receive)(so, &from, &uio, &m, &control, &flags);
	if (error)
		goto out;
	if (m == NULL || from == NULL ||
	    from->m_len < (int)sizeof(b->b_from) ||
	    m->m_pkthdr.len > B6_MAXPKT) {
		error = EWOULDBLOCK;		/* not for us */
		goto out;
	}
	memcpy(&b->b_from, mtod(from, void *), sizeof(b->b_from));
	b->b_len = m->m_pkthdr.len;
	m_copydata(m, 0, (int)b->b_len, b->b_buf);

	b->b_hlim = -1;
	for (c = control; c != NULL; c = c->m_next) {
		cm = mtod(c, struct cmsghdr *);
		if (c->m_len >= (int)CMSG_LEN(sizeof(int)) &&
		    cm->cmsg_level == IPPROTO_IPV6 &&
		    cm->cmsg_type == IPV6_HOPLIMIT)
			memcpy(&b->b_hlim, CMSG_DATA(cm), sizeof(b->b_hlim));
	}
out:
	m_freem(m);
	m_freem(from);
	m_freem(control);
	return error;
}

/*
 * Ask, again at growing intervals, until there is an answer that ends
 * it, or one that will do and an interval has passed, or the time is up.
 */
static int
b6_ask(struct b6 *b, struct socket *so, struct sockaddr_in6 *to,
    const struct b6_question *q)
{
	const int start = getticks();
	int error, ms, next = 0, interval = B6_RESEND_MS;
	bool good = false;
	size_t len;

	while ((ms = b6_elapsed_ms(start)) < q->q_ms) {
		if (ms >= next) {
			if (good)
				return 0;
			len = (*q->q_build)(b, ms);
			if (len == 0)
				return EMSGSIZE;
			/* Not fatal: the next one may get out. */
			(void)b6_send(b, so, to, len);
			next = ms + interval;
			interval = MIN(interval * 2, 4000);
		}
		error = b6_recv(b, so);
		if (error == EWOULDBLOCK)
			continue;
		if (error)
			return error;
		if (b->b_from.sin6_scope_id != 0 &&
		    b->b_from.sin6_scope_id != b->b_ifp->if_index)
			continue;		/* another interface */
		switch ((*q->q_take)(b)) {
		case B6_DONE:
			return 0;
		case B6_GOOD:
			good = true;
			break;
		case B6_IGNORE:
			break;
		}
	}
	return good ? 0 : ETIMEDOUT;
}

static int
b6_socket(struct b6 *b, int type, int proto, struct socket **sop)
{
	struct timeval tv = { .tv_sec = 0, .tv_usec = B6_POLL_MS * 1000 };
	struct socket *so;
	int error;

	error = socreate(AF_INET6, &so, type, proto, b->b_lwp, NULL);
	if (error)
		return error;
	error = so_setsockopt(NULL, so, SOL_SOCKET, SO_RCVTIMEO, &tv,
	    sizeof(tv));
	if (error) {
		soclose(so);
		return error;
	}
	*sop = so;
	return 0;
}

/* A multicast address on our link. */
static void
b6_multicast(const struct b6 *b, struct sockaddr_in6 *sin6, uint32_t group,
    uint16_t port)
{
	struct in6_addr a = IN6ADDR_ANY_INIT;

	a.s6_addr[0] = 0xff;
	a.s6_addr[1] = 0x02;
	group = htonl(group);
	memcpy(&a.s6_addr[12], &group, sizeof(group));
	sockaddr_in6_init(sin6, &a, htons(port), 0, b->b_ifp->if_index);
}

/* ---- Router advertisements ---- */

static size_t
b6_rs_build(struct b6 *b, int ms)
{

	return nb6_rs_build(b->b_buf, B6_MAXPKT, b->b_lladdr);
}

static enum b6_take
b6_ra_take(struct b6 *b)
{

	/* Only from a neighbour: no router forwards 255 (RFC 4861). */
	if (b->b_hlim != 255 || !IN6_IS_ADDR_LINKLOCAL(&b->b_from.sin6_addr) ||
	    !nb6_ra_parse(b->b_buf, b->b_len, &b->b_ra))
		return B6_IGNORE;
	b->b_hasra = true;
	b->b_router = b->b_from.sin6_addr;
	return B6_DONE;
}

static int
b6_routers(struct b6 *b)
{
	static const struct b6_question q = {
		b6_rs_build, b6_ra_take, B6_RA_MS
	};
	struct icmp6_filter filter;
	struct sockaddr_in6 to;
	struct socket *so;
	int error, on = 1, hops = 255;

	if (b->b_hasra)
		return 0;
	error = b6_socket(b, SOCK_RAW, IPPROTO_ICMPV6, &so);
	if (error)
		return error;
	ICMP6_FILTER_SETBLOCKALL(&filter);
	ICMP6_FILTER_SETPASS(ND_ROUTER_ADVERT, &filter);
	if ((error = so_setsockopt(NULL, so, IPPROTO_ICMPV6, ICMP6_FILTER,
	    &filter, sizeof(filter))) == 0 &&
	    (error = so_setsockopt(NULL, so, IPPROTO_IPV6, IPV6_RECVHOPLIMIT,
	    &on, sizeof(on))) == 0 &&
	    (error = so_setsockopt(NULL, so, IPPROTO_IPV6, IPV6_MULTICAST_HOPS,
	    &hops, sizeof(hops))) == 0) {
		b6_multicast(b, &to, 2, 0);		/* all routers */
		error = b6_ask(b, so, &to, &q);
	}
	soclose(so);
	return error;
}

/* ---- DHCPv6 ---- */

static size_t
b6_dhcp_build(struct b6 *b, int ms)
{
	struct nb6_dhcp_req dr;

	memset(&dr, 0, sizeof(dr));
	dr.dr_type = b->b_type;
	dr.dr_xid = b->b_xid;
	dr.dr_elapsed = (uint16_t)(ms / 10);
	dr.dr_clientid = b->b_duid;
	dr.dr_clientidlen = b->b_duidlen;
	dr.dr_iaid = b->b_iaid;
	if (b->b_type == NB6_DHCP_REQUEST) {
		dr.dr_serverid = b->b_serverid;
		dr.dr_serveridlen = b->b_serveridlen;
		dr.dr_addr = &b->b_addr;
	}
	dr.dr_userclass = b->b_class;
	return nb6_dhcp_build(b->b_buf, B6_MAXPKT, &dr);
}

/* A message from a server to us, with an address if that was the question. */
static bool
b6_dhcp_ours(struct b6 *b, struct nb6_dhcp *dh, uint8_t type)
{

	return nb6_dhcp_parse(b->b_buf, b->b_len, dh) &&
	    dh->dh_type == type && dh->dh_xid == b->b_xid &&
	    dh->dh_status == 0 && dh->dh_serverid != NULL &&
	    dh->dh_serveridlen <= sizeof(b->b_serverid) &&
	    dh->dh_clientid != NULL && dh->dh_clientidlen == b->b_duidlen &&
	    memcmp(dh->dh_clientid, b->b_duid, b->b_duidlen) == 0 &&
	    (b->b_type == NB6_DHCP_INFOREQ || dh->dh_hasaddr);
}

/*
 * The first interval collects offers and the highest preference wins,
 * as RFC 8415 has it (255 at once), the first of equals.
 */
static enum b6_take
b6_advertise_take(struct b6 *b)
{
	struct nb6_dhcp dh;

	if (!b6_dhcp_ours(b, &dh, NB6_DHCP_ADVERTISE))
		return B6_IGNORE;
	if (b->b_serveridlen != 0 && dh.dh_preference <= b->b_pref)
		return B6_GOOD;
	b->b_serveridlen = dh.dh_serveridlen;
	memcpy(b->b_serverid, dh.dh_serverid, dh.dh_serveridlen);
	b->b_pref = dh.dh_preference;
	b->b_addr = dh.dh_addr;
	return b->b_pref == 255 ? B6_DONE : B6_GOOD;
}

static enum b6_take
b6_reply_take(struct b6 *b)
{
	struct nb6_dhcp dh;
	struct nb6_url url;

	if (!b6_dhcp_ours(b, &dh, NB6_DHCP_REPLY))
		return B6_IGNORE;
	if (b->b_type == NB6_DHCP_REQUEST) {
		if (dh.dh_serveridlen != b->b_serveridlen ||
		    memcmp(dh.dh_serverid, b->b_serverid,
		    b->b_serveridlen) != 0)
			return B6_IGNORE;
		nb6_info_dhcp(&b6_info, &dh);
	}
	/* A root that somebody named before stays. */
	if (b6_flag(NB6_INFO_ROOT))
		return B6_DONE;
	if (nb6_dhcp_root(&dh, &url)) {
		nb6_info_root(&b6_info, &url);
		return B6_DONE;
	}
	/* Another server may know one. */
	return b->b_type == NB6_DHCP_INFOREQ ? B6_GOOD : B6_DONE;
}

static int
b6_dhcp(struct b6 *b, bool address)
{
	static const struct b6_question solicit = {
		b6_dhcp_build, b6_advertise_take, B6_SOLICIT_MS
	}, reply = {
		b6_dhcp_build, b6_reply_take, B6_REPLY_MS
	};
	struct sockaddr_in6 to, me;
	struct socket *so;
	int error;

	error = b6_socket(b, SOCK_DGRAM, 0, &so);
	if (error)
		return error;
	sockaddr_in6_init(&me, &in6addr_any, htons(NB6_DHCP_CLIENT_PORT), 0,
	    0);
	error = sobind(so, sin6tosa(&me), b->b_lwp);
	if (error)
		goto out;
	b6_multicast(b, &to, 0x10002, NB6_DHCP_SERVER_PORT);

	b->b_xid = cprng_fast32() & 0xffffff;
	if (address) {
		b->b_type = NB6_DHCP_SOLICIT;
		b->b_serveridlen = 0;
		error = b6_ask(b, so, &to, &solicit);
		if (error)
			goto out;
		b->b_xid = cprng_fast32() & 0xffffff;
		b->b_type = NB6_DHCP_REQUEST;
	} else
		b->b_type = NB6_DHCP_INFOREQ;
	error = b6_ask(b, so, &to, &reply);
out:
	soclose(so);
	return error;
}

/* ---- The interface ---- */

/*
 * Wait until an address, or with NULL the link-local one, has been
 * looked at for duplicates; until then nothing is sent from it.
 */
static int
b6_dad_wait(struct ifnet *ifp, const struct in6_addr *addr)
{
	const int start = getticks();
	struct in6_ifaddr *ia;
	struct psref psref;
	int flags, bound;

	do {
		bound = curlwp_bind();
		ia = addr != NULL ?
		    in6ifa_ifpwithaddr_psref(ifp, addr, &psref) :
		    in6ifa_ifpforlinklocal_psref(ifp, 0, &psref);
		flags = ia != NULL ? ia->ia6_flags : IN6_IFF_TENTATIVE;
		ia6_release(ia, &psref);
		curlwp_bindx(bound);
		if ((flags & IN6_IFF_DUPLICATED) != 0) {
			printf("nfs_boot: another machine on %s has our "
			    "IPv6 address\n", ifp->if_xname);
			return EADDRINUSE;
		}
		if ((flags & (IN6_IFF_TENTATIVE | IN6_IFF_DETACHED)) == 0)
			return 0;
		kpause("nfsbdad", false, MAX(1, mstohz(50)), NULL);
	} while (b6_elapsed_ms(start) < B6_DAD_MS);

	return EADDRNOTAVAIL;
}

/* Whether our address is one that comes with its prefix. */
static bool
b6_addr_has_prefix(void)
{

	return !b6_flag(NB6_INFO_DHCP) && b6_flag(NB6_INFO_PREFIX) &&
	    nb6_prefix_match(&b6_info.nbi_addr, &b6_info.nbi_prefix,
	    b6_info.nbi_plen);
}

/*
 * The request that gives an interface the root's address; false if there
 * is none, the root being reached from the link-local address.
 */
bool
nfs_boot6_aliasreq(struct in6_aliasreq *ifra, const char *xname)
{
	struct in6_addr mask;

	if (!b6_flag(NB6_INFO_ADDR))
		return false;
	memset(ifra, 0, sizeof(*ifra));
	strlcpy(ifra->ifra_name, xname, sizeof(ifra->ifra_name));
	sockaddr_in6_init(&ifra->ifra_addr, &b6_info.nbi_addr, 0, 0, 0);
	in6_prefixlen2mask(&mask, b6_addr_has_prefix() ?
	    b6_info.nbi_plen : 128);
	sockaddr_in6_init(&ifra->ifra_prefixmask, &mask, 0, 0, 0);
	ifra->ifra_lifetime.ia6t_vltime = ND6_INFINITE_LIFETIME;
	ifra->ifra_lifetime.ia6t_pltime = ND6_INFINITE_LIFETIME;
	return true;
}

static int
b6_route(int cmd, const struct in6_addr *dst, u_int plen,
    const struct sockaddr_in6 *gw, const struct sockaddr_in6 *ifaddr,
    int flags)
{
	struct rt_addrinfo info;
	struct sockaddr_in6 sdst, smask;
	struct in6_addr mask;
	struct rtentry *rt = NULL;
	const uint32_t mtu = ntohl(b6_info.nbi_mtu);
	int error;

	sockaddr_in6_init(&sdst, dst, 0, 0, 0);
	in6_prefixlen2mask(&mask, (int)plen);
	sockaddr_in6_init(&smask, &mask, 0, 0, 0);
	memset(&info, 0, sizeof(info));
	info.rti_flags = RTF_UP | flags;
	info.rti_info[RTAX_DST] = sin6tosa(&sdst);
	info.rti_info[RTAX_GATEWAY] = sin6tocsa(gw);
	info.rti_info[RTAX_NETMASK] = sin6tosa(&smask);
	if (ifaddr != NULL)
		info.rti_info[RTAX_IFA] = sin6tocsa(ifaddr);
	error = rtrequest1(cmd, &info, cmd == RTM_ADD ? &rt : NULL);
	if (error == 0 && rt != NULL) {
		if (mtu != 0 && mtu < rt->rt_ifp->if_mtu)
			rt->rt_rmx.rmx_mtu = mtu;
		rt_unref(rt);
	}
	return error;
}

/*
 * The routes that go with the address: the link's prefix, unless the
 * address brings it, and the default route.  There already is fine.
 */
void
nfs_boot6_routes(struct ifnet *ifp, int cmd)
{
	struct sockaddr_in6 me, gw;
	struct in6_addr router;
	int error;

	if (!b6_flag(NB6_INFO_ADDR))
		return;
	sockaddr_in6_init(&me, &b6_info.nbi_addr, 0, 0, 0);
	if (b6_flag(NB6_INFO_PREFIX) && !b6_addr_has_prefix()) {
		error = b6_route(cmd, &b6_info.nbi_prefix, b6_info.nbi_plen,
		    &me, &me, RTF_CONNECTED);
		if (error != 0 && error != EEXIST && cmd == RTM_ADD)
			printf("nfs_boot: add IPv6 prefix route, error=%d\n",
			    error);
	}
	if (b6_flag(NB6_INFO_ROUTER)) {
		router = b6_info.nbi_router;
		if (in6_setscope(&router, ifp, NULL) != 0)
			return;
		sockaddr_in6_init(&gw, &router, 0, 0, 0);
		error = b6_route(cmd, &in6addr_any, 0, &gw, NULL,
		    RTF_GATEWAY | RTF_STATIC);
		if (error != 0 && error != EEXIST && cmd == RTM_ADD)
			printf("nfs_boot: add IPv6 default route, error=%d\n",
			    error);
	}
}

static int
b6_ifconfig(struct ifnet *ifp, struct lwp *l)
{
	struct in6_aliasreq ifra;
	struct socket *so;
	int error;

	if (!nfs_boot6_aliasreq(&ifra, ifp->if_xname))
		return 0;
	error = socreate(AF_INET6, &so, SOCK_DGRAM, 0, l, NULL);
	if (error)
		return error;
	error = ifioctl(so, SIOCAIFADDR_IN6, &ifra, l);
	soclose(so);
	if (error) {
		printf("nfs_boot: set IPv6 address, error=%d\n", error);
		return error;
	}
	nfs_boot6_routes(ifp, RTM_ADD);
	return b6_dad_wait(ifp, &b6_info.nbi_addr);
}

/* Leave the interface to another way of booting. */
void
nfs_boot6_cleanup(struct nfs_diskless *nd, struct lwp *l)
{
	struct in6_ifreq ifr;
	struct socket *so;

	if (b6_flag(NB6_INFO_ADDR) &&
	    socreate(AF_INET6, &so, SOCK_DGRAM, 0, l, NULL) == 0) {
		nfs_boot6_routes(nd->nd_ifp, RTM_DELETE);
		memset(&ifr, 0, sizeof(ifr));
		strlcpy(ifr.ifr_name, nd->nd_ifp->if_xname,
		    sizeof(ifr.ifr_name));
		sockaddr_in6_init(&ifr.ifr_addr, &b6_info.nbi_addr, 0, 0, 0);
		(void)ifioctl(so, SIOCDIFADDR_IN6, &ifr, l);
		soclose(so);
	}
	memset(&nd->nd_root, 0, sizeof(nd->nd_root));
	nfs_boot_ifupdown(nd->nd_ifp, l, 0);
}

/* ---- What is known, and what has to be asked for ---- */

#if defined(NFS_BOOTSTATIC_MYIP6) || defined(NFS_BOOTSTATIC_GWIP6) || \
    defined(NFS_BOOTSTATIC_ROOT6)
/* The kernel's configuration: texts, as a loader's record. */
static void
b6_static(void)
{
#ifdef NFS_BOOTSTATIC_MYIP6
	{
		const char *s = NFS_BOOTSTATIC_MYIP6;	/* address/length */
		const char *slash = strchr(s, '/');
		const size_t n = slash != NULL ? (size_t)(slash - s) :
		    strlen(s);
		const unsigned long plen = slash != NULL ?
		    strtoul(slash + 1, NULL, 10) : 64;
		struct in6_addr mask;
		u_int i;

		if (nb6_addr_parse(s, n, &b6_info.nbi_addr) &&
		    nb6_unicast(&b6_info.nbi_addr) && plen > 0 && plen <= 128) {
			b6_info.nbi_vltime = b6_info.nbi_pltime = ~0U;
			b6_info.nbi_plen = (uint8_t)plen;
			in6_prefixlen2mask(&mask, (int)plen);
			for (i = 0; i < sizeof(mask); i++)
				b6_info.nbi_prefix.s6_addr[i] =
				    b6_info.nbi_addr.s6_addr[i] &
				    mask.s6_addr[i];
			b6_info.nbi_flags |=
			    htonl(NB6_INFO_ADDR | NB6_INFO_PREFIX);
		} else
			printf("nfs_boot: bad NFS_BOOTSTATIC_MYIP6\n");
	}
#endif
#ifdef NFS_BOOTSTATIC_GWIP6
	if (nb6_addr_parse(NFS_BOOTSTATIC_GWIP6, strlen(NFS_BOOTSTATIC_GWIP6),
	    &b6_info.nbi_router) && nb6_unicast(&b6_info.nbi_router))
		b6_info.nbi_flags |= htonl(NB6_INFO_ROUTER);
	else
		printf("nfs_boot: bad NFS_BOOTSTATIC_GWIP6\n");
#endif
#ifdef NFS_BOOTSTATIC_ROOT6
	{
		struct nb6_url url;

		if (nb6_url_parse(NFS_BOOTSTATIC_ROOT6,
		    strlen(NFS_BOOTSTATIC_ROOT6), &url) &&
		    url.nu_scheme == NB6_NFS && url.nu_path[0] != '\0')
			nb6_info_root(&b6_info, &url);
		else
			printf("nfs_boot: bad NFS_BOOTSTATIC_ROOT6\n");
	}
#endif
}
#endif

/*
 * Gather what is known without asking the network.  True if it speaks
 * for IPv6: then IPv6 is tried before IPv4, else after it.
 */
bool
nfs_boot6_known(struct nfs_diskless *nd)
{
	struct nb6_url url;
	void *rec;
	size_t len;
	bool known = false;

	nb6_info_init(&b6_info);
	rec = device_getprop_data_alloc(root_device, "netboot6", &len);
	if (rec != NULL) {
		known = nb6_info_load(&b6_info, rec, len);
		kmem_free(rec, len);
		if (!known)
			printf("nfs_boot: the loader's IPv6 record is bad\n");
	}
#if defined(NFS_BOOTSTATIC_MYIP6) || defined(NFS_BOOTSTATIC_GWIP6) || \
    defined(NFS_BOOTSTATIC_ROOT6)
	/*
	 * As with IPv4, the configuration goes before what the network
	 * told the loader; what it does not say stays as it is.
	 */
	b6_static();
	if (b6_info.nbi_flags != 0)
		known = true;
#endif
	if (bootspec != NULL &&
	    nb6_url_parse(bootspec, strlen(bootspec), &url) &&
	    url.nu_scheme == NB6_NFS && url.nu_path[0] != '\0') {
		nb6_info_root(&b6_info, &url);
		known = true;
	}
	return known;
}

/* Whether the way to the root's server is known. */
static bool
b6_reachable(void)
{

	return IN6_IS_ADDR_LINKLOCAL(&b6_info.nbi_server) ||
	    (b6_flag(NB6_INFO_ADDR) && (b6_flag(NB6_INFO_ROUTER) ||
	    (b6_flag(NB6_INFO_PREFIX) &&
	     nb6_prefix_match(&b6_info.nbi_server, &b6_info.nbi_prefix,
	     b6_info.nbi_plen))));
}

/* Make an address, one that suits the root's server if we know it. */
static bool
b6_auto(struct b6 *b)
{

	return nb6_info_auto(&b6_info, &b->b_ra, b->b_lladdr,
	    b6_flag(NB6_INFO_ROOT) ? &b6_info.nbi_server : NULL);
}

/* Ask the network for what is not known. */
static int
b6_configure(struct b6 *b)
{
	bool made = false;

	if (b6_flag(NB6_INFO_ROOT) && b6_reachable())
		return 0;

	if (!b6_flag(NB6_INFO_ADDR)) {
		(void)b6_routers(b);
		if (b->b_hasra && !b->b_ra.ra_managed)
			made = b6_auto(b);
		if (!made && b6_dhcp(b, true) != 0 && b->b_hasra)
			made = b6_auto(b);
	}
	if (!b6_flag(NB6_INFO_ROOT)) {
		(void)b6_dhcp(b, false);
		if (made)
			(void)b6_auto(b);
	}
	if (!b6_flag(NB6_INFO_ROOT)) {
		printf("nfs_boot: no root found over IPv6\n");
		return EADDRNOTAVAIL;
	}
	if (!b6_reachable())
		(void)b6_routers(b);
	if (b->b_hasra)
		nb6_info_ra(&b6_info, &b->b_ra, &b->b_router);
	if (!b6_reachable()) {
		printf("nfs_boot: no way to the root's server over IPv6\n");
		return ENETUNREACH;
	}
	return 0;
}

static void
b6_identity(struct b6 *b)
{

	/*
	 * The identity the loader used, so that the server sees one
	 * client and gives it the same address.
	 */
	if (b6_info.nbi_duidlen != 0) {
		b->b_duidlen = b6_info.nbi_duidlen;
		memcpy(b->b_duid, b6_info.nbi_duid, b->b_duidlen);
	} else
		b->b_duidlen = nb6_duid_ll(b->b_duid, sizeof(b->b_duid),
		    b->b_lladdr);
	if (b6_info.nbi_iaid != 0)
		b->b_iaid = ntohl(b6_info.nbi_iaid);
	else
		memcpy(&b->b_iaid, b->b_lladdr + 2, sizeof(b->b_iaid));
	snprintf(b->b_class, sizeof(b->b_class), "%s:%s:kernel:%s", ostype,
	    machine, osrelease);
}

static void
b6_show(const struct ifnet *ifp, const char *what, const struct in6_addr *a,
    const char *end)
{
	char buf[NB6_ADDRSTRLEN];

	nb6_addr_format(buf, sizeof(buf), a);
	printf("nfs_boot: %s %s%s%s%s", what, buf,
	    IN6_IS_ADDR_LINKLOCAL(a) ? "%" : "",
	    IN6_IS_ADDR_LINKLOCAL(a) ? ifp->if_xname : "", end);
}

/*
 * Configure the interface and find the root over IPv6; *portp is the
 * server's port for NFS if somebody gave one, else 0.
 */
int
nfs_boot6(struct nfs_diskless *nd, struct lwp *l, uint16_t *portp)
{
	struct ifnet *ifp = nd->nd_ifp;
	struct nfs_dlmount *ndm = &nd->nd_root;
	const struct sockaddr_dl *sdl = ifp->if_sadl;
	struct in6_addr *server = &b6_info.nbi_server;
	char buf[NB6_ADDRSTRLEN];
	struct b6 *b;
	bool ll;
	int error;

	if (ifp->if_type != IFT_ETHER || sdl == NULL ||
	    sdl->sdl_alen != NB6_LLADDRLEN)
		return EAFNOSUPPORT;
	error = nfs_boot_ifupdown(ifp, l, 1);
	if (error)
		return error;
	error = b6_dad_wait(ifp, NULL);
	if (error) {
		printf("nfs_boot: no IPv6 on %s\n", ifp->if_xname);
		return error;
	}

	b = kmem_zalloc(sizeof(*b), KM_SLEEP);
	b->b_buf = kmem_alloc(B6_MAXPKT, KM_SLEEP);
	b->b_ifp = ifp;
	b->b_lwp = l;
	b->b_lladdr = CLLADDR(sdl);
	b6_identity(b);
	error = b6_configure(b);
	kmem_free(b->b_buf, B6_MAXPKT);
	kmem_free(b, sizeof(*b));
	if (error)
		return error;

	if (b6_flag(NB6_INFO_ADDR))
		b6_show(ifp, "address", &b6_info.nbi_addr, "\n");
	if (b6_flag(NB6_INFO_ROUTER))
		b6_show(ifp, "router", &b6_info.nbi_router, "\n");
	b6_show(ifp, "server", server, ", root ");
	printf("%s\n", b6_info.nbi_path);

	error = b6_ifconfig(ifp, l);
	if (error) {
		nfs_boot6_cleanup(nd, l);
		return error;
	}

	ll = IN6_IS_ADDR_LINKLOCAL(server);
	sockaddr_in6_init((struct sockaddr_in6 *)&ndm->ndm_saddr, server, 0, 0,
	    ll ? ifp->if_index : 0);
	nb6_addr_format(buf, sizeof(buf), server);
	if (snprintf(ndm->ndm_host, sizeof(ndm->ndm_host), "[%s%s%s]:%s", buf,
	    ll ? "%" : "", ll ? ifp->if_xname : "", b6_info.nbi_path) >=
	    (int)sizeof(ndm->ndm_host)) {
		printf("nfs_boot: the root's path is too long\n");
		nfs_boot6_cleanup(nd, l);
		return ENAMETOOLONG;
	}
	*portp = b6_info.nbi_port;
	return 0;
}
