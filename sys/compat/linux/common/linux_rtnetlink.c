/*-
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * NETLINK_ROUTE, as rtnetlink(7) describes it, as far as reading goes:
 * links, addresses, routes and neighbors.
 *
 * Interfaces are visited by index.  A reference on the interface keeps
 * the structure, and IFNET_LOCK keeps it from being detached, so that its
 * link address, addresses and neighbor tables stay: if_detach() frees
 * them before it waits for the references.  Lists that only readers
 * protect are copied without sleeping, and the messages are written from
 * the copy.
 */

#include <sys/cdefs.h>

#ifdef _KERNEL_OPT
#include "opt_inet.h"
#include "opt_net_mpsafe.h"
#endif

#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>
#include <sys/kmem.h>
#include <sys/lwp.h>
#include <sys/pserialize.h>
#include <sys/psref.h>
#include <sys/socket.h>
#include <sys/socketvar.h>

#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_ether.h>
#include <net/if_types.h>
#include <net/if_llatbl.h>
#include <net/nd.h>
#include <net/route.h>

#include <netinet/in.h>
#include <netinet/in_var.h>
#ifdef INET6
#include <netinet6/in6_var.h>
#include <netinet6/ip6_var.h>
#include <netinet6/nd6.h>
#include <netinet6/scope6_var.h>
#endif

#include <compat/linux/common/linux_types.h>
#include <compat/linux/common/linux_netlink.h>

#define	LINUX_RTM_NEWLINK		16
#define	LINUX_RTM_GETLINK		18
#define	LINUX_RTM_NEWADDR		20
#define	LINUX_RTM_GETADDR		22
#define	LINUX_RTM_NEWROUTE		24
#define	LINUX_RTM_GETROUTE		26
#define	LINUX_RTM_NEWNEIGH		28
#define	LINUX_RTM_GETNEIGH		30
#define	LINUX_RTM_MAX			127

#define	LINUX_AF_INET_			2
#define	LINUX_AF_INET6_			10
#define	LINUX_AF_PACKET_		17

/* Interface flags that differ, and the one they have and we infer. */
#define	LINUX_IFF_RUNNING		0x00040
#define	LINUX_IFF_MULTICAST		0x01000
#define	LINUX_IFF_LOWER_UP		0x10000

#define	LINUX_ARPHRD_ETHER		1
#define	LINUX_ARPHRD_IEEE1394		24
#define	LINUX_ARPHRD_INFINIBAND		32
#define	LINUX_ARPHRD_PPP		512
#define	LINUX_ARPHRD_TUNNEL		768
#define	LINUX_ARPHRD_LOOPBACK		772
#define	LINUX_ARPHRD_SIT		776
#define	LINUX_ARPHRD_NONE		0xfffe

#define	LINUX_IF_OPER_UNKNOWN		0
#define	LINUX_IF_OPER_DOWN		2
#define	LINUX_IF_OPER_UP		6

#define	LINUX_IFLA_ADDRESS		1
#define	LINUX_IFLA_BROADCAST		2
#define	LINUX_IFLA_IFNAME		3
#define	LINUX_IFLA_MTU			4
#define	LINUX_IFLA_STATS		7
#define	LINUX_IFLA_MASTER		10
#define	LINUX_IFLA_TXQLEN		13
#define	LINUX_IFLA_OPERSTATE		16
#define	LINUX_IFLA_LINKINFO		18
#define	LINUX_IFLA_STATS64		23
#define	LINUX_IFLA_EXT_MASK		29
#define	LINUX_IFLA_CARRIER		33
#define	LINUX_IFLA_ALT_IFNAME		53
#define	LINUX_IFLA_COUNT		54

#define	LINUX_IFA_ADDRESS		1
#define	LINUX_IFA_LOCAL			2
#define	LINUX_IFA_LABEL			3
#define	LINUX_IFA_BROADCAST		4
#define	LINUX_IFA_CACHEINFO		6
#define	LINUX_IFA_FLAGS			8
#define	LINUX_IFA_COUNT			12

#define	LINUX_IFA_F_TEMPORARY		0x01
#define	LINUX_IFA_F_NODAD		0x02
#define	LINUX_IFA_F_DADFAILED		0x08
#define	LINUX_IFA_F_DEPRECATED		0x20
#define	LINUX_IFA_F_TENTATIVE		0x40
#define	LINUX_IFA_F_PERMANENT		0x80

#define	LINUX_RT_SCOPE_UNIVERSE		0
#define	LINUX_RT_SCOPE_SITE		200
#define	LINUX_RT_SCOPE_LINK		253
#define	LINUX_RT_SCOPE_HOST		254

#define	LINUX_RT_TABLE_MAIN		254
#define	LINUX_RT_TABLE_LOCAL		255

#define	LINUX_RTN_UNICAST		1
#define	LINUX_RTN_LOCAL			2
#define	LINUX_RTN_BROADCAST		3
#define	LINUX_RTN_MULTICAST		5
#define	LINUX_RTN_BLACKHOLE		6
#define	LINUX_RTN_UNREACHABLE		7

#define	LINUX_RTPROT_REDIRECT		1
#define	LINUX_RTPROT_KERNEL		2
#define	LINUX_RTPROT_STATIC		4

#define	LINUX_RTM_F_CLONED		0x200

#define	LINUX_RTA_DST			1
#define	LINUX_RTA_SRC			2
#define	LINUX_RTA_IIF			3
#define	LINUX_RTA_OIF			4
#define	LINUX_RTA_GATEWAY		5
#define	LINUX_RTA_PREFSRC		7
#define	LINUX_RTA_METRICS		8
#define	LINUX_RTA_TABLE			15
#define	LINUX_RTA_COUNT			31
#define	LINUX_RTAX_MTU			2

#define	LINUX_NDA_DST			1
#define	LINUX_NDA_LLADDR		2
#define	LINUX_NDA_IFINDEX		8
#define	LINUX_NDA_MASTER		9
#define	LINUX_NDA_COUNT			14

#define	LINUX_NUD_INCOMPLETE		0x01
#define	LINUX_NUD_REACHABLE		0x02
#define	LINUX_NUD_STALE			0x04
#define	LINUX_NUD_DELAY			0x08
#define	LINUX_NUD_PROBE			0x10
#define	LINUX_NUD_FAILED		0x20
#define	LINUX_NUD_PERMANENT		0x80

#define	LINUX_NTF_PROXY			0x08
#define	LINUX_NTF_ROUTER		0x80

#define	LINUX_LIFETIME_INFINITE		0xffffffffU

struct linux_ifinfomsg {
	uint8_t		ifi_family;
	uint8_t		ifi_pad;
	uint16_t	ifi_type;
	int32_t		ifi_index;
	uint32_t	ifi_flags;
	uint32_t	ifi_change;
};

struct linux_ifaddrmsg {
	uint8_t		ifa_family;
	uint8_t		ifa_prefixlen;
	uint8_t		ifa_flags;
	uint8_t		ifa_scope;
	uint32_t	ifa_index;
};

struct linux_ifa_cacheinfo {
	uint32_t	ifa_prefered;
	uint32_t	ifa_valid;
	uint32_t	cstamp;
	uint32_t	tstamp;
};

struct linux_rtmsg {
	uint8_t		rtm_family;
	uint8_t		rtm_dst_len;
	uint8_t		rtm_src_len;
	uint8_t		rtm_tos;
	uint8_t		rtm_table;
	uint8_t		rtm_protocol;
	uint8_t		rtm_scope;
	uint8_t		rtm_type;
	uint32_t	rtm_flags;
};

struct linux_ndmsg {
	uint8_t		ndm_family;
	uint8_t		ndm_pad1;
	uint16_t	ndm_pad2;
	int32_t		ndm_ifindex;
	uint16_t	ndm_state;
	uint8_t		ndm_flags;
	uint8_t		ndm_type;
};

/* The 32 and 64-bit statistics of a link have the same members. */
#define	LINUX_NSTATS			24
enum {
	LS_RX_PACKETS, LS_TX_PACKETS, LS_RX_BYTES, LS_TX_BYTES,
	LS_RX_ERRORS, LS_TX_ERRORS, LS_RX_DROPPED, LS_TX_DROPPED,
	LS_MULTICAST, LS_COLLISIONS
};

/*
 * Visiting interfaces.
 */

/* The indexes of the interfaces there are, in order. */
static u_int *
rt_ifindexes(size_t *countp, size_t *sizep)
{
	struct ifnet *ifp;
	size_t size = 32, n, i, j;
	u_int *idx, v;
	int s;

	for (;;) {
		idx = kmem_alloc(size * sizeof(*idx), KM_SLEEP);
		n = 0;
		s = pserialize_read_enter();
		IFNET_READER_FOREACH(ifp) {
			if (n < size)
				idx[n] = ifp->if_index;
			n++;
		}
		pserialize_read_exit(s);
		if (n <= size)
			break;
		kmem_free(idx, size * sizeof(*idx));
		size = n + 16;
	}
	for (i = 1; i < n; i++) {
		v = idx[i];
		for (j = i; j > 0 && idx[j - 1] > v; j--)
			idx[j] = idx[j - 1];
		idx[j] = v;
	}
	*countp = n;
	*sizep = size * sizeof(*idx);
	return idx;
}

/*
 * Call fn for an interface that is held and cannot be detached meanwhile.
 * Returns whether it did: not for one that is on its way out.
 */
static bool
rt_with_if(struct ifnet *ifp, void (*fn)(struct ifnet *, void *), void *arg)
{

	bool ok;

	IFNET_LOCK(ifp);
	ok = !if_is_deactivated(ifp);
	if (ok)
		(*fn)(ifp, arg);
	IFNET_UNLOCK(ifp);
	return ok;
}

/* ...for the interface of that index, or with 0 for every one. */
static void
rt_foreach_if(u_int only, void (*fn)(struct ifnet *, void *), void *arg)
{
	struct psref psref;
	struct ifnet *ifp;
	size_t n = 1, size = 0, i;
	u_int *idx = &only;
	int bound;

	if (only == 0)
		idx = rt_ifindexes(&n, &size);
	bound = curlwp_bind();
	for (i = 0; i < n; i++) {
		ifp = if_get_byindex(idx[i], &psref);
		if (ifp == NULL)
			continue;
		rt_with_if(ifp, fn, arg);
		if_put(ifp, &psref);
	}
	curlwp_bindx(bound);
	if (size != 0)
		kmem_free(idx, size);
}

static bool
rt_if_exists(u_int idx)
{
	struct psref psref;
	struct ifnet *ifp;
	int bound;

	bound = curlwp_bind();
	ifp = if_get_byindex(idx, &psref);
	if (ifp != NULL)
		if_put(ifp, &psref);
	curlwp_bindx(bound);
	return ifp != NULL;
}

/*
 * Links.
 */

static uint32_t
rt_linux_ifflags(const struct ifnet *ifp)
{
	const int f = ifp->if_flags;
	uint32_t lf;

	/* These have the same bits. */
	lf = f & (IFF_UP | IFF_BROADCAST | IFF_DEBUG | IFF_LOOPBACK |
	    IFF_POINTOPOINT | IFF_NOARP | IFF_PROMISC | IFF_ALLMULTI);
	if (f & IFF_MULTICAST)
		lf |= LINUX_IFF_MULTICAST;
	/* There, both mean that frames can move. */
	if ((f & IFF_UP) != 0 && (f & IFF_RUNNING) != 0 &&
	    ifp->if_link_state != LINK_STATE_DOWN)
		lf |= LINUX_IFF_RUNNING | LINUX_IFF_LOWER_UP;
	return lf;
}

static uint16_t
rt_linux_iftype(const struct ifnet *ifp)
{

	switch (ifp->if_type) {
	case IFT_LOOP:
		return LINUX_ARPHRD_LOOPBACK;
	case IFT_BRIDGE:
		return LINUX_ARPHRD_ETHER;
	case IFT_PPP:
		return LINUX_ARPHRD_PPP;
	case IFT_GIF:
		return LINUX_ARPHRD_TUNNEL;
	case IFT_STF:
		return LINUX_ARPHRD_SIT;
	case IFT_IEEE1394:
		return LINUX_ARPHRD_IEEE1394;
	case IFT_INFINIBAND:
		return LINUX_ARPHRD_INFINIBAND;
	default:
		return ifp->if_addrlen == ETHER_ADDR_LEN ?
		    LINUX_ARPHRD_ETHER : LINUX_ARPHRD_NONE;
	}
}

static uint8_t
rt_operstate(const struct ifnet *ifp)
{

	if ((ifp->if_flags & IFF_UP) == 0)
		return LINUX_IF_OPER_DOWN;
	switch (ifp->if_link_state) {
	case LINK_STATE_UP:
		return LINUX_IF_OPER_UP;
	case LINK_STATE_DOWN:
		return LINUX_IF_OPER_DOWN;
	default:
		return (ifp->if_flags & IFF_RUNNING) != 0 ?
		    LINUX_IF_OPER_UNKNOWN : LINUX_IF_OPER_DOWN;
	}
}

static void
rt_put_stats(struct nl_writer *w, struct ifnet *ifp)
{
	struct if_data ifd;
	uint64_t s[LINUX_NSTATS];
	uint32_t s32[LINUX_NSTATS];
	void *p;
	size_t i;

	if_export_if_data(ifp, &ifd, false);
	memset(s, 0, sizeof(s));
	s[LS_RX_PACKETS] = ifd.ifi_ipackets;
	s[LS_TX_PACKETS] = ifd.ifi_opackets;
	s[LS_RX_BYTES] = ifd.ifi_ibytes;
	s[LS_TX_BYTES] = ifd.ifi_obytes;
	s[LS_RX_ERRORS] = ifd.ifi_ierrors;
	s[LS_TX_ERRORS] = ifd.ifi_oerrors;
	s[LS_RX_DROPPED] = ifd.ifi_iqdrops;
	s[LS_TX_DROPPED] = ifp->if_snd.ifq_drops;
	s[LS_MULTICAST] = ifd.ifi_imcasts;
	s[LS_COLLISIONS] = ifd.ifi_collisions;
	for (i = 0; i < __arraycount(s); i++)
		s32[i] = (uint32_t)s[i];

	/* Attribute values are only aligned to 4 bytes. */
	p = linux_nl_attr(w, LINUX_IFLA_STATS64, NULL, sizeof(s));
	if (p != NULL)
		memcpy(p, s, sizeof(s));
	linux_nl_attr(w, LINUX_IFLA_STATS, s32, sizeof(s32));
}

static void
rt_put_link(struct ifnet *ifp, void *arg)
{
	static const uint8_t zero[ETHER_ADDR_LEN];
	struct nl_writer *w = arg;
	struct linux_ifinfomsg *ifi;
	const uint32_t flags = rt_linux_ifflags(ifp);

	ifi = linux_nl_msg_begin(w, LINUX_RTM_NEWLINK, sizeof(*ifi));
	ifi->ifi_type = rt_linux_iftype(ifp);
	ifi->ifi_index = ifp->if_index;
	ifi->ifi_flags = flags;

	linux_nl_attr_str(w, LINUX_IFLA_IFNAME, ifp->if_xname);
	linux_nl_attr_u32(w, LINUX_IFLA_TXQLEN, ifp->if_snd.ifq_maxlen);
	linux_nl_attr_u8(w, LINUX_IFLA_OPERSTATE, rt_operstate(ifp));
	linux_nl_attr_u32(w, LINUX_IFLA_MTU, ifp->if_mtu);
	linux_nl_attr_u8(w, LINUX_IFLA_CARRIER,
	    (flags & LINUX_IFF_LOWER_UP) != 0);
	if (ifp->if_addrlen != 0 && ifp->if_sadl != NULL) {
		linux_nl_attr(w, LINUX_IFLA_ADDRESS, CLLADDR(ifp->if_sadl),
		    ifp->if_addrlen);
		if (ifp->if_broadcastaddr != NULL)
			linux_nl_attr(w, LINUX_IFLA_BROADCAST,
			    ifp->if_broadcastaddr, ifp->if_addrlen);
	} else if (ifp->if_flags & IFF_LOOPBACK) {
		/* Loopback has an address of zeros there. */
		linux_nl_attr(w, LINUX_IFLA_ADDRESS, zero, sizeof(zero));
		linux_nl_attr(w, LINUX_IFLA_BROADCAST, zero, sizeof(zero));
	}
	rt_put_stats(w, ifp);
	linux_nl_msg_end(w);
}

/* The families that mean "the links" and not some view of them. */
static bool
rt_link_family(uint8_t family)
{

	return family == AF_UNSPEC || family == LINUX_AF_PACKET_ ||
	    family == LINUX_AF_INET_ || family == LINUX_AF_INET6_;
}

static int
rt_dumplink(struct nl_request *nr)
{
	const struct linux_ifinfomsg *ifi = (const void *)nr->nr_data;
	const struct linux_nlattr *tb[LINUX_IFLA_COUNT];
	size_t i;
	int error;

	if (!rt_link_family(nr->nr_family))
		return EOPNOTSUPP;
	if (nr->nr_strict) {
		if (nr->nr_datalen < sizeof(*ifi))
			return EINVAL;
		if (ifi->ifi_pad != 0 || ifi->ifi_type != 0 ||
		    ifi->ifi_index != 0 || ifi->ifi_flags != 0 ||
		    ifi->ifi_change != 0)
			return EINVAL;
		error = linux_nl_parse(nr, sizeof(*ifi), tb, __arraycount(tb));
		if (error != 0)
			return error;
		for (i = 0; i < __arraycount(tb); i++) {
			if (tb[i] == NULL)
				continue;
			switch (i) {
			case LINUX_IFLA_EXT_MASK:
			case LINUX_IFLA_LINKINFO:
				/* The program filters by kind itself. */
				break;
			case LINUX_IFLA_MASTER:
				return EOPNOTSUPP;
			default:
				return EINVAL;
			}
		}
	}
	rt_foreach_if(0, rt_put_link, nr->nr_writer);
	return 0;
}

static int
rt_getlink(struct nl_request *nr)
{
	const struct linux_ifinfomsg *ifi = (const void *)nr->nr_data;
	const struct linux_nlattr *tb[LINUX_IFLA_COUNT], *name;
	char ifname[IFNAMSIZ];
	struct psref psref;
	struct ifnet *ifp;
	size_t len;
	int error, bound;
	bool found;

	if (!rt_link_family(nr->nr_family))
		return EOPNOTSUPP;
	if (nr->nr_datalen < sizeof(*ifi))
		return EINVAL;
	error = linux_nl_parse(nr, sizeof(*ifi), tb, __arraycount(tb));
	if (error != 0)
		return error;

	memset(ifname, 0, sizeof(ifname));
	name = tb[LINUX_IFLA_IFNAME] != NULL ? tb[LINUX_IFLA_IFNAME] :
	    tb[LINUX_IFLA_ALT_IFNAME];
	if (name != NULL) {
		len = strnlen(linux_nla_data(name), linux_nla_len(name));
		if (len >= sizeof(ifname))
			return tb[LINUX_IFLA_IFNAME] != NULL ? EINVAL : ENODEV;
		memcpy(ifname, linux_nla_data(name), len);
	}
	if (ifi->ifi_index <= 0 && name == NULL)
		return EINVAL;

	bound = curlwp_bind();
	ifp = ifi->ifi_index > 0 ?
	    if_get_byindex(ifi->ifi_index, &psref) : if_get(ifname, &psref);
	found = false;
	if (ifp != NULL) {
		/* if_get() also takes a number for a name. */
		if (ifi->ifi_index > 0 || strcmp(ifp->if_xname, ifname) == 0)
			found = rt_with_if(ifp, rt_put_link, nr->nr_writer);
		if_put(ifp, &psref);
	}
	curlwp_bindx(bound);
	return found ? 0 : ENODEV;
}

/*
 * Addresses.
 */

struct rt_addr {
	struct in6_addr	ra_local;	/* IPv4 in the first 4 bytes */
	struct in6_addr	ra_peer;
	struct in_addr	ra_brd;
	bool		ra_has_peer;
	bool		ra_has_brd;
	uint8_t		ra_plen;
	uint8_t		ra_scope;
	uint32_t	ra_flags;	/* as Linux has them */
	uint32_t	ra_preferred;
	uint32_t	ra_valid;
};

/* The number of leading one bits in a mask. */
static unsigned
rt_prefixlen(const uint8_t *mask, size_t len)
{
	unsigned bits = 0;
	uint8_t b;
	size_t i;

	for (i = 0; i < len; i++) {
		for (b = mask[i]; b & 0x80; b <<= 1)
			bits++;
		if (mask[i] != 0xff)
			break;
	}
	return bits;
}

static void
rt_addr_inet(const struct ifnet *ifp, struct ifaddr *ifa, struct rt_addr *ra)
{
	const struct in_ifaddr *ia = (const struct in_ifaddr *)ifa;
	const struct in_addr addr = ia->ia_addr.sin_addr;
	const uint32_t h = ntohl(addr.s_addr);
	const struct sockaddr_in *sin;

	memset(ra, 0, sizeof(*ra));
	memcpy(&ra->ra_local, &addr, sizeof(addr));
	ra->ra_plen = rt_prefixlen(
	    (const uint8_t *)&ia->ia_sockmask.sin_addr, sizeof(addr));
	if ((h >> IN_CLASSA_NSHIFT) == IN_LOOPBACKNET)
		ra->ra_scope = LINUX_RT_SCOPE_HOST;
	else if ((h & 0xffff0000) == 0xa9fe0000)	/* 169.254/16 */
		ra->ra_scope = LINUX_RT_SCOPE_LINK;

	sin = (const struct sockaddr_in *)ifa->ifa_dstaddr;
	if (sin != NULL && sin->sin_family == AF_INET) {
		if ((ifp->if_flags & IFF_POINTOPOINT) != 0 &&
		    sin->sin_addr.s_addr != INADDR_ANY &&
		    sin->sin_addr.s_addr != addr.s_addr) {
			memcpy(&ra->ra_peer, &sin->sin_addr,
			    sizeof(sin->sin_addr));
			ra->ra_has_peer = true;
		} else if ((ifp->if_flags & IFF_BROADCAST) != 0 &&
		    sin->sin_addr.s_addr != INADDR_ANY) {
			ra->ra_brd = sin->sin_addr;
			ra->ra_has_brd = true;
		}
	}

	if (ia->ia4_flags & IN_IFF_TENTATIVE)
		ra->ra_flags |= LINUX_IFA_F_TENTATIVE;
	if (ia->ia4_flags & IN_IFF_DUPLICATED)
		ra->ra_flags |= LINUX_IFA_F_DADFAILED;
	ra->ra_flags |= LINUX_IFA_F_PERMANENT;
	ra->ra_preferred = ra->ra_valid = LINUX_LIFETIME_INFINITE;
}

#ifdef INET6
/* Addresses of a link carry its index inside, here; not outside. */
static struct in6_addr
rt_in6(const struct in6_addr *a)
{
	struct in6_addr out = *a;

	(void)in6_clearscope(&out);
	return out;
}

static uint32_t
rt_lifetime_left(uint32_t lifetime, time_t end)
{

	if (lifetime == ND6_INFINITE_LIFETIME)
		return LINUX_LIFETIME_INFINITE;
	return end > time_uptime ? end - time_uptime : 0;
}

static void
rt_addr_inet6(const struct ifnet *ifp, struct ifaddr *ifa, struct rt_addr *ra)
{
	const struct in6_ifaddr *ia = (const struct in6_ifaddr *)ifa;
	const struct in6_addrlifetime *lt = &ia->ia6_lifetime;
	const struct in6_addr *addr = &ia->ia_addr.sin6_addr;

	memset(ra, 0, sizeof(*ra));
	ra->ra_local = rt_in6(addr);
	ra->ra_plen = rt_prefixlen(
	    (const uint8_t *)&ia->ia_prefixmask.sin6_addr, sizeof(*addr));
	if (IN6_IS_ADDR_LOOPBACK(addr))
		ra->ra_scope = LINUX_RT_SCOPE_HOST;
	else if (IN6_IS_ADDR_LINKLOCAL(addr))
		ra->ra_scope = LINUX_RT_SCOPE_LINK;
	else if (IN6_IS_ADDR_SITELOCAL(addr))
		ra->ra_scope = LINUX_RT_SCOPE_SITE;

	if ((ifp->if_flags & IFF_POINTOPOINT) != 0 &&
	    ia->ia_dstaddr.sin6_family == AF_INET6 &&
	    !IN6_IS_ADDR_UNSPECIFIED(&ia->ia_dstaddr.sin6_addr)) {
		ra->ra_peer = rt_in6(&ia->ia_dstaddr.sin6_addr);
		ra->ra_has_peer = true;
	}

	ra->ra_preferred = rt_lifetime_left(lt->ia6t_pltime,
	    lt->ia6t_preferred);
	ra->ra_valid = rt_lifetime_left(lt->ia6t_vltime, lt->ia6t_expire);

	if (ia->ia6_flags & IN6_IFF_TENTATIVE)
		ra->ra_flags |= LINUX_IFA_F_TENTATIVE;
	if (ia->ia6_flags & IN6_IFF_DUPLICATED)
		ra->ra_flags |= LINUX_IFA_F_DADFAILED;
	if (ia->ia6_flags & IN6_IFF_DEPRECATED || ra->ra_preferred == 0)
		ra->ra_flags |= LINUX_IFA_F_DEPRECATED;
	if (ia->ia6_flags & IN6_IFF_TEMPORARY)
		ra->ra_flags |= LINUX_IFA_F_TEMPORARY;
	if (ia->ia6_flags & IN6_IFF_NODAD)
		ra->ra_flags |= LINUX_IFA_F_NODAD;
	if (lt->ia6t_vltime == ND6_INFINITE_LIFETIME)
		ra->ra_flags |= LINUX_IFA_F_PERMANENT;
}
#endif

struct rt_addrdump {
	struct nl_writer	*ad_writer;
	int			ad_af;		/* ours */
};

static void
rt_put_addrs(struct ifnet *ifp, void *arg)
{
	const struct rt_addrdump *ad = arg;
	struct nl_writer *w = ad->ad_writer;
	const bool v4 = ad->ad_af == AF_INET;
	const size_t alen = v4 ? 4 : 16;
	struct linux_ifaddrmsg *msg;
	struct linux_ifa_cacheinfo ci;
	struct rt_addr *ra, *a;
	struct ifaddr *ifa;
	size_t size = 8, n, i;
	int s;

	for (;;) {
		ra = kmem_alloc(size * sizeof(*ra), KM_SLEEP);
		n = 0;
		s = pserialize_read_enter();
		IFADDR_READER_FOREACH(ifa, ifp) {
			if (ifa->ifa_addr->sa_family != ad->ad_af)
				continue;
			if (n < size) {
				if (v4)
					rt_addr_inet(ifp, ifa, &ra[n]);
#ifdef INET6
				else
					rt_addr_inet6(ifp, ifa, &ra[n]);
#endif
			}
			n++;
		}
		pserialize_read_exit(s);
		if (n <= size)
			break;
		kmem_free(ra, size * sizeof(*ra));
		size = n + 8;
	}

	for (i = 0; i < n; i++) {
		a = &ra[i];
		msg = linux_nl_msg_begin(w, LINUX_RTM_NEWADDR, sizeof(*msg));
		msg->ifa_family = v4 ? LINUX_AF_INET_ : LINUX_AF_INET6_;
		msg->ifa_prefixlen = a->ra_plen;
		msg->ifa_flags = a->ra_flags;
		msg->ifa_scope = a->ra_scope;
		msg->ifa_index = ifp->if_index;

		/*
		 * IFA_ADDRESS is the other end of a point-to-point link,
		 * and IFA_LOCAL our own address.
		 */
		linux_nl_attr(w, LINUX_IFA_ADDRESS,
		    a->ra_has_peer ? &a->ra_peer : &a->ra_local, alen);
		if (v4 || a->ra_has_peer)
			linux_nl_attr(w, LINUX_IFA_LOCAL, &a->ra_local, alen);
		if (a->ra_has_brd)
			linux_nl_attr(w, LINUX_IFA_BROADCAST, &a->ra_brd,
			    alen);
		if (v4)
			linux_nl_attr_str(w, LINUX_IFA_LABEL, ifp->if_xname);
		linux_nl_attr_u32(w, LINUX_IFA_FLAGS, a->ra_flags);
		memset(&ci, 0, sizeof(ci));
		ci.ifa_prefered = a->ra_preferred;
		ci.ifa_valid = a->ra_valid;
		linux_nl_attr(w, LINUX_IFA_CACHEINFO, &ci, sizeof(ci));
		linux_nl_msg_end(w);
	}
	kmem_free(ra, size * sizeof(*ra));
}

static int
rt_dumpaddr(struct nl_request *nr)
{
	const struct linux_ifaddrmsg *msg = (const void *)nr->nr_data;
	const struct linux_nlattr *tb[LINUX_IFA_COUNT];
	struct rt_addrdump ad = { .ad_writer = nr->nr_writer };
	u_int only = 0;
	size_t i;
	int error;

	if (nr->nr_family != AF_UNSPEC && nr->nr_family != LINUX_AF_INET_ &&
	    nr->nr_family != LINUX_AF_INET6_)
		return EOPNOTSUPP;
	if (nr->nr_strict) {
		if (nr->nr_datalen < sizeof(*msg))
			return EINVAL;
		if (msg->ifa_prefixlen != 0 || msg->ifa_flags != 0 ||
		    msg->ifa_scope != 0)
			return EINVAL;
		error = linux_nl_parse(nr, sizeof(*msg), tb, __arraycount(tb));
		if (error != 0)
			return error;
		for (i = 0; i < __arraycount(tb); i++) {
			if (tb[i] != NULL)
				return EINVAL;
		}
		only = msg->ifa_index;
		if (only != 0) {
			if (!rt_if_exists(only))
				return ENODEV;
			linux_nl_filtered(nr->nr_writer);
		}
	}

	if (nr->nr_family != LINUX_AF_INET6_) {
		ad.ad_af = AF_INET;
		rt_foreach_if(only, rt_put_addrs, &ad);
	}
#ifdef INET6
	if (nr->nr_family != LINUX_AF_INET_) {
		ad.ad_af = AF_INET6;
		rt_foreach_if(only, rt_put_addrs, &ad);
	}
#endif
	return 0;
}

/*
 * Routes.
 */

struct rt_route {
	uint8_t		r_family;	/* Linux's */
	uint8_t		r_plen;
	uint8_t		r_table;
	uint8_t		r_type;
	uint8_t		r_scope;
	uint8_t		r_protocol;
	bool		r_has_gw;
	bool		r_has_src;
	struct in6_addr	r_dst;		/* IPv4 in the first 4 bytes */
	struct in6_addr	r_gw;
	struct in6_addr	r_src;
	u_int		r_ifindex;
	uint32_t	r_mtu;
};

/* Copy the address of a socket address of the family af. */
static bool
rt_sockaddr_addr(const struct sockaddr *sa, int af, struct in6_addr *out)
{

	memset(out, 0, sizeof(*out));
	if (sa == NULL || sa->sa_family != af)
		return false;
	if (af == AF_INET) {
		memcpy(out, &((const struct sockaddr_in *)sa)->sin_addr,
		    sizeof(struct in_addr));
		return true;
	}
#ifdef INET6
	if (af == AF_INET6) {
		*out = rt_in6(&((const struct sockaddr_in6 *)sa)->sin6_addr);
		return true;
	}
#endif
	return false;
}

/*
 * The prefix length of a route.  The radix tree's masks are cut short
 * after their last one bit.
 */
static unsigned
rt_route_plen(const struct rtentry *rt, int af)
{
	const struct sockaddr *mask = rt_mask(rt);
	const size_t off = af == AF_INET ?
	    offsetof(struct sockaddr_in, sin_addr) :
	    offsetof(struct sockaddr_in6, sin6_addr);
	const size_t alen = af == AF_INET ? 4 : 16;

	if ((rt->rt_flags & RTF_HOST) != 0 || mask == NULL)
		return alen * 8;
	if (mask->sa_len <= off)
		return 0;
	return rt_prefixlen((const uint8_t *)mask + off,
	    MIN(alen, mask->sa_len - off));
}

/* What a routing table entry is in Linux's terms. */
static bool
rt_route_get(const struct rtentry *rt, int af, struct rt_route *r)
{
	const int flags = rt->rt_flags;
	bool multicast;

	memset(r, 0, sizeof(*r));
	if (rt->rt_ifp == NULL ||
	    !rt_sockaddr_addr(rt_getkey(rt), af, &r->r_dst))
		return false;
	r->r_family = af == AF_INET ? LINUX_AF_INET_ : LINUX_AF_INET6_;
	r->r_plen = rt_route_plen(rt, af);
	r->r_ifindex = rt->rt_ifp->if_index;
	r->r_mtu = rt->rt_rmx.rmx_mtu;
	if (flags & RTF_GATEWAY)
		r->r_has_gw = rt_sockaddr_addr(rt->rt_gateway, af, &r->r_gw);
	if (rt->rt_ifa != NULL && (flags & (RTF_REJECT | RTF_BLACKHOLE)) == 0)
		r->r_has_src = rt_sockaddr_addr(rt->rt_ifa->ifa_addr, af,
		    &r->r_src);

	multicast = af == AF_INET ?
	    IN_MULTICAST(((const struct in_addr *)&r->r_dst)->s_addr) :
	    IN6_IS_ADDR_MULTICAST(&r->r_dst);
	r->r_table = LINUX_RT_TABLE_LOCAL;
	r->r_scope = r->r_has_gw ?
	    LINUX_RT_SCOPE_UNIVERSE : LINUX_RT_SCOPE_LINK;
	if (flags & RTF_LOCAL) {
		r->r_type = LINUX_RTN_LOCAL;
		r->r_scope = LINUX_RT_SCOPE_HOST;
	} else if (flags & RTF_BROADCAST) {
		r->r_type = LINUX_RTN_BROADCAST;
	} else if (multicast) {
		r->r_type = LINUX_RTN_MULTICAST;
	} else {
		r->r_table = LINUX_RT_TABLE_MAIN;
		r->r_type = flags & RTF_REJECT ? LINUX_RTN_UNREACHABLE :
		    flags & RTF_BLACKHOLE ? LINUX_RTN_BLACKHOLE :
		    LINUX_RTN_UNICAST;
	}
	r->r_protocol = flags & RTF_DYNAMIC ? LINUX_RTPROT_REDIRECT :
	    flags & RTF_STATIC ? LINUX_RTPROT_STATIC : LINUX_RTPROT_KERNEL;
	return true;
}

static void
rt_put_route(struct nl_writer *w, const struct rt_route *r, uint32_t rtm_flags,
    bool src)
{
	const size_t alen = r->r_family == LINUX_AF_INET_ ? 4 : 16;
	struct linux_rtmsg *rtm;
	size_t nest;

	rtm = linux_nl_msg_begin(w, LINUX_RTM_NEWROUTE, sizeof(*rtm));
	rtm->rtm_family = r->r_family;
	rtm->rtm_dst_len = r->r_plen;
	rtm->rtm_table = r->r_table;
	rtm->rtm_protocol = r->r_protocol;
	rtm->rtm_scope = r->r_scope;
	rtm->rtm_type = r->r_type;
	rtm->rtm_flags = rtm_flags;

	linux_nl_attr_u32(w, LINUX_RTA_TABLE, r->r_table);
	if (r->r_plen != 0)
		linux_nl_attr(w, LINUX_RTA_DST, &r->r_dst, alen);
	if (r->r_has_gw)
		linux_nl_attr(w, LINUX_RTA_GATEWAY, &r->r_gw, alen);
	if (r->r_has_src && src)
		linux_nl_attr(w, LINUX_RTA_PREFSRC, &r->r_src, alen);
	linux_nl_attr_u32(w, LINUX_RTA_OIF, r->r_ifindex);
	if (r->r_mtu != 0) {
		nest = linux_nl_nest_begin(w, LINUX_RTA_METRICS);
		linux_nl_attr_u32(w, LINUX_RTAX_MTU, r->r_mtu);
		linux_nl_nest_end(w, nest);
	}
	linux_nl_msg_end(w);
}

struct rt_routedump {
	struct nl_writer	*rd_writer;
	/* Filters; 0 lets everything through. */
	uint32_t		rd_table;
	uint32_t		rd_oif;
	uint8_t			rd_protocol;
	uint8_t			rd_type;
};

struct rt_routecopy {
	struct rt_route		*oc_route;
	size_t			oc_size;
	size_t			oc_count;
	int			oc_af;
};

static int
rt_copy_rtentry(struct rtentry *rt, void *arg)
{
	struct rt_routecopy *oc = arg;
	struct rt_route r;

	if (!rt_route_get(rt, oc->oc_af, &r))
		return 0;
	if (oc->oc_count < oc->oc_size)
		oc->oc_route[oc->oc_count] = r;
	oc->oc_count++;
	return 0;
}

static void
rt_walk_routes(const struct rt_routedump *rd, int af)
{
	struct rt_routecopy oc;
	const struct rt_route *r;
	size_t i, size;
	int s;

	/*
	 * Writing a message may sleep, which the walk does not allow:
	 * copy what is there first, and again if it did not all fit.
	 */
	for (size = 64;; size = oc.oc_count + 64) {
		oc.oc_route = kmem_alloc(size * sizeof(*r), KM_SLEEP);
		oc.oc_size = size;
		oc.oc_count = 0;
		oc.oc_af = af;
		KERNEL_LOCK_UNLESS_NET_MPSAFE();
		s = splsoftnet();
		(void)rt_walktree(af, rt_copy_rtentry, &oc);
		splx(s);
		KERNEL_UNLOCK_UNLESS_NET_MPSAFE();
		if (oc.oc_count <= size)
			break;
		kmem_free(oc.oc_route, size * sizeof(*r));
	}

	for (i = 0; i < oc.oc_count; i++) {
		r = &oc.oc_route[i];
		if ((rd->rd_table != 0 && rd->rd_table != r->r_table) ||
		    (rd->rd_oif != 0 && rd->rd_oif != r->r_ifindex) ||
		    (rd->rd_protocol != 0 &&
		    rd->rd_protocol != r->r_protocol) ||
		    (rd->rd_type != 0 && rd->rd_type != r->r_type))
			continue;
		/* Only a route to what is on the link has a source. */
		rt_put_route(rd->rd_writer, r, 0, !r->r_has_gw);
	}
	kmem_free(oc.oc_route, size * sizeof(*r));
}

static int
rt_dumproute(struct nl_request *nr)
{
	const struct linux_rtmsg *rtm = (const void *)nr->nr_data;
	const struct linux_nlattr *tb[LINUX_RTA_COUNT];
	struct rt_routedump rd = { .rd_writer = nr->nr_writer };
	size_t i;
	int error;

	if (nr->nr_family != AF_UNSPEC && nr->nr_family != LINUX_AF_INET_ &&
	    nr->nr_family != LINUX_AF_INET6_)
		return EOPNOTSUPP;
	if (nr->nr_strict) {
		if (nr->nr_datalen < sizeof(*rtm))
			return EINVAL;
		if (rtm->rtm_dst_len != 0 || rtm->rtm_src_len != 0 ||
		    rtm->rtm_tos != 0 || rtm->rtm_scope != 0 ||
		    (rtm->rtm_flags & ~LINUX_RTM_F_CLONED) != 0)
			return EINVAL;
		error = linux_nl_parse(nr, sizeof(*rtm), tb, __arraycount(tb));
		if (error != 0)
			return error;
		for (i = 0; i < __arraycount(tb); i++) {
			if (tb[i] == NULL)
				continue;
			if ((i != LINUX_RTA_TABLE && i != LINUX_RTA_OIF) ||
			    linux_nla_len(tb[i]) != sizeof(uint32_t))
				return EINVAL;
		}
		rd.rd_table = tb[LINUX_RTA_TABLE] != NULL ?
		    linux_nla_u32(tb[LINUX_RTA_TABLE]) : rtm->rtm_table;
		if (tb[LINUX_RTA_OIF] != NULL) {
			rd.rd_oif = linux_nla_u32(tb[LINUX_RTA_OIF]);
			if (!rt_if_exists(rd.rd_oif))
				return ENODEV;
		}
		rd.rd_protocol = rtm->rtm_protocol;
		rd.rd_type = rtm->rtm_type;
		if (rd.rd_table != 0 || rd.rd_oif != 0 ||
		    rd.rd_protocol != 0 || rd.rd_type != 0)
			linux_nl_filtered(nr->nr_writer);
	}
	/* There is no cache of cloned routes to show. */
	if (nr->nr_datalen >= sizeof(*rtm) &&
	    (rtm->rtm_flags & LINUX_RTM_F_CLONED) != 0)
		return 0;

	if (nr->nr_family != LINUX_AF_INET6_)
		rt_walk_routes(&rd, AF_INET);
#ifdef INET6
	if (nr->nr_family != LINUX_AF_INET_)
		rt_walk_routes(&rd, AF_INET6);
#endif
	return 0;
}

/* The route a packet to one destination would take. */
static int
rt_getroute(struct nl_request *nr)
{
	const struct linux_rtmsg *rtm = (const void *)nr->nr_data;
	const struct linux_nlattr *tb[LINUX_RTA_COUNT];
	union {
		struct sockaddr		sa;
		struct sockaddr_in	sin;
#ifdef INET6
		struct sockaddr_in6	sin6;
#endif
	} dst;
	struct in6_addr addr;
	struct rtentry *rt;
	struct rt_route r;
	size_t alen;
	uint32_t oif = 0;
	int error, af, s;

	if (nr->nr_datalen < sizeof(*rtm))
		return EINVAL;
	switch (nr->nr_family) {
	case LINUX_AF_INET_:
		af = AF_INET;
		alen = 4;
		break;
#ifdef INET6
	case LINUX_AF_INET6_:
		af = AF_INET6;
		alen = 16;
		break;
#endif
	default:
		return EOPNOTSUPP;
	}
	error = linux_nl_parse(nr, sizeof(*rtm), tb, __arraycount(tb));
	if (error != 0)
		return error;
	/* The route for a packet from elsewhere is another question. */
	if (tb[LINUX_RTA_SRC] != NULL || tb[LINUX_RTA_IIF] != NULL)
		return EOPNOTSUPP;
	memset(&addr, 0, sizeof(addr));
	if (tb[LINUX_RTA_DST] != NULL) {
		if (linux_nla_len(tb[LINUX_RTA_DST]) != alen)
			return EINVAL;
		memcpy(&addr, linux_nla_data(tb[LINUX_RTA_DST]), alen);
	}
	if (tb[LINUX_RTA_OIF] != NULL) {
		oif = linux_nla_u32(tb[LINUX_RTA_OIF]);
		if (!rt_if_exists(oif))
			return ENODEV;
	}

	memset(&dst, 0, sizeof(dst));
	dst.sa.sa_family = af;
	if (af == AF_INET) {
		dst.sin.sin_len = sizeof(dst.sin);
		memcpy(&dst.sin.sin_addr, &addr, alen);
	}
#ifdef INET6
	else {
		dst.sin6.sin6_len = sizeof(dst.sin6);
		dst.sin6.sin6_addr = addr;
		/* An address of a link is one together with the link. */
		if (oif != 0 && (IN6_IS_ADDR_LINKLOCAL(&addr) ||
		    IN6_IS_ADDR_MC_LINKLOCAL(&addr)) && oif <= 0xffff)
			dst.sin6.sin6_addr.s6_addr16[1] = htons(oif);
	}
#endif

	KERNEL_LOCK_UNLESS_NET_MPSAFE();
	s = splsoftnet();
	rt = rtalloc1(&dst.sa, 0);
	if (rt == NULL)
		error = ENETUNREACH;
	else if (rt->rt_flags & RTF_REJECT)
		error = EHOSTUNREACH;
	else if (rt->rt_flags & RTF_BLACKHOLE)
		error = EINVAL;
	else if (!rt_route_get(rt, af, &r) ||
	    (oif != 0 && oif != r.r_ifindex))
		error = ENETUNREACH;
	if (rt != NULL)
		rt_unref(rt);
#ifdef INET6
	/*
	 * Which of the addresses IPv6 would use is its own decision, not
	 * the route's.
	 */
	if (error == 0 && af == AF_INET6) {
		struct in6_addr laddr = in6addr_any, src = in6addr_any;
		struct route ro;

		memset(&ro, 0, sizeof(ro));
		if (in6_selectsrc(&dst.sin6, NULL, NULL, &ro, &laddr, NULL,
		    NULL, &src) == 0 && !IN6_IS_ADDR_UNSPECIFIED(&src)) {
			r.r_src = rt_in6(&src);
			r.r_has_src = true;
		}
		rtcache_free(&ro);
	}
#endif
	splx(s);
	KERNEL_UNLOCK_UNLESS_NET_MPSAFE();
	if (error != 0)
		return error;

	r.r_dst = addr;
	r.r_plen = alen * 8;
	r.r_scope = LINUX_RT_SCOPE_UNIVERSE;
	rt_put_route(nr->nr_writer, &r, LINUX_RTM_F_CLONED, true);
	return 0;
}

/*
 * Neighbors.
 */

struct rt_neigh {
	struct in6_addr	n_addr;		/* IPv4 in the first 4 bytes */
	uint8_t		n_lladdr[20];
	bool		n_valid;
	uint16_t	n_state;
	uint8_t		n_flags;
};

struct rt_neighcopy {
	struct rt_neigh	*nc_neigh;
	size_t		nc_size;
	size_t		nc_count;
};

static uint16_t
rt_nud_state(const struct llentry *lle)
{

	if (lle->la_flags & LLE_STATIC)
		return LINUX_NUD_PERMANENT;
	switch (lle->ln_state) {
	case ND_LLINFO_INCOMPLETE:
		return LINUX_NUD_INCOMPLETE;
	case ND_LLINFO_REACHABLE:
		return LINUX_NUD_REACHABLE;
	case ND_LLINFO_STALE:
		return LINUX_NUD_STALE;
	case ND_LLINFO_DELAY:
		return LINUX_NUD_DELAY;
	case ND_LLINFO_PROBE:
		return LINUX_NUD_PROBE;
	case ND_LLINFO_UNREACHABLE:
	case ND_LLINFO_WAITDELETE:
		return LINUX_NUD_FAILED;
	default:
		return 0;
	}
}

static int
rt_copy_llentry(struct lltable *llt, struct llentry *lle, void *arg)
{
	struct rt_neighcopy *nc = arg;
	struct rt_neigh *n;

	if (lle->la_flags & LLE_DELETED)
		return 0;
	if (nc->nc_count < nc->nc_size) {
		n = &nc->nc_neigh[nc->nc_count];
		memset(n, 0, sizeof(*n));
		if (llt->llt_af == AF_INET)
			memcpy(&n->n_addr, &lle->r_l3addr.addr4,
			    sizeof(lle->r_l3addr.addr4));
#ifdef INET6
		else
			n->n_addr = rt_in6(&lle->r_l3addr.addr6);
#endif
		n->n_valid = (lle->la_flags & LLE_VALID) != 0;
		if (n->n_valid)
			memcpy(n->n_lladdr, &lle->ll_addr, sizeof(n->n_lladdr));
		n->n_state = rt_nud_state(lle);
		if (lle->la_flags & LLE_PUB)
			n->n_flags |= LINUX_NTF_PROXY;
		if (llt->llt_af == AF_INET6 && lle->ln_router)
			n->n_flags |= LINUX_NTF_ROUTER;
	}
	nc->nc_count++;
	return 0;
}

struct rt_neighdump {
	struct nl_writer	*nd_writer;
	int			nd_af;		/* ours */
};

static struct lltable *
rt_lltable(struct ifnet *ifp, int af)
{

	if (ifp->if_afdata[af] == NULL)
		return NULL;
	if (af == AF_INET)
		return LLTABLE(ifp);
#ifdef INET6
	return LLTABLE6(ifp);
#else
	return NULL;
#endif
}

static void
rt_put_neighbors(struct ifnet *ifp, void *arg)
{
	const struct rt_neighdump *nd = arg;
	struct nl_writer *w = nd->nd_writer;
	const bool v4 = nd->nd_af == AF_INET;
	struct rt_neighcopy nc;
	struct linux_ndmsg *ndm;
	const struct rt_neigh *n;
	struct lltable *llt;
	size_t i, size;

	/* Loopback has no neighbors to speak of. */
	if (ifp->if_flags & IFF_LOOPBACK)
		return;
	llt = rt_lltable(ifp, nd->nd_af);
	if (llt == NULL)
		return;

	for (size = 16;; size = nc.nc_count + 16) {
		nc.nc_neigh = kmem_alloc(size * sizeof(*n), KM_SLEEP);
		nc.nc_size = size;
		nc.nc_count = 0;
		IF_AFDATA_RLOCK(ifp);
		(void)lltable_foreach_lle(llt, rt_copy_llentry, &nc);
		IF_AFDATA_RUNLOCK(ifp);
		if (nc.nc_count <= size)
			break;
		kmem_free(nc.nc_neigh, size * sizeof(*n));
	}

	for (i = 0; i < nc.nc_count; i++) {
		n = &nc.nc_neigh[i];
		ndm = linux_nl_msg_begin(w, LINUX_RTM_NEWNEIGH, sizeof(*ndm));
		ndm->ndm_family = v4 ? LINUX_AF_INET_ : LINUX_AF_INET6_;
		ndm->ndm_ifindex = ifp->if_index;
		ndm->ndm_state = n->n_state;
		ndm->ndm_flags = n->n_flags;
		ndm->ndm_type = LINUX_RTN_UNICAST;
		linux_nl_attr(w, LINUX_NDA_DST, &n->n_addr, v4 ? 4 : 16);
		if (n->n_valid && ifp->if_addrlen != 0 &&
		    ifp->if_addrlen <= sizeof(n->n_lladdr))
			linux_nl_attr(w, LINUX_NDA_LLADDR, n->n_lladdr,
			    ifp->if_addrlen);
		linux_nl_msg_end(w);
	}
	kmem_free(nc.nc_neigh, size * sizeof(*n));
}

static int
rt_dumpneigh(struct nl_request *nr)
{
	const struct linux_ndmsg *ndm = (const void *)nr->nr_data;
	const struct linux_nlattr *tb[LINUX_NDA_COUNT];
	struct rt_neighdump nd = { .nd_writer = nr->nr_writer };
	u_int only = 0;
	size_t i;
	int error;

	if (nr->nr_family != AF_UNSPEC && nr->nr_family != LINUX_AF_INET_ &&
	    nr->nr_family != LINUX_AF_INET6_)
		return EOPNOTSUPP;
	if (nr->nr_strict) {
		if (nr->nr_datalen < sizeof(*ndm))
			return EINVAL;
		if (ndm->ndm_pad1 != 0 || ndm->ndm_pad2 != 0 ||
		    ndm->ndm_ifindex != 0 || ndm->ndm_state != 0 ||
		    ndm->ndm_flags != 0 || ndm->ndm_type != 0)
			return EINVAL;
		error = linux_nl_parse(nr, sizeof(*ndm), tb, __arraycount(tb));
		if (error != 0)
			return error;
		for (i = 0; i < __arraycount(tb); i++) {
			if (tb[i] == NULL)
				continue;
			if (i == LINUX_NDA_MASTER)
				return EOPNOTSUPP;
			if (i != LINUX_NDA_IFINDEX ||
			    linux_nla_len(tb[i]) != sizeof(uint32_t))
				return EINVAL;
		}
		if (tb[LINUX_NDA_IFINDEX] != NULL) {
			/* As Linux: none for one that is not there. */
			only = linux_nla_u32(tb[LINUX_NDA_IFINDEX]);
			linux_nl_filtered(nr->nr_writer);
		}
	}

	if (nr->nr_family != LINUX_AF_INET6_) {
		nd.nd_af = AF_INET;
		rt_foreach_if(only, rt_put_neighbors, &nd);
	}
#ifdef INET6
	if (nr->nr_family != LINUX_AF_INET_) {
		nd.nd_af = AF_INET6;
		rt_foreach_if(only, rt_put_neighbors, &nd);
	}
#endif
	return 0;
}

static const struct nl_handler rtnetlink_handlers[] = {
	{ LINUX_RTM_GETLINK,	rt_getlink,	rt_dumplink },
	{ LINUX_RTM_GETADDR,	NULL,		rt_dumpaddr },
	{ LINUX_RTM_GETROUTE,	rt_getroute,	rt_dumproute },
	{ LINUX_RTM_GETNEIGH,	NULL,		rt_dumpneigh },
};

const struct nl_family linux_rtnetlink_family = {
	.nf_protocol	= LINUX_NETLINK_ROUTE,
	.nf_maxtype	= LINUX_RTM_MAX,
	.nf_handlers	= rtnetlink_handlers,
	.nf_nhandlers	= __arraycount(rtnetlink_handlers),
};
