/*
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * /proc/net of a Linux mount: interfaces, IPv4 routes and IPv6 addresses
 * in Linux's format, which programs read to learn what there is (libdnet,
 * and with it nmap, finds interfaces in "dev").
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#if defined(_KERNEL_OPT)
#include "opt_inet.h"
#include "opt_net_mpsafe.h"
#endif

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kmem.h>
#include <sys/lwp.h>
#include <sys/proc.h>
#include <sys/psref.h>
#include <sys/pserialize.h>
#include <sys/socket.h>
#include <sys/vnode.h>

#include <net/if.h>
#include <net/route.h>

#include <netinet/in.h>
#include <netinet/in_var.h>
#ifdef INET6
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>
#include <netinet6/scope6_var.h>
#endif

#include <miscfs/procfs/procfs.h>

/* Flags of a route and of an IPv6 address, Linux's numbers. */
#define	LINUX_RTF_UP		0x0001
#define	LINUX_RTF_GATEWAY	0x0002
#define	LINUX_RTF_HOST		0x0004
#define	LINUX_RTF_REJECT	0x0200
#define	LINUX_IFA_F_TEMPORARY	0x01
#define	LINUX_IFA_F_NODAD	0x02
#define	LINUX_IFA_F_DADFAILED	0x08
#define	LINUX_IFA_F_DEPRECATED	0x20
#define	LINUX_IFA_F_TENTATIVE	0x40
#define	LINUX_IFA_F_PERMANENT	0x80

/* A file longer than this ends early. */
#define	PN_MAXSIZE		(1024 * 1024)

/* Text as far as it fits; len counts what did not, too. */
struct pn_buf {
	char	*pb_buf;
	size_t	pb_size;
	size_t	pb_len;
};

static void __printflike(2, 3)
pn_printf(struct pn_buf *pb, const char *fmt, ...)
{
	const size_t off = MIN(pb->pb_len, pb->pb_size);
	va_list ap;

	va_start(ap, fmt);
	pb->pb_len += vsnprintf(pb->pb_buf + off, pb->pb_size - off, fmt, ap);
	va_end(ap);
}

static void
pn_dev(struct pn_buf *pb)
{
	struct ifnet *ifp;
	struct if_data ifi;
	struct psref psref;
	int bound, s;

	pn_printf(pb, "Inter-|   Receive                            "
	    "                    |  Transmit\n"
	    " face |bytes    packets errs drop fifo frame compressed "
	    "multicast|bytes    packets errs drop fifo colls carrier "
	    "compressed\n");

	bound = curlwp_bind();
	s = pserialize_read_enter();
	IFNET_READER_FOREACH(ifp) {
		if_acquire(ifp, &psref);
		pserialize_read_exit(s);

		/* Adding up the counters of the CPUs may sleep. */
		if_export_if_data(ifp, &ifi, false);
		pn_printf(pb, "%6s: %7" PRIu64 " %7" PRIu64 " %4" PRIu64
		    " %4" PRIu64 "    0     0          0 %9" PRIu64
		    " %8" PRIu64 " %7" PRIu64 " %4" PRIu64 "    0    0 %5"
		    PRIu64 "       0          0\n",
		    ifp->if_xname, ifi.ifi_ibytes, ifi.ifi_ipackets,
		    ifi.ifi_ierrors, ifi.ifi_iqdrops, ifi.ifi_imcasts,
		    ifi.ifi_obytes, ifi.ifi_opackets, ifi.ifi_oerrors,
		    ifi.ifi_collisions);

		s = pserialize_read_enter();
		if_release(ifp, &psref);
	}
	pserialize_read_exit(s);
	curlwp_bindx(bound);
}

#ifdef INET
/* The address in sa, in the byte order of the wire. */
static bool
pn_in_addr(const struct sockaddr *sa, uint32_t *addrp)
{

	if (sa == NULL || sa->sa_family != AF_INET)
		return false;
	*addrp = satocsin(sa)->sin_addr.s_addr;
	return true;
}

/* The radix tree cuts masks short after their last one bit. */
static uint32_t
pn_in_mask(const struct rtentry *rt)
{
	const struct sockaddr *sa = rt_mask(rt);
	const size_t off = offsetof(struct sockaddr_in, sin_addr);
	uint32_t mask = 0;

	if ((rt->rt_flags & RTF_HOST) != 0 || sa == NULL)
		return 0xffffffff;
	if (sa->sa_len > off)
		memcpy(&mask, (const char *)sa + off,
		    MIN(sizeof(mask), sa->sa_len - off));
	return mask;
}

/* A line of the route file, if the route is one of Linux's main table. */
static int
pn_route_entry(struct rtentry *rt, void *arg)
{
	struct pn_buf *pb = arg;
	const int flags = rt->rt_flags;
	uint32_t dst, gw = 0;
	u_int lflags = LINUX_RTF_UP;
	char line[128];

	if (rt->rt_ifp == NULL || (flags & (RTF_LOCAL | RTF_BROADCAST)) != 0 ||
	    !pn_in_addr(rt_getkey(rt), &dst) || IN_MULTICAST(dst))
		return 0;
	if ((flags & RTF_GATEWAY) != 0 && pn_in_addr(rt->rt_gateway, &gw))
		lflags |= LINUX_RTF_GATEWAY;
	if ((flags & RTF_HOST) != 0)
		lflags |= LINUX_RTF_HOST;
	if ((flags & RTF_REJECT) != 0)
		lflags |= LINUX_RTF_REJECT;

	/* The numbers are the addresses as this machine loads them. */
	snprintf(line, sizeof(line),
	    "%s\t%08X\t%08X\t%04X\t0\t0\t0\t%08X\t%u\t0\t0",
	    (flags & (RTF_REJECT | RTF_BLACKHOLE)) != 0 ?
	    "*" : rt->rt_ifp->if_xname,
	    dst, gw, lflags, pn_in_mask(rt), (u_int)rt->rt_rmx.rmx_mtu);
	pn_printf(pb, "%-127s\n", line);
	return 0;
}
#endif /* INET */

static void
pn_route(struct pn_buf *pb)
{

	pn_printf(pb, "%-127s\n", "Iface\tDestination\tGateway \tFlags\t"
	    "RefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT");
#ifdef INET
	int s;

	KERNEL_LOCK_UNLESS_NET_MPSAFE();
	s = splsoftnet();
	(void)rt_walktree(AF_INET, pn_route_entry, pb);
	splx(s);
	KERNEL_UNLOCK_UNLESS_NET_MPSAFE();
#endif
}

#ifdef INET6
static void
pn_in6_address(struct pn_buf *pb, const struct ifnet *ifp,
    const struct in6_ifaddr *ia)
{
	struct in6_addr addr = ia->ia_addr.sin6_addr;
	struct in6_addr mask = ia->ia_prefixmask.sin6_addr;
	u_int scope = 0, flags = 0;

	if (IN6_IS_ADDR_LOOPBACK(&addr))
		scope = 0x10;
	else if (IN6_IS_ADDR_LINKLOCAL(&addr))
		scope = 0x20;
	else if (IN6_IS_ADDR_SITELOCAL(&addr))
		scope = 0x40;
	/* The interface's index is kept inside a link-local address. */
	in6_clearscope(&addr);

	if ((ia->ia6_flags & IN6_IFF_TENTATIVE) != 0)
		flags |= LINUX_IFA_F_TENTATIVE;
	if ((ia->ia6_flags & IN6_IFF_DUPLICATED) != 0)
		flags |= LINUX_IFA_F_DADFAILED;
	if ((ia->ia6_flags & IN6_IFF_DEPRECATED) != 0)
		flags |= LINUX_IFA_F_DEPRECATED;
	if ((ia->ia6_flags & IN6_IFF_TEMPORARY) != 0)
		flags |= LINUX_IFA_F_TEMPORARY;
	if ((ia->ia6_flags & IN6_IFF_NODAD) != 0)
		flags |= LINUX_IFA_F_NODAD;
	if (ia->ia6_lifetime.ia6t_vltime == ND6_INFINITE_LIFETIME)
		flags |= LINUX_IFA_F_PERMANENT;

	pn_printf(pb, "%08x%08x%08x%08x %02x %02x %02x %02x %8s\n",
	    ntohl(addr.s6_addr32[0]), ntohl(addr.s6_addr32[1]),
	    ntohl(addr.s6_addr32[2]), ntohl(addr.s6_addr32[3]),
	    ifp->if_index, in6_mask2len(&mask, NULL), scope, flags,
	    ifp->if_xname);
}
#endif /* INET6 */

static void
pn_if_inet6(struct pn_buf *pb)
{
#ifdef INET6
	const struct ifnet *ifp;
	const struct ifaddr *ifa;
	int s;

	s = pserialize_read_enter();
	IFNET_READER_FOREACH(ifp) {
		IFADDR_READER_FOREACH(ifa, ifp) {
			if (ifa->ifa_addr->sa_family != AF_INET6)
				continue;
			pn_in6_address(pb, ifp,
			    (const struct in6_ifaddr *)ifa);
		}
	}
	pserialize_read_exit(s);
#endif
}

int
procfs_donet(struct lwp *curl, struct proc *p, struct pfsnode *pfs,
    struct uio *uio)
{
	void (*gen)(struct pn_buf *);
	struct pn_buf pb;
	int error;

	switch (pfs->pfs_type) {
	case PFSnetdev:
		gen = pn_dev;
		break;
	case PFSnetif_inet6:
		gen = pn_if_inet6;
		break;
	case PFSnetroute:
		gen = pn_route;
		break;
	default:
		return EINVAL;
	}
	if (uio->uio_rw != UIO_READ)
		return EOPNOTSUPP;

	for (pb.pb_size = PAGE_SIZE;;
	    pb.pb_size = MIN(PN_MAXSIZE, pb.pb_len + PAGE_SIZE)) {
		pb.pb_buf = kmem_alloc(pb.pb_size, KM_SLEEP);
		pb.pb_len = 0;
		(*gen)(&pb);
		if (pb.pb_len < pb.pb_size || pb.pb_size == PN_MAXSIZE)
			break;
		kmem_free(pb.pb_buf, pb.pb_size);
	}
	if (pb.pb_len >= pb.pb_size) {
		/* Keep whole lines. */
		for (pb.pb_len = pb.pb_size - 1;
		    pb.pb_len > 0 && pb.pb_buf[pb.pb_len - 1] != '\n';
		    pb.pb_len--)
			continue;
	}
	error = uiomove_frombuf(pb.pb_buf, pb.pb_len, uio);
	kmem_free(pb.pb_buf, pb.pb_size);
	return error;
}
