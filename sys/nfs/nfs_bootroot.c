/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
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
 * A diskless root that outlives its network interface.
 *
 * The root is identified by what it is: the NFS server and the export
 * (nd_root).  The interface that reaches the server is its path, set up
 * by nfs_boot_init() with an address, a netmask, an MTU and a default
 * route.  When that interface detaches -- a USB adapter unplugged or
 * reset, a driver's watchdog re-enumerating its device -- the path is
 * lost: the address and the routes go with the interface, and an
 * interface that attaches again is a new one, without them.  The root
 * itself holds: it is a hard mount, whose RPCs are retransmitted until
 * a reply comes, and NFSv3 keeps every write the server acknowledged as
 * unstable until a COMMIT with an unchanged write verifier covers it
 * (the client resends them otherwise), so nothing is lost and nothing
 * fails while no path is usable.  What is missing is the path.
 *
 * So the setup is recorded when the root is mounted, and while the
 * path is lost the kernel looks for an interface with the same link
 * address (the path's identity) and gives it the recorded setup: the
 * interface up, the MTU, the address and netmask, the default route.
 * The RPCs in flight then get their replies and the root goes on.
 *
 * Who configures what.  The kernel sets the path up only while it is
 * lost, and only on an interface without an address of the server's
 * family (a link-local one does not count): one that userland has
 * configured (dhcpcd, ifconfig) is taken as the path as it
 * is.  Setting up only adds (an address, a route that is not there yet);
 * it never removes what anyone else configured.
 *
 * Finding the interface.  The hook that tells of an attaching interface
 * runs in if_initialize(), before the interface has an index or a link
 * address, so it only starts a search; the search runs in a thread,
 * soon after an attach and then at intervals that double, while the path
 * is lost.  A detach is told by the same hook, with the index still
 * valid, after the interface has left the index table.
 *
 * Other paths.  The functions nfs_bootroot_path_lost() and
 * nfs_bootroot_path_take() are the hooks for a policy that brings the
 * root back over another interface that reaches the server: a lagg(4)
 * in failover mode, or a second interface on the same network.  The
 * path events and their counts are kept in a struct storpath, shared
 * with the disk layer that will hold I/O for disks (Roadmap K16).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#ifdef _KERNEL_OPT
#include "opt_inet.h"
#endif

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/callout.h>
#include <sys/device.h>
#include <sys/ioctl.h>
#include <sys/lwp.h>
#include <sys/mount.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/psref.h>
#include <sys/pserialize.h>
#include <sys/socket.h>
#include <sys/socketvar.h>
#include <sys/storpath.h>
#include <sys/sysctl.h>
#include <sys/workqueue.h>

#include <net/if.h>
#include <net/if_dl.h>
#include <net/pfil.h>
#include <net/route.h>

#include <netinet/in.h>
#include <netinet/in_var.h>
#ifdef INET6
#include <netinet6/in6_var.h>
#endif

#include <nfs/rpcv2.h>
#include <nfs/nfsproto.h>
#include <nfs/nfs.h>
#include <nfs/nfsmount.h>
#include <nfs/nfsdiskless.h>

#define	NFSBR_SCAN_MIN_MS	250	/* first look after a loss or attach */
#define	NFSBR_SCAN_MAX_MS	8000	/* longest interval between looks */
#define	NFSBR_LINKWAIT_MAX	30	/* seconds, as nfs_boot_linkwait() */
#define	NFSBR_LINKWAIT_NOSTATE	3	/* seconds, link state unknown */
#define	NFSBR_MIN_MTU		576

static struct {
	kmutex_t	lock;
	bool		recorded;

	/* The target: what the root is.  */
	struct sockaddr_storage server;
	char		host[MNAMELEN];		/* server:path */
	struct storpath	sp;

	/* The path as nfs_boot_init() set it up.  */
	uint8_t		lladdr[32];
	u_int		lladdrlen;
	char		xname[IFNAMSIZ];	/* its name now */
	u_int		ifindex;		/* 0 while lost */
	const struct ifnet *ifp;		/* identity only, never used */
	struct in_addr	myip, mask, gwip;	/* IPv4 */
	int		mtu;

	/* Looking for its return.  */
	struct workqueue *wq;
	struct work	work;
	bool		queued;
	callout_t	scan;
	u_int		interval_ms;
	int		enable;			/* vfs.nfs.root.reattach */
} nbr;

static void	nfs_bootroot_ifhook(void *, unsigned long, void *);
static void	nfs_bootroot_kick(void *);
static void	nfs_bootroot_work(struct work *, void *);
static void	nfs_bootroot_sysctl(void);
static bool	nfs_bootroot_hasaddr(struct ifnet *);

static u_int
nfs_bootroot_prefixlen(struct in_addr mask)
{

	return popcount32(mask.s_addr);
}

static void
nfs_bootroot_fmt(char *buf, size_t len, const char *what)
{
	const uint8_t *a = (const uint8_t *)&nbr.myip.s_addr;

#ifdef INET6
	struct in6_aliasreq ifra;
	char ip6buf[INET6_ADDRSTRLEN];

	if (nbr.server.ss_family == AF_INET6) {
		snprintf(buf, len, "%s %s", nfs_boot6_aliasreq(&ifra, "") ?
		    IN6_PRINT(ip6buf, &ifra.ifra_addr.sin6_addr) :
		    "link-local", what);
		return;
	}
#endif
	snprintf(buf, len, "%u.%u.%u.%u/%u %s", a[0], a[1], a[2], a[3],
	    nfs_bootroot_prefixlen(nbr.mask), what);
}

/*
 * Called by nfs_mountroot() once the root is mounted: record what the
 * root is and how its path was set up, and start watching the path.
 */
void
nfs_bootroot_record(const struct nfs_diskless *nd)
{
	struct ifnet *ifp = nd->nd_ifp;
	const struct sockaddr_dl *sdl = ifp->if_sadl;
	int error;

	if (nbr.recorded)
		return;
	if (sdl == NULL || sdl->sdl_alen == 0 ||
	    sdl->sdl_alen > sizeof(nbr.lladdr)) {
		printf("nfs_boot: %s has no link address; a lost path "
		    "will not be set up again\n", ifp->if_xname);
		return;
	}

	mutex_init(&nbr.lock, MUTEX_DEFAULT, IPL_NONE);
	memcpy(nbr.lladdr, CLLADDR(sdl), sdl->sdl_alen);
	nbr.lladdrlen = sdl->sdl_alen;
	strlcpy(nbr.xname, ifp->if_xname, sizeof(nbr.xname));
	nbr.ifindex = ifp->if_index;
	nbr.ifp = ifp;
	nbr.myip = nd->nd_myip;
	nbr.mask = nd->nd_mask;
	nbr.gwip = nd->nd_gwip;
	nbr.mtu = nd->nd_mtu;
	nbr.server = nd->nd_root.ndm_saddr;
	strlcpy(nbr.host, nd->nd_root.ndm_host, sizeof(nbr.host));
	storpath_init(&nbr.sp, "nfs root", 1, 0);	/* hard mount: forever */

	error = workqueue_create(&nbr.wq, "nfsroot", nfs_bootroot_work, NULL,
	    PRI_NONE, IPL_NONE, WQ_MPSAFE);
	if (error) {
		printf("nfs_boot: no thread to set a lost path up again "
		    "(error %d)\n", error);
		mutex_destroy(&nbr.lock);
		return;
	}
	callout_init(&nbr.scan, CALLOUT_MPSAFE);
	callout_setfunc(&nbr.scan, nfs_bootroot_kick, NULL);
	nbr.enable = 1;
	nbr.recorded = true;

	error = pfil_add_ihook(nfs_bootroot_ifhook, NULL, PFIL_IFNET, if_pfil);
	if (error)
		printf("nfs_boot: cannot watch interfaces (error %d)\n",
		    error);
	nfs_bootroot_sysctl();
}

/* Look again in ms milliseconds; nbr.lock held.  */
static void
nfs_bootroot_schedule(u_int ms)
{

	KASSERT(mutex_owned(&nbr.lock));
	nbr.interval_ms = ms;
	callout_schedule(&nbr.scan, MAX(1, mstohz(ms)));
}

/*
 * The root's path went away: ifp was carrying it.  Called by the
 * interface hook on a detach, and by a policy that takes the path away
 * from an interface still attached.
 */
void
nfs_bootroot_path_lost(struct ifnet *ifp)
{

	if (!nbr.recorded)
		return;
	mutex_enter(&nbr.lock);
	/*
	 * The index of a detaching interface is free before this hook
	 * runs, so a new interface may already have it; the old one is
	 * not freed before the hook, so index and pointer together are
	 * its own.
	 */
	if (nbr.ifindex != 0 && ifp->if_index == nbr.ifindex &&
	    ifp == nbr.ifp) {
		nbr.ifindex = 0;
		nbr.ifp = NULL;
		storpath_lost(&nbr.sp, ifp->if_xname);
		if (nbr.enable)
			nfs_bootroot_schedule(NFSBR_SCAN_MIN_MS);
	}
	mutex_exit(&nbr.lock);
}

static void
nfs_bootroot_ifhook(void *arg, unsigned long cmd, void *arg2)
{
	struct ifnet *ifp = arg2;

	switch (cmd) {
	case PFIL_IFNET_DETACH:
		nfs_bootroot_path_lost(ifp);
		break;
	case PFIL_IFNET_ATTACH:
		/* No index or link address yet: look soon.  */
		mutex_enter(&nbr.lock);
		if (nbr.ifindex == 0 && nbr.enable)
			nfs_bootroot_schedule(NFSBR_SCAN_MIN_MS);
		mutex_exit(&nbr.lock);
		break;
	}
}

static void
nfs_bootroot_kick(void *arg)
{

	mutex_enter(&nbr.lock);
	if (!nbr.queued && nbr.ifindex == 0) {
		nbr.queued = true;
		workqueue_enqueue(nbr.wq, &nbr.work, NULL);
	}
	mutex_exit(&nbr.lock);
}

/*
 * Find the attached interface with the path's link address.  Returns its
 * index (0: none), its name, and whether it has an address.
 */
static u_int
nfs_bootroot_find(char *xname, bool *hasaddr)
{
	struct ifnet *ifp;
	struct psref psref;
	u_int idx = 0;
	int s, bound;

	bound = curlwp_bind();
	s = pserialize_read_enter();
	IFNET_READER_FOREACH(ifp) {
		const struct sockaddr_dl *sdl = ifp->if_sadl;

		if (sdl == NULL || sdl->sdl_alen != nbr.lladdrlen ||
		    memcmp(CLLADDR(sdl), nbr.lladdr, nbr.lladdrlen) != 0 ||
		    if_is_deactivated(ifp))
			continue;
		if_acquire(ifp, &psref);
		idx = ifp->if_index;
		break;
	}
	pserialize_read_exit(s);
	if (idx != 0) {
		strlcpy(xname, ifp->if_xname, IFNAMSIZ);
		*hasaddr = nfs_bootroot_hasaddr(ifp);
		if_put(ifp, &psref);
	}
	curlwp_bindx(bound);
	return idx;
}

/*
 * Whether ifp is still the path's interface: not detaching, at index
 * idx, and either the interface a caller named (want) or, for the
 * search, one with the path's link address (an index or a name can be
 * given to another interface).
 */
static bool
nfs_bootroot_same(const struct ifnet *ifp, u_int idx,
    const struct ifnet *want)
{
	const struct sockaddr_dl *sdl;

	if (if_is_deactivated(ifp) || ifp->if_index != idx)
		return false;
	if (want != NULL)
		return ifp == want;
	sdl = ifp->if_sadl;
	return sdl != NULL && sdl->sdl_alen == nbr.lladdrlen &&
	    memcmp(CLLADDR(sdl), nbr.lladdr, nbr.lladdrlen) == 0;
}

/* The interface with index idx if it is still the path's, else NULL.  */
static const struct ifnet *
nfs_bootroot_present(u_int idx, const struct ifnet *want)
{
	const struct ifnet *ifp;
	int s;

	s = pserialize_read_enter();
	ifp = if_byindex(idx);
	if (ifp != NULL && !nfs_bootroot_same(ifp, idx, want))
		ifp = NULL;
	pserialize_read_exit(s);
	return ifp;
}

/*
 * Whether ifp has an address to reach the server from: any for IPv4.
 * For IPv6 it has to be the root's, for an interface has several, and
 * the server may not know the others; one more does no harm.
 */
static bool
nfs_bootroot_hasaddr(struct ifnet *ifp)
{
	struct ifaddr *ifa;
	bool has = false;
	int s;
#ifdef INET6
	struct in6_aliasreq ifra;
	const bool isroot6 = nfs_boot6_aliasreq(&ifra, "");
#endif

	s = pserialize_read_enter();
	IFADDR_READER_FOREACH(ifa, ifp) {
		if (ifa->ifa_addr->sa_family != nbr.server.ss_family)
			continue;
#ifdef INET6
		if (ifa->ifa_addr->sa_family == AF_INET6 &&
		    (!isroot6 || !IN6_ARE_ADDR_EQUAL(IFA_IN6(ifa),
		    &ifra.ifra_addr.sin6_addr)))
			continue;
#endif
		has = true;
		break;
	}
	pserialize_read_exit(s);
	return has;
}

/* Wait for the link of interface idx, as nfs_boot_linkwait() does.  */
static void
nfs_bootroot_linkwait(u_int idx)
{
	const int step = MAX(1, hz / 20);
	struct ifnet *ifp;
	struct psref psref;
	int waited = 0, state, bound;

	for (;;) {
		bound = curlwp_bind();
		ifp = if_get_byindex(idx, &psref);
		if (ifp == NULL) {
			curlwp_bindx(bound);
			return;			/* gone again */
		}
		state = ifp->if_link_state;
		if_put(ifp, &psref);
		curlwp_bindx(bound);
		if (state == LINK_STATE_UP ||
		    (state == LINK_STATE_UNKNOWN &&
		     waited >= NFSBR_LINKWAIT_NOSTATE * hz) ||
		    waited >= NFSBR_LINKWAIT_MAX * hz)
			return;
		kpause("nfsbrlk", false, step, NULL);
		waited += step;
	}
}

/*
 * Give interface idx the recorded setup of the root's path.  Only adds:
 * the interface up, the MTU, the address, the default route (EEXIST is
 * fine).  Each step works on the interface itself, held only for that
 * step (the link wait can be long, and a detach waits for holders), and
 * looks first, under the interface's ioctl lock, whether it is still
 * the path's and still without an address: between the steps it
 * can go and another interface take its name or index, and userland
 * (dhcpcd) can configure it.  EALREADY: userland configured it meanwhile.
 */
static int
nfs_bootroot_setup(u_int idx, const struct ifnet *want)
{
	struct socket *so;
	struct ifnet *ifp;
	struct psref psref;
	struct ifreq ifr;
	struct in_aliasreq ifra;
#ifdef INET6
	struct in6_aliasreq ifra6;
#endif
	int error, bound;

	error = socreate(nbr.server.ss_family, &so, SOCK_DGRAM, 0, curlwp,
	    NULL);
	if (error)
		return error;
	bound = curlwp_bind();

	ifp = if_get_byindex(idx, &psref);
	if (ifp == NULL) {
		curlwp_bindx(bound);
		error = ENXIO;
		goto out;
	}
	KERNEL_LOCK_UNLESS_IFP_MPSAFE(ifp);
	IFNET_LOCK(ifp);
	if (!nfs_bootroot_same(ifp, idx, want))
		error = ENXIO;
	else if (nfs_bootroot_hasaddr(ifp))
		error = EALREADY;
	else if ((ifp->if_flags & IFF_UP) == 0)
		error = if_flags_set(ifp, ifp->if_flags | IFF_UP);
	if (error == 0 && nbr.mtu >= NFSBR_MIN_MTU && ifp->if_mtu != nbr.mtu) {
		memset(&ifr, 0, sizeof(ifr));
		strlcpy(ifr.ifr_name, ifp->if_xname, sizeof(ifr.ifr_name));
		ifr.ifr_mtu = nbr.mtu;
		(void)if_ioctl(ifp, SIOCSIFMTU, &ifr);
	}
	IFNET_UNLOCK(ifp);
	KERNEL_UNLOCK_UNLESS_IFP_MPSAFE(ifp);
	if_put(ifp, &psref);
	curlwp_bindx(bound);
	if (error)
		goto out;

	nfs_bootroot_linkwait(idx);

	bound = curlwp_bind();
	ifp = if_get_byindex(idx, &psref);
	if (ifp == NULL) {
		curlwp_bindx(bound);
		error = ENXIO;
		goto out;
	}
	memset(&ifra, 0, sizeof(ifra));
	strlcpy(ifra.ifra_name, ifp->if_xname, sizeof(ifra.ifra_name));
	ifra.ifra_addr.sin_len = sizeof(ifra.ifra_addr);
	ifra.ifra_addr.sin_family = AF_INET;
	ifra.ifra_addr.sin_addr = nbr.myip;
	if (nbr.mask.s_addr != INADDR_ANY) {
		ifra.ifra_mask.sin_len = sizeof(ifra.ifra_mask);
		ifra.ifra_mask.sin_family = AF_INET;
		ifra.ifra_mask.sin_addr = nbr.mask;
	}
	/* The locks and their order as for an ioctl (doifioctl).  */
	KERNEL_LOCK_UNLESS_IFP_MPSAFE(ifp);
	IFNET_LOCK(ifp);
	if (!nfs_bootroot_same(ifp, idx, want))
		error = ENXIO;
	else if (nfs_bootroot_hasaddr(ifp))
		error = EALREADY;
#ifdef INET6
	else if (nbr.server.ss_family == AF_INET6) {
		/* None to add if the link-local one is all we use.  */
		if (nfs_boot6_aliasreq(&ifra6, ifp->if_xname)) {
			KERNEL_LOCK_IF_IFP_MPSAFE(ifp);
			error = in6_control(so, SIOCAIFADDR_IN6, &ifra6, ifp);
			KERNEL_UNLOCK_IF_IFP_MPSAFE(ifp);
		}
	}
#endif
	else {
		KERNEL_LOCK_IF_IFP_MPSAFE(ifp);
		error = in_control(so, SIOCAIFADDR, &ifra, ifp);
		KERNEL_UNLOCK_IF_IFP_MPSAFE(ifp);
	}
	IFNET_UNLOCK(ifp);
	KERNEL_UNLOCK_UNLESS_IFP_MPSAFE(ifp);
	/*
	 * The route follows the address: through this interface while
	 * it has it (a detach takes the address away first).
	 */
	if (error == 0 && !if_is_deactivated(ifp)) {
#ifdef INET6
		if (nbr.server.ss_family == AF_INET6)
			nfs_boot6_routes(ifp, RTM_ADD);
		else
#endif
		if (nbr.gwip.s_addr != INADDR_ANY)
			nfs_boot_defrt(&nbr.gwip);
	}
	if_put(ifp, &psref);
	curlwp_bindx(bound);
out:
	soclose(so);
	return error;
}

/*
 * Make interface idx the root's path: the interface want, or for the
 * search (want NULL) the one with the path's link address.  With
 * configure, give it the recorded setup first (the same address on
 * another interface: a policy's choice); without, or when userland gave
 * it an address meanwhile, take it as it is configured.  For a
 * policy that brings the root back over another interface; the search
 * below calls the same steps for the interface that returns.
 */
static int
nfs_bootroot_take(const char *xname, u_int idx, bool configure,
    const struct ifnet *want)
{
	const struct ifnet *ifp;
	char how[48];
	int error = 0;

	if (configure) {
		error = nfs_bootroot_setup(idx, want);
		if (error == EALREADY) {	/* userland was faster */
			configure = false;
			error = 0;
		}
	}
	mutex_enter(&nbr.lock);
	if (error == 0 && nbr.ifindex == 0 &&
	    (ifp = nfs_bootroot_present(idx, want)) != NULL) {
		/*
		 * Under the lock that the detach hook takes, and after
		 * looking at the index table, which the interface leaves
		 * before that hook runs: a detach either comes after this
		 * and finds the path, or came before and is seen here.
		 */
		nbr.ifindex = idx;
		nbr.ifp = ifp;
		strlcpy(nbr.xname, xname, sizeof(nbr.xname));
		/* The root's device is the one carrying it again.  */
		if (root_device == NULL)
			root_device = device_find_by_xname(xname);
		if (configure)
			nfs_bootroot_fmt(how, sizeof(how), "restored");
		else
			strlcpy(how, "as userland configured it",
			    sizeof(how));
		storpath_regained(&nbr.sp, xname, how);
	} else if (error == 0 && nbr.ifindex == 0)
		error = ENXIO;			/* gone again */
	mutex_exit(&nbr.lock);
	return error;
}

int
nfs_bootroot_path_take(struct ifnet *ifp, bool configure)
{
	char xname[IFNAMSIZ];

	if (!nbr.recorded)
		return ENXIO;
	strlcpy(xname, ifp->if_xname, sizeof(xname));
	return nfs_bootroot_take(xname, ifp->if_index, configure, ifp);
}

/* The search, in a thread: find the path's interface, set it up.  */
static void
nfs_bootroot_work(struct work *wk, void *arg)
{
	char xname[IFNAMSIZ];
	bool hasaddr = false;
	u_int idx;
	int error;

	mutex_enter(&nbr.lock);
	nbr.queued = false;
	if (nbr.ifindex != 0 || !nbr.enable) {
		mutex_exit(&nbr.lock);
		return;
	}
	mutex_exit(&nbr.lock);

	idx = nfs_bootroot_find(xname, &hasaddr);
	if (idx != 0) {
		error = nfs_bootroot_take(xname, idx, !hasaddr, NULL);
		if (error == 0)
			return;
		mutex_enter(&nbr.lock);
		storpath_refused(&nbr.sp, xname, error == ENXIO ?
		    "went away during set-up" : "could not be set up");
		mutex_exit(&nbr.lock);
	}

	/* Not there (yet): look again, less often.  */
	mutex_enter(&nbr.lock);
	if (nbr.ifindex == 0 && nbr.enable)
		nfs_bootroot_schedule(MIN(MAX(nbr.interval_ms, 1) * 2,
		    NFSBR_SCAN_MAX_MS));
	mutex_exit(&nbr.lock);
}

/* The server the root is on, for a policy that probes paths to it.  */
bool
nfs_bootroot_server(struct sockaddr_storage *ss, char *host, size_t hostlen)
{

	if (!nbr.recorded)
		return false;
	*ss = nbr.server;
	if (host != NULL)
		strlcpy(host, nbr.host, hostlen);
	return true;
}

/*
 * vfs.nfs.root.reattach.  Turned off, the search stops at its next
 * step; turned back on while the path is lost, it starts again at once
 * rather than at the next interface attach.
 */
static int
nfs_bootroot_sysctl_reattach(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int val, error;

	val = nbr.enable;
	node.sysctl_data = &val;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	mutex_enter(&nbr.lock);
	nbr.enable = val != 0;
	if (nbr.enable && nbr.ifindex == 0)
		nfs_bootroot_schedule(NFSBR_SCAN_MIN_MS);
	mutex_exit(&nbr.lock);
	return 0;
}

static void
nfs_bootroot_sysctl(void)
{
	const struct sysctlnode *node;

	if (sysctl_createv(NULL, 0, NULL, &node, 0, CTLTYPE_NODE, "root",
	    SYSCTL_DESCR("The diskless root and its path"),
	    NULL, 0, NULL, 0, CTL_VFS, 2, CTL_CREATE, CTL_EOL) != 0)
		return;
	sysctl_createv(NULL, 0, &node, NULL, CTLFLAG_READWRITE,
	    CTLTYPE_INT, "reattach",
	    SYSCTL_DESCR("Set the root's interface up again when it returns"),
	    nfs_bootroot_sysctl_reattach, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(NULL, 0, &node, NULL, 0, CTLTYPE_STRING, "server",
	    SYSCTL_DESCR("The root's server and export"),
	    NULL, 0, nbr.host, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(NULL, 0, &node, NULL, 0, CTLTYPE_STRING, "path",
	    SYSCTL_DESCR("The interface the root was last reached over"),
	    NULL, 0, nbr.xname, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(NULL, 0, &node, NULL, 0, CTLTYPE_INT, "paths_up",
	    SYSCTL_DESCR("Usable paths to the root"),
	    NULL, 0, &nbr.sp.sp_up, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(NULL, 0, &node, NULL, 0, CTLTYPE_QUAD, "lost",
	    SYSCTL_DESCR("Paths lost"),
	    NULL, 0, &nbr.sp.sp_nlost, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(NULL, 0, &node, NULL, 0, CTLTYPE_QUAD, "regained",
	    SYSCTL_DESCR("Paths regained"),
	    NULL, 0, &nbr.sp.sp_nregained, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(NULL, 0, &node, NULL, 0, CTLTYPE_QUAD, "refused",
	    SYSCTL_DESCR("Returning paths not taken back"),
	    NULL, 0, &nbr.sp.sp_nrefused, 0, CTL_CREATE, CTL_EOL);
}
