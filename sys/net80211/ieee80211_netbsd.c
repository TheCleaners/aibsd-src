/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2003-2009 Sam Leffler, Errno Consulting
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * IEEE 802.11 support (NetBSD-specific code): what FreeBSD's
 * ieee80211_freebsd.c does there, on NetBSD's interfaces -- the wlan
 * interface cloner, sysctl trees, mbuf tags, routing socket events,
 * privilege checks and the hand-over of frames to and from ifnet.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/cpu.h>
#include <sys/kauth.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/mbuf.h>
#include <sys/once.h>
#include <sys/proc.h>
#include <sys/socket.h>
#include <sys/sysctl.h>

#include <net/bpf.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_ether.h>
#include <net/if_media.h>
#include <net/if_types.h>
#include <net/pfil.h>
#include <net/route.h>

#include <net80211/ieee80211_var.h>
#include <net80211/ieee80211_input.h>

SYSCTL_NODE(_net, OID_AUTO, wlan, CTLFLAG_RD | CTLFLAG_MPSAFE, 0,
    "IEEE 80211 parameters");

#ifdef IEEE80211_DEBUG
static int	ieee80211_debug = 0;
SYSCTL_INT(_net_wlan, OID_AUTO, debug, CTLFLAG_RW, &ieee80211_debug,
	    0, "debugging printfs");
#endif

/*
 * Where the com lock and the node table lock are entered by their
 * holder.  FreeBSD creates both as recursive mutexes and nothing says
 * where the stack relies on it; kernels built with DIAGNOSTIC count
 * each pair of places (entered first at, entered again at) and show
 * them in net.wlan.lock_recursion.
 */
#ifdef DIAGNOSTIC
#define	RLOCK_NSITES	128

struct rlock_site {
	const char	*rs_func;	/* entered again at */
	const char	*rs_outer;	/* by the holder since */
	int		rs_line;
	int		rs_outer_line;
	int		rs_kind;
	uint64_t	rs_count;
};

static struct rlock_site rlock_sites[RLOCK_NSITES];
static u_int rlock_nsites;
static uint64_t rlock_missed;		/* more pairs than the table has */
static kmutex_t rlock_sites_lock;

void
ieee80211_rlock_recursed(const struct ieee80211_rlock *rl, int kind,
    const char *func, int line)
{
	struct rlock_site *rs;
	u_int i;

	mutex_enter(&rlock_sites_lock);
	for (i = 0; i < rlock_nsites; i++) {
		rs = &rlock_sites[i];
		if (rs->rs_func == func && rs->rs_line == line &&
		    rs->rs_outer == rl->rl_func &&
		    rs->rs_outer_line == rl->rl_line)
			break;
	}
	if (i < rlock_nsites)
		rlock_sites[i].rs_count++;
	else if (rlock_nsites < RLOCK_NSITES) {
		rs = &rlock_sites[rlock_nsites++];
		rs->rs_func = func;
		rs->rs_line = line;
		rs->rs_outer = rl->rl_func;
		rs->rs_outer_line = rl->rl_line;
		rs->rs_kind = kind;
		rs->rs_count = 1;
	} else
		rlock_missed++;
	mutex_exit(&rlock_sites_lock);
}

static int
ieee80211_sysctl_lock_recursion(SYSCTL_HANDLER_ARGS)
{
	struct rlock_site *copy;
	struct sbuf sb;
	uint64_t missed;
	u_int i, n;
	int error;

	copy = kmem_alloc(sizeof(rlock_sites), KM_SLEEP);
	mutex_enter(&rlock_sites_lock);
	n = rlock_nsites;
	memcpy(copy, rlock_sites, n * sizeof(copy[0]));
	missed = rlock_missed;
	mutex_exit(&rlock_sites_lock);

	sbuf_new_for_sysctl(&sb, NULL, 128, req);
	sbuf_clear_flags(&sb, SBUF_INCLUDENUL);
	for (i = 0; i < n; i++) {
		sbuf_printf(&sb, "%s %s:%d in %s:%d %ju\n",
		    copy[i].rs_kind == IEEE80211_RLOCK_COM ? "com" : "node",
		    copy[i].rs_func, copy[i].rs_line,
		    copy[i].rs_outer, copy[i].rs_outer_line,
		    (uintmax_t)copy[i].rs_count);
	}
	if (missed != 0)
		sbuf_printf(&sb, "not listed: %ju\n", (uintmax_t)missed);
	error = sbuf_finish(&sb);
	sbuf_delete(&sb);
	kmem_free(copy, sizeof(rlock_sites));
	return error;
}

SYSCTL_PROC(_net_wlan, OID_AUTO, lock_recursion,
    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, 0,
    ieee80211_sysctl_lock_recursion, "A",
    "where the stack's recursive locks are entered again");

/* The same on the console, for tests that run in the kernel. */
void
ieee80211_rlock_print(void)
{
	u_int i;

	mutex_enter(&rlock_sites_lock);
	for (i = 0; i < rlock_nsites; i++) {
		const struct rlock_site *rs = &rlock_sites[i];

		(printf)("rlock: %s %s:%d in %s:%d %ju\n",
		    rs->rs_kind == IEEE80211_RLOCK_COM ? "com" : "node",
		    rs->rs_func, rs->rs_line, rs->rs_outer,
		    rs->rs_outer_line, (uintmax_t)rs->rs_count);
	}
	if (rlock_missed != 0)
		(printf)("rlock: not listed: %ju\n", (uintmax_t)rlock_missed);
	mutex_exit(&rlock_sites_lock);
}
#endif	/* DIAGNOSTIC */

static const char wlanname[] = "wlan";

/*
 * Privilege checks (kauth(9)).
 * Return 0 if operation is allowed, E* (usually EPERM) otherwise.
 */
static int
ieee80211_priv_check(enum kauth_network_req req, u_long cmd,
    struct ifnet *ifp)
{

	return kauth_authorize_network(kauth_cred_get(),
	    KAUTH_NETWORK_INTERFACE, req, ifp, KAUTH_ARG(cmd), NULL);
}

int
ieee80211_priv_check_vap_getkey(u_long cmd, struct ieee80211vap *vap,
    struct ifnet *ifp)
{

	return ieee80211_priv_check(KAUTH_REQ_NETWORK_INTERFACE_GETPRIV, cmd,
	    ifp);
}

int
ieee80211_priv_check_vap_manage(u_long cmd, struct ieee80211vap *vap,
    struct ifnet *ifp)
{

	return ieee80211_priv_check(KAUTH_REQ_NETWORK_INTERFACE_SETPRIV, cmd,
	    ifp);
}

int
ieee80211_priv_check_vap_setmac(u_long cmd, struct ieee80211vap *vap,
    struct ifnet *ifp)
{

	return ieee80211_priv_check(KAUTH_REQ_NETWORK_INTERFACE_SETPRIV, cmd,
	    ifp);
}

int
ieee80211_priv_check_create_vap(u_long cmd, struct ieee80211vap *vap,
    struct ifnet *ifp)
{

	return ieee80211_priv_check(KAUTH_REQ_NETWORK_INTERFACE_SETPRIV, cmd,
	    ifp);
}

/*
 * The wlan cloner: `ifconfig wlanN create wlandev ath0 ...' passes
 * struct ieee80211_clone_params through SIOCIFCREATEARGS; the
 * arguments are still in userland here.
 */
static int	wlan_clone_create(struct if_clone *, int, size_t, void *);
static int	wlan_clone_destroy(struct ifnet *);

static struct if_clone wlan_cloner =
    IF_CLONE_WITH_ARGS_INITIALIZER(wlanname, wlan_clone_create,
	wlan_clone_destroy);

static int
wlan_clone_create(struct if_clone *ifc, int unit, size_t arg_size,
    void *uargs)
{
	struct ieee80211_clone_params cp;
	struct ieee80211vap *vap;
	struct ieee80211com *ic;
	int error;

	error = ieee80211_priv_check_create_vap(0, NULL, NULL);
	if (error)
		return error;

	/* The parent device is mandatory. */
	if (uargs == NULL || arg_size != sizeof(cp))
		return EINVAL;
	error = copyin(uargs, &cp, sizeof(cp));
	if (error)
		return error;
	cp.icp_parent[sizeof(cp.icp_parent) - 1] = '\0';
	ic = ieee80211_find_com(cp.icp_parent);
	if (ic == NULL)
		return ENXIO;
	if (cp.icp_opmode >= IEEE80211_OPMODE_MAX) {
		ic_printf(ic, "%s: invalid opmode %d\n", __func__,
		    cp.icp_opmode);
		return EINVAL;
	}
	if ((ic->ic_caps & ieee80211_opcap[cp.icp_opmode]) == 0) {
		ic_printf(ic, "%s mode not supported\n",
		    ieee80211_opmode_name[cp.icp_opmode]);
		return EOPNOTSUPP;
	}
	if ((cp.icp_flags & IEEE80211_CLONE_TDMA) &&
#ifdef IEEE80211_SUPPORT_TDMA
	    (ic->ic_caps & IEEE80211_C_TDMA) == 0
#else
	    (1)
#endif
	) {
		ic_printf(ic, "TDMA not supported\n");
		return EOPNOTSUPP;
	}
	vap = ic->ic_vap_create(ic, wlanname, unit,
			cp.icp_opmode, cp.icp_flags, cp.icp_bssid,
			cp.icp_flags & IEEE80211_CLONE_MACADDR ?
			    cp.icp_macaddr : ic->ic_macaddr);

	if (vap == NULL)
		return (EIO);
	return (0);
}

static int
wlan_clone_destroy(struct ifnet *ifp)
{
	struct ieee80211vap *vap = ifp->if_softc;
	struct ieee80211com *ic = vap->iv_ic;

	ic->ic_vap_delete(vap);

	return (0);
}

/*
 * Destroy a vap whose parent device goes away, as a clone is
 * destroyed.  The caller is between if_clone_enter() and
 * if_clone_exit() and found the vap there.
 */
void
ieee80211_vap_destroy(struct ieee80211vap *vap)
{

	(void)if_clone_destroy_ifp(vap->iv_ifp);
}

/*
 * The interface's link-level address was changed: a vap that is not
 * started takes it (FreeBSD's iflladdr_event; a vap that is started
 * keeps the address it runs with, there as here).
 */
static void
wlan_iflladdr(void *arg __unused, unsigned long cmd, void *ptr)
{
	struct ifaddr *ifa = ptr;
	struct ifnet *ifp;

	if (cmd != SIOCALIFADDR || ifa->ifa_addr->sa_family != AF_LINK)
		return;
	ifp = ifa->ifa_ifp;
	/* NB: identify vap's by if_ioctl */
	if (ifp->if_ioctl == ieee80211_ioctl &&
	    (ifp->if_flags & IFF_UP) == 0) {
		struct ieee80211vap *vap = ifp->if_softc;

		IEEE80211_ADDR_COPY(vap->iv_myaddr, IF_LLADDR(ifp));
	}
}

int
ieee80211_sysctl_msecs_ticks(SYSCTL_HANDLER_ARGS)
{
	int msecs = ticks_to_msecs(*(int *)arg1);
	int error;

	error = sysctl_handle_int(oidp, &msecs, 0, req);
	if (error || !req->newptr)
		return error;
	*(int *)arg1 = msecs_to_ticks(msecs);
	return 0;
}

static int
ieee80211_sysctl_inact(SYSCTL_HANDLER_ARGS)
{
	int inact = (*(int *)arg1) * IEEE80211_INACT_WAIT;
	int error;

	error = sysctl_handle_int(oidp, &inact, 0, req);
	if (error || !req->newptr)
		return error;
	*(int *)arg1 = inact / IEEE80211_INACT_WAIT;
	return 0;
}

static int
ieee80211_sysctl_parent(SYSCTL_HANDLER_ARGS)
{
	struct ieee80211com *ic = arg1;

	return SYSCTL_OUT_STR(req, ic->ic_name);
}

static int
ieee80211_sysctl_radar(SYSCTL_HANDLER_ARGS)
{
	struct ieee80211com *ic = arg1;
	int t = 0, error;

	error = sysctl_handle_int(oidp, &t, 0, req);
	if (error || !req->newptr)
		return error;
	IEEE80211_LOCK(ic);
	ieee80211_dfs_notify_radar(ic, ic->ic_curchan);
	IEEE80211_UNLOCK(ic);
	return 0;
}

/*
 * For now, just restart everything.
 *
 * Later on, it'd be nice to have a separate VAP restart to
 * full-device restart.
 */
static int
ieee80211_sysctl_vap_restart(SYSCTL_HANDLER_ARGS)
{
	struct ieee80211vap *vap = arg1;
	int t = 0, error;

	error = sysctl_handle_int(oidp, &t, 0, req);
	if (error || !req->newptr)
		return error;

	ieee80211_restart_all(vap->iv_ic);
	return 0;
}

void
ieee80211_sysctl_attach(struct ieee80211com *ic)
{
}

void
ieee80211_sysctl_detach(struct ieee80211com *ic)
{
}

/*
 * net.wlan.<interface>: FreeBSD names the node by unit number and the
 * parent's leaf "%parent"; NetBSD's sysctl names are identifiers.
 */
void
ieee80211_sysctl_vattach(struct ieee80211vap *vap)
{
	struct ifnet *ifp = vap->iv_ifp;
	struct sysctl_ctx_list *ctx;
	struct sysctl_oid *oid;

	ctx = (struct sysctl_ctx_list *) IEEE80211_MALLOC(sizeof(struct sysctl_ctx_list),
		M_DEVBUF, IEEE80211_M_NOWAIT | IEEE80211_M_ZERO);
	if (ctx == NULL) {
		net80211_vap_printf(vap,
		    "%s: cannot allocate sysctl context!\n", __func__);
		return;
	}
	sysctl_ctx_init(ctx);
	oid = SYSCTL_ADD_NODE(ctx, SYSCTL_STATIC_CHILDREN(_net_wlan),
	    OID_AUTO, ifp->if_xname, CTLFLAG_RD | CTLFLAG_MPSAFE, NULL, "");
	if (oid == NULL) {
		net80211_vap_printf(vap,
		    "%s: cannot create sysctl node\n", __func__);
		sysctl_ctx_free(ctx);
		IEEE80211_FREE(ctx, M_DEVBUF);
		return;
	}
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
	    "parent", CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_NEEDGIANT,
	    vap->iv_ic, 0, ieee80211_sysctl_parent, "A", "parent device");
	SYSCTL_ADD_UINT(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
		"driver_caps", CTLFLAG_RW, &vap->iv_caps, 0,
		"driver capabilities");
#ifdef IEEE80211_DEBUG
	vap->iv_debug = ieee80211_debug;
	SYSCTL_ADD_UINT(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
		"debug", CTLFLAG_RW, &vap->iv_debug, 0,
		"control debugging printfs");
#endif
	SYSCTL_ADD_INT(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
		"bmiss_max", CTLFLAG_RW, &vap->iv_bmiss_max, 0,
		"consecutive beacon misses before scanning");
	/* XXX inherit from tunables */
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
	    "inact_run", CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_NEEDGIANT,
	    &vap->iv_inact_run, 0, ieee80211_sysctl_inact, "I",
	    "station inactivity timeout (sec)");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
	    "inact_probe", CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_NEEDGIANT,
	    &vap->iv_inact_probe, 0, ieee80211_sysctl_inact, "I",
	    "station inactivity probe timeout (sec)");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
	    "inact_auth", CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_NEEDGIANT,
	    &vap->iv_inact_auth, 0, ieee80211_sysctl_inact, "I",
	    "station authentication timeout (sec)");
	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
	    "inact_init", CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_NEEDGIANT,
	    &vap->iv_inact_init, 0, ieee80211_sysctl_inact, "I",
	    "station initial state timeout (sec)");
	if (vap->iv_htcaps & IEEE80211_HTC_HT) {
		SYSCTL_ADD_UINT(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
			"ampdu_mintraffic_bk", CTLFLAG_RW,
			&vap->iv_ampdu_mintraffic[WME_AC_BK], 0,
			"BK traffic tx aggr threshold (pps)");
		SYSCTL_ADD_UINT(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
			"ampdu_mintraffic_be", CTLFLAG_RW,
			&vap->iv_ampdu_mintraffic[WME_AC_BE], 0,
			"BE traffic tx aggr threshold (pps)");
		SYSCTL_ADD_UINT(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
			"ampdu_mintraffic_vo", CTLFLAG_RW,
			&vap->iv_ampdu_mintraffic[WME_AC_VO], 0,
			"VO traffic tx aggr threshold (pps)");
		SYSCTL_ADD_UINT(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
			"ampdu_mintraffic_vi", CTLFLAG_RW,
			&vap->iv_ampdu_mintraffic[WME_AC_VI], 0,
			"VI traffic tx aggr threshold (pps)");
	}

	SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
	    "force_restart", CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_NEEDGIANT,
	    vap, 0, ieee80211_sysctl_vap_restart, "I", "force a VAP restart");

	if (vap->iv_caps & IEEE80211_C_DFS) {
		SYSCTL_ADD_PROC(ctx, SYSCTL_CHILDREN(oid), OID_AUTO,
		    "radar", CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_NEEDGIANT,
		    vap->iv_ic, 0, ieee80211_sysctl_radar, "I",
		    "simulate radar event");
	}
	vap->iv_sysctl = ctx;
	vap->iv_oid = oid;
}

void
ieee80211_sysctl_vdetach(struct ieee80211vap *vap)
{

	if (vap->iv_sysctl != NULL) {
		sysctl_ctx_free(vap->iv_sysctl);
		IEEE80211_FREE(vap->iv_sysctl, M_DEVBUF);
		vap->iv_sysctl = NULL;
	}
}

int
ieee80211_com_vincref(struct ieee80211vap *vap)
{
	uint32_t ostate;

	ostate = atomic_add_32_nv(&vap->iv_com_state, IEEE80211_COM_REF_ADD) -
	    IEEE80211_COM_REF_ADD;

	if (ostate & IEEE80211_COM_DETACHED) {
		atomic_add_32(&vap->iv_com_state, -IEEE80211_COM_REF_ADD);
		return (ENETDOWN);
	}

	if (_IEEE80211_MASKSHIFT(ostate, IEEE80211_COM_REF) ==
	    IEEE80211_COM_REF_MAX) {
		atomic_add_32(&vap->iv_com_state, -IEEE80211_COM_REF_ADD);
		return (EOVERFLOW);
	}

	return (0);
}

void
ieee80211_com_vdecref(struct ieee80211vap *vap)
{
	uint32_t ostate;

	ostate = atomic_add_32_nv(&vap->iv_com_state, -IEEE80211_COM_REF_ADD) +
	    IEEE80211_COM_REF_ADD;

	KASSERT(_IEEE80211_MASKSHIFT(ostate, IEEE80211_COM_REF) != 0,
	    ("com reference counter underflow"));

	(void) ostate;
}

void
ieee80211_com_vdetach(struct ieee80211vap *vap)
{
	int sleep_time;

	sleep_time = msecs_to_ticks(250);
	atomic_or_32(&vap->iv_com_state, IEEE80211_COM_DETACHED);
	while (_IEEE80211_MASKSHIFT(atomic_load_relaxed(&vap->iv_com_state),
	    IEEE80211_COM_REF) != 0)
		kpause("comref", false, sleep_time, NULL);
}

int
ieee80211_node_dectestref(struct ieee80211_node *ni)
{
	/* As FreeBSD: on the last reference, leave it at 1 and say so. */
	atomic_dec_uint(&ni->ni_refcnt);
	return atomic_cas_uint(&ni->ni_refcnt, 0, 1) == 0;
}

void
ieee80211_drain_ifq(struct ifqueue *ifq)
{
	struct ieee80211_node *ni;
	struct mbuf *m;

	for (;;) {
		IF_DEQUEUE(ifq, m);
		if (m == NULL)
			break;

		ni = (struct ieee80211_node *)m->m_pkthdr.rcvif;
		KASSERT(ni != NULL, ("frame w/o node"));
		ieee80211_free_node(ni);
		m->m_pkthdr.rcvif = NULL;

		m_freem(m);
	}
}

void
ieee80211_flush_ifq(struct ifqueue *ifq, struct ieee80211vap *vap)
{
	struct ieee80211_node *ni;
	struct mbuf *m, **mprev;

	IFQ_LOCK(ifq);
	mprev = &ifq->ifq_head;
	while ((m = *mprev) != NULL) {
		ni = (struct ieee80211_node *)m->m_pkthdr.rcvif;
		if (ni != NULL && ni->ni_vap == vap) {
			*mprev = m->m_nextpkt;		/* remove from list */
			ifq->ifq_len--;

			m_freem(m);
			ieee80211_free_node(ni);	/* reclaim ref */
		} else
			mprev = &m->m_nextpkt;
	}
	/* recalculate tail ptr */
	m = ifq->ifq_head;
	for (; m != NULL && m->m_nextpkt != NULL; m = m->m_nextpkt)
		;
	ifq->ifq_tail = m;
	IFQ_UNLOCK(ifq);
}

/*
 * As above, for mbufs allocated with m_gethdr/MGETHDR
 * or initialized by M_COPY_PKTHDR.
 */
#define	MC_ALIGN(m, len)						\
do {									\
	(m)->m_data += rounddown2(MCLBYTES - (len), sizeof(long));	\
} while (/* CONSTCOND */ 0)

/*
 * Allocate and setup a management frame of the specified
 * size.  We return the mbuf and a pointer to the start
 * of the contiguous data area that's been reserved based
 * on the packet length.  The data area is forced to 32-bit
 * alignment and the buffer length to a multiple of 4 bytes.
 * This is done mainly so beacon frames (that require this)
 * can use this interface too.
 */
struct mbuf *
ieee80211_getmgtframe(uint8_t **frm, int headroom, int pktlen)
{
	struct mbuf *m;
	u_int len;

	/*
	 * NB: we know the mbuf routines will align the data area
	 *     so we don't need to do anything special.
	 */
	len = roundup2(headroom + pktlen, 4);
	KASSERT(len <= MCLBYTES, ("802.11 mgt frame too large: %u", len));
	/* NetBSD: MINCLSIZE is more than an mbuf holds; MHLEN is the limit. */
	if (len <= MHLEN) {
		m = m_gethdr(IEEE80211_M_NOWAIT, MT_DATA);
		/*
		 * Align the data in case additional headers are added.
		 * This should only happen when a WEP header is added
		 * which only happens for shared key authentication mgt
		 * frames which all fit in MHLEN.
		 */
		if (m != NULL)
			m_align(m, len);
	} else {
		m = m_getcl(IEEE80211_M_NOWAIT, MT_DATA, M_PKTHDR);
		if (m != NULL)
			MC_ALIGN(m, len);
	}
	if (m != NULL) {
		m->m_data += headroom;
		*frm = m->m_data;
	}
	return m;
}

/*
 * Re-align the payload in the mbuf.  This is mainly used (right now)
 * to handle IP header alignment requirements on certain architectures.
 */
struct mbuf *
ieee80211_realign(struct ieee80211vap *vap, struct mbuf *m, size_t align)
{
	int pktlen, space;
	struct mbuf *n;

	pktlen = m->m_pkthdr.len;
	space = pktlen + align;
	n = m_get2(space, IEEE80211_M_NOWAIT, MT_DATA, M_PKTHDR);
	if (__predict_true(n != NULL)) {
		m_move_pkthdr(n, m);
		n->m_data = (caddr_t)(ALIGN(n->m_data + align) - align);
		m_copydata(m, 0, pktlen, mtod(n, caddr_t));
		n->m_len = pktlen;
	} else {
		IEEE80211_DISCARD(vap, IEEE80211_MSG_ANY,
		    mtod(m, const struct ieee80211_frame *), NULL,
		    "%s", "no mbuf to realign");
		vap->iv_stats.is_rx_badalign++;
	}
	m_freem(m);
	return n;
}

int
ieee80211_add_callback(struct mbuf *m,
	void (*func)(struct ieee80211_node *, void *, int), void *arg)
{
	struct m_tag *mtag;
	struct ieee80211_cb *cb;

	mtag = m_tag_get(PACKET_TAG_80211_CALLBACK,
			sizeof(struct ieee80211_cb), IEEE80211_M_NOWAIT);
	if (mtag == NULL)
		return 0;

	cb = (struct ieee80211_cb *)(mtag+1);
	cb->func = func;
	cb->arg = arg;
	m_tag_prepend(m, mtag);
	m->m_flags |= M_TXCB;
	return 1;
}

int
ieee80211_add_xmit_params(struct mbuf *m,
    const struct ieee80211_bpf_params *params)
{
	struct m_tag *mtag;
	struct ieee80211_tx_params *tx;

	mtag = m_tag_get(PACKET_TAG_80211_XMIT_PARAMS,
	    sizeof(struct ieee80211_tx_params), IEEE80211_M_NOWAIT);
	if (mtag == NULL)
		return (0);

	tx = (struct ieee80211_tx_params *)(mtag+1);
	memcpy(&tx->params, params, sizeof(struct ieee80211_bpf_params));
	m_tag_prepend(m, mtag);
	return (1);
}

int
ieee80211_get_xmit_params(struct mbuf *m,
    struct ieee80211_bpf_params *params)
{
	struct m_tag *mtag;
	struct ieee80211_tx_params *tx;

	mtag = m_tag_find(m, PACKET_TAG_80211_XMIT_PARAMS);
	if (mtag == NULL)
		return (-1);
	tx = (struct ieee80211_tx_params *)(mtag + 1);
	memcpy(params, &tx->params, sizeof(struct ieee80211_bpf_params));
	return (0);
}

void
ieee80211_process_callback(struct ieee80211_node *ni,
	struct mbuf *m, int status)
{
	struct m_tag *mtag;

	mtag = m_tag_find(m, PACKET_TAG_80211_CALLBACK);
	if (mtag != NULL) {
		struct ieee80211_cb *cb = (struct ieee80211_cb *)(mtag+1);
		cb->func(ni, cb->arg, status);
	}
}

/*
 * Add RX parameters to the given mbuf.
 *
 * Returns 1 if OK, 0 on error.
 */
int
ieee80211_add_rx_params(struct mbuf *m, const struct ieee80211_rx_stats *rxs)
{
	struct m_tag *mtag;
	struct ieee80211_rx_params *rx;

	mtag = m_tag_get(PACKET_TAG_80211_RECV_PARAMS,
	    sizeof(struct ieee80211_rx_stats), IEEE80211_M_NOWAIT);
	if (mtag == NULL)
		return (0);

	rx = (struct ieee80211_rx_params *)(mtag + 1);
	memcpy(&rx->params, rxs, sizeof(*rxs));
	m_tag_prepend(m, mtag);
	return (1);
}

int
ieee80211_get_rx_params(struct mbuf *m, struct ieee80211_rx_stats *rxs)
{
	struct m_tag *mtag;
	struct ieee80211_rx_params *rx;

	mtag = m_tag_find(m, PACKET_TAG_80211_RECV_PARAMS);
	if (mtag == NULL)
		return (-1);
	rx = (struct ieee80211_rx_params *)(mtag + 1);
	memcpy(rxs, &rx->params, sizeof(*rxs));
	return (0);
}

const struct ieee80211_rx_stats *
ieee80211_get_rx_params_ptr(struct mbuf *m)
{
	struct m_tag *mtag;
	struct ieee80211_rx_params *rx;

	mtag = m_tag_find(m, PACKET_TAG_80211_RECV_PARAMS);
	if (mtag == NULL)
		return (NULL);
	rx = (struct ieee80211_rx_params *)(mtag + 1);
	return (&rx->params);
}

/*
 * Add TOA parameters to the given mbuf.
 */
int
ieee80211_add_toa_params(struct mbuf *m, const struct ieee80211_toa_params *p)
{
	struct m_tag *mtag;
	struct ieee80211_toa_params *rp;

	mtag = m_tag_get(PACKET_TAG_80211_TOA_PARAMS,
	    sizeof(struct ieee80211_toa_params), IEEE80211_M_NOWAIT);
	if (mtag == NULL)
		return (0);

	rp = (struct ieee80211_toa_params *)(mtag + 1);
	memcpy(rp, p, sizeof(*rp));
	m_tag_prepend(m, mtag);
	return (1);
}

int
ieee80211_get_toa_params(struct mbuf *m, struct ieee80211_toa_params *p)
{
	struct m_tag *mtag;
	struct ieee80211_toa_params *rp;

	mtag = m_tag_find(m, PACKET_TAG_80211_TOA_PARAMS);
	if (mtag == NULL)
		return (0);
	rp = (struct ieee80211_toa_params *)(mtag + 1);
	if (p != NULL)
		memcpy(p, rp, sizeof(*p));
	return (1);
}

/*
 * @brief Transmit a frame to the parent interface.
 *
 * The provided mbuf/list is consumed both upon success and error;
 * see FreeBSD's ieee80211_freebsd.c for the full contract (fragment
 * lists, node reference in the first frame).
 */
int
ieee80211_parent_xmitpkt(struct ieee80211com *ic, struct mbuf *m)
{
	int error;

	/*
	 * Assert the IC TX lock is held - this enforces the
	 * processing -> queuing order is maintained
	 */
	IEEE80211_TX_LOCK_ASSERT(ic);
	error = ic->ic_transmit(ic, m);
	if (error) {
		struct ieee80211_node *ni;

		ni = (struct ieee80211_node *)m->m_pkthdr.rcvif;

		/* XXX number of fragments */
		if_inc_counter(ni->ni_vap->iv_ifp, IFCOUNTER_OERRORS, 1);

		/* Note: there's only one node reference for a fragment list */
		ieee80211_free_node(ni);
		ieee80211_free_mbuf(m);
	}
	return (error);
}

/*
 * @brief Transmit an 802.3 frame to the VAP interface.
 *
 * The provided mbuf/list is consumed both upon success and error.
 */
int
ieee80211_vap_xmitpkt(struct ieee80211vap *vap, struct mbuf *m)
{
	struct ifnet *ifp = vap->iv_ifp;

	/*
	 * When transmitting via the VAP, we shouldn't hold
	 * any IC TX lock as the VAP TX path will acquire it.
	 */
	IEEE80211_TX_UNLOCK_ASSERT(vap->iv_ic);

	return (ifp->if_transmit(ifp, m));
}

void
net80211_get_random_bytes(void *p, size_t n)
{

	cprng_fast(p, n);
}

/*
 * Helper function for events that pass just a single mac address.
 */
static void
notify_macaddr(struct ifnet *ifp, int op, const uint8_t mac[IEEE80211_ADDR_LEN])
{
	struct ieee80211_join_event iev;

	memset(&iev, 0, sizeof(iev));
	IEEE80211_ADDR_COPY(iev.iev_addr, mac);
	rt_ieee80211msg(ifp, op, &iev, sizeof(iev));
}

void
ieee80211_notify_node_join(struct ieee80211_node *ni, int newassoc)
{
	struct ieee80211vap *vap = ni->ni_vap;
	struct ifnet *ifp = vap->iv_ifp;

	IEEE80211_NOTE(vap, IEEE80211_MSG_NODE, ni, "%snode join",
	    (ni == vap->iv_bss) ? "bss " : "");

	if (ni == vap->iv_bss) {
		notify_macaddr(ifp, newassoc ?
		    RTM_IEEE80211_ASSOC : RTM_IEEE80211_REASSOC, ni->ni_bssid);
		if_link_state_change(ifp, LINK_STATE_UP);
	} else {
		notify_macaddr(ifp, newassoc ?
		    RTM_IEEE80211_JOIN : RTM_IEEE80211_REJOIN, ni->ni_macaddr);
	}
}

void
ieee80211_notify_node_leave(struct ieee80211_node *ni)
{
	struct ieee80211vap *vap = ni->ni_vap;
	struct ifnet *ifp = vap->iv_ifp;

	IEEE80211_NOTE(vap, IEEE80211_MSG_NODE, ni, "%snode leave",
	    (ni == vap->iv_bss) ? "bss " : "");

	if (ni == vap->iv_bss) {
		rt_ieee80211msg(ifp, RTM_IEEE80211_DISASSOC, NULL, 0);
		if_link_state_change(ifp, LINK_STATE_DOWN);
	} else {
		/* fire off wireless event station leaving */
		notify_macaddr(ifp, RTM_IEEE80211_LEAVE, ni->ni_macaddr);
	}
}

void
ieee80211_notify_scan_done(struct ieee80211vap *vap)
{
	struct ifnet *ifp = vap->iv_ifp;

	IEEE80211_DPRINTF(vap, IEEE80211_MSG_SCAN, "%s\n", "notify scan done");

	/* dispatch wireless event indicating scan completed */
	rt_ieee80211msg(ifp, RTM_IEEE80211_SCAN, NULL, 0);
}

void
ieee80211_notify_replay_failure(struct ieee80211vap *vap,
	const struct ieee80211_frame *wh, const struct ieee80211_key *k,
	u_int64_t rsc, int tid)
{
	struct ifnet *ifp = vap->iv_ifp;

	IEEE80211_NOTE_MAC(vap, IEEE80211_MSG_CRYPTO, wh->i_addr2,
	    "%s replay detected tid %d <rsc %ju (%jx), csc %ju (%jx), keyix %u rxkeyix %u>",
	    k->wk_cipher->ic_name, tid,
	    (intmax_t) rsc,
	    (intmax_t) rsc,
	    (intmax_t) k->wk_keyrsc[tid],
	    (intmax_t) k->wk_keyrsc[tid],
	    k->wk_keyix, k->wk_rxkeyix);

	if (ifp != NULL) {		/* NB: for cipher test modules */
		struct ieee80211_replay_event iev;

		IEEE80211_ADDR_COPY(iev.iev_dst, wh->i_addr1);
		IEEE80211_ADDR_COPY(iev.iev_src, wh->i_addr2);
		iev.iev_cipher = k->wk_cipher->ic_cipher;
		if (k->wk_rxkeyix != IEEE80211_KEYIX_NONE)
			iev.iev_keyix = k->wk_rxkeyix;
		else
			iev.iev_keyix = k->wk_keyix;
		iev.iev_keyrsc = k->wk_keyrsc[tid];
		iev.iev_rsc = rsc;
		rt_ieee80211msg(ifp, RTM_IEEE80211_REPLAY, &iev, sizeof(iev));
	}
}

void
ieee80211_notify_michael_failure(struct ieee80211vap *vap,
	const struct ieee80211_frame *wh, ieee80211_keyix keyix)
{
	struct ifnet *ifp = vap->iv_ifp;

	IEEE80211_NOTE_MAC(vap, IEEE80211_MSG_CRYPTO, wh->i_addr2,
	    "michael MIC verification failed <keyix %u>", keyix);
	vap->iv_stats.is_rx_tkipmic++;

	if (ifp != NULL) {		/* NB: for cipher test modules */
		struct ieee80211_michael_event iev;

		IEEE80211_ADDR_COPY(iev.iev_dst, wh->i_addr1);
		IEEE80211_ADDR_COPY(iev.iev_src, wh->i_addr2);
		iev.iev_cipher = IEEE80211_CIPHER_TKIP;
		iev.iev_keyix = keyix;
		rt_ieee80211msg(ifp, RTM_IEEE80211_MICHAEL, &iev, sizeof(iev));
	}
}

void
ieee80211_notify_wds_discover(struct ieee80211_node *ni)
{
	struct ieee80211vap *vap = ni->ni_vap;
	struct ifnet *ifp = vap->iv_ifp;

	notify_macaddr(ifp, RTM_IEEE80211_WDS, ni->ni_macaddr);
}

void
ieee80211_notify_csa(struct ieee80211com *ic,
	const struct ieee80211_channel *c, int mode, int count)
{
	struct ieee80211_csa_event iev;
	struct ieee80211vap *vap;

	memset(&iev, 0, sizeof(iev));
	iev.iev_flags = c->ic_flags;
	iev.iev_freq = c->ic_freq;
	iev.iev_ieee = c->ic_ieee;
	iev.iev_mode = mode;
	iev.iev_count = count;
	TAILQ_FOREACH(vap, &ic->ic_vaps, iv_next)
		rt_ieee80211msg(vap->iv_ifp, RTM_IEEE80211_CSA, &iev,
		    sizeof(iev));
}

void
ieee80211_notify_radar(struct ieee80211com *ic,
	const struct ieee80211_channel *c)
{
	struct ieee80211_radar_event iev;
	struct ieee80211vap *vap;

	memset(&iev, 0, sizeof(iev));
	iev.iev_flags = c->ic_flags;
	iev.iev_freq = c->ic_freq;
	iev.iev_ieee = c->ic_ieee;
	TAILQ_FOREACH(vap, &ic->ic_vaps, iv_next)
		rt_ieee80211msg(vap->iv_ifp, RTM_IEEE80211_RADAR, &iev,
		    sizeof(iev));
}

void
ieee80211_notify_cac(struct ieee80211com *ic,
	const struct ieee80211_channel *c, enum ieee80211_notify_cac_event type)
{
	struct ieee80211_cac_event iev;
	struct ieee80211vap *vap;

	memset(&iev, 0, sizeof(iev));
	iev.iev_flags = c->ic_flags;
	iev.iev_freq = c->ic_freq;
	iev.iev_ieee = c->ic_ieee;
	iev.iev_type = type;
	TAILQ_FOREACH(vap, &ic->ic_vaps, iv_next)
		rt_ieee80211msg(vap->iv_ifp, RTM_IEEE80211_CAC, &iev,
		    sizeof(iev));
}

void
ieee80211_notify_node_deauth(struct ieee80211_node *ni)
{
	struct ieee80211vap *vap = ni->ni_vap;
	struct ifnet *ifp = vap->iv_ifp;

	IEEE80211_NOTE(vap, IEEE80211_MSG_NODE, ni, "%s", "node deauth");

	notify_macaddr(ifp, RTM_IEEE80211_DEAUTH, ni->ni_macaddr);
}

void
ieee80211_notify_node_auth(struct ieee80211_node *ni)
{
	struct ieee80211vap *vap = ni->ni_vap;
	struct ifnet *ifp = vap->iv_ifp;

	IEEE80211_NOTE(vap, IEEE80211_MSG_NODE, ni, "%s", "node auth");

	notify_macaddr(ifp, RTM_IEEE80211_AUTH, ni->ni_macaddr);
}

void
ieee80211_notify_country(struct ieee80211vap *vap,
	const uint8_t bssid[IEEE80211_ADDR_LEN], const uint8_t cc[2])
{
	struct ifnet *ifp = vap->iv_ifp;
	struct ieee80211_country_event iev;

	memset(&iev, 0, sizeof(iev));
	IEEE80211_ADDR_COPY(iev.iev_addr, bssid);
	iev.iev_cc[0] = cc[0];
	iev.iev_cc[1] = cc[1];
	rt_ieee80211msg(ifp, RTM_IEEE80211_COUNTRY, &iev, sizeof(iev));
}

void
ieee80211_notify_radio(struct ieee80211com *ic, int state)
{
	struct ieee80211_radio_event iev;
	struct ieee80211vap *vap;

	memset(&iev, 0, sizeof(iev));
	iev.iev_state = state;
	TAILQ_FOREACH(vap, &ic->ic_vaps, iv_next)
		rt_ieee80211msg(vap->iv_ifp, RTM_IEEE80211_RADIO, &iev,
		    sizeof(iev));
}

void
ieee80211_notify_ifnet_change(struct ieee80211vap *vap, int if_flags_mask)
{
	struct ifnet *ifp = vap->iv_ifp;

	IEEE80211_DPRINTF(vap, IEEE80211_MSG_DEBUG, "%s\n",
	    "interface state change");

	rt_ifmsg(ifp);
}

const struct ieee80211_abi ieee80211_abi = {
	.ia_com = sizeof(struct ieee80211com),
	.ia_vap = sizeof(struct ieee80211vap),
	.ia_node = sizeof(struct ieee80211_node),
};

void
ieee80211_load_module(const char *modname)
{

	/* The stack's parts are linked in; nothing to load. */
}

/*
 * Fetch the VAP name.
 *
 * This returns a const char pointer suitable for debugging,
 * but don't expect it to stick around for much longer.
 */
const char *
ieee80211_get_vap_ifname(struct ieee80211vap *vap)
{
	if (vap->iv_ifp == NULL)
		return "(none)";
	return (if_name(vap->iv_ifp));
}

/**
 * @brief Check if the MAC address was changed by the upper layer
 * (SIOCALIFADDR on NetBSD), while the interface was down.
 *
 * @param vap	VAP to sync MAC address for
 */
void
ieee80211_vap_sync_mac_address(struct ieee80211vap *vap)
{
	const struct ifnet *ifp = vap->iv_ifp;

	/*
	 * NB: device may be detached during initialization;
	 * use if_ioctl for existence check.
	 */
	if (ifp->if_ioctl == ieee80211_ioctl &&
	    (ifp->if_flags & IFF_UP) == 0 &&
	    !IEEE80211_ADDR_EQ(vap->iv_myaddr, IF_LLADDR(ifp)))
		IEEE80211_ADDR_COPY(vap->iv_myaddr, IF_LLADDR(ifp));
}

/**
 * @brief Initial MAC address setup for a VAP.
 *
 * @param vap	VAP to sync MAC address for
 */
void
ieee80211_vap_copy_mac_address(struct ieee80211vap *vap)
{

	IEEE80211_ADDR_COPY(vap->iv_myaddr, IF_LLADDR(vap->iv_ifp));
}

/**
 * @brief Deliver data into the upper ifp of the VAP interface
 *
 * This delivers an 802.3 frame from net80211 up to the operating
 * system network interface layer: it sets the receive interface, taps
 * bpf (which FreeBSD's ether_input does and NetBSD's does not) and
 * queues the frame on the interface's per-CPU input queue, whose soft
 * interrupt runs the interface's input routine (ether_input).
 *
 * The interface is held with a passive reference for the time of the
 * call, taken through the interface index as m_get_rcvif_psref() does:
 * if_detach() takes the index away, lets the readers of the index
 * leave and then waits for the references, so that every frame is on
 * the queue before the queue is torn down, and a frame that comes
 * later is dropped here.  The teardown (if_percpuq_destroy) waits for
 * the soft interrupts running and frees what is still queued; those
 * that start later find if_nullinput (if_deactivate), so that no frame
 * is inside the interface's input once if_detach() has returned.  The caller answers for the vap
 * itself, as it does in FreeBSD, where the network epoch likewise
 * keeps only the interface: the driver's ic_vap_delete keeps the
 * receive path off a vap before it calls ieee80211_vap_detach().
 * (tests/models/net/VapDeliver.tla)
 *
 * Note: this API consumes the mbuf.
 */
void
ieee80211_vap_deliver_data(struct ieee80211vap *vap, struct mbuf *m)
{
	struct ifnet *ifp = vap->iv_ifp, *ifp0;
	struct psref psref;
	const int bound = curlwp_bind();

	KASSERT(!cpu_intr_p());

	ifp0 = if_get_byindex(ifp->if_index, &psref);
	if (__predict_false(ifp0 != ifp)) {
		/* Detached, or the index is another interface's by now. */
		if (ifp0 != NULL)
			if_put(ifp0, &psref);
		curlwp_bindx(bound);
		vap->iv_stats.is_rx_badstate++;
		m_freem(m);
		return;
	}

	m_set_rcvif(m, ifp);
	/*
	 * Not if_input(): it counts the packet, which the stack's
	 * ieee80211_deliver_data() already did, and taps bpf, which is
	 * done here once.  Nor the interface's input routine directly:
	 * NetBSD's network input (ether_input and below) runs in the
	 * soft interrupt of the interface's per-CPU queue, with per-CPU
	 * state that a thread could be moved away from -- frames come
	 * here from the driver's taskqueue or interrupt thread.
	 */
	bpf_mtap(ifp, m, BPF_D_IN);
	if_percpuq_enqueue(ifp->if_percpuq, m);

	if_put(ifp, &psref);
	curlwp_bindx(bound);
}

/* NetBSD has no IFF_MONITOR: no interface is in monitor-only mode. */
bool
ieee80211_vap_ifp_check_is_monitor(struct ieee80211vap *vap)
{
	return false;
}

bool
ieee80211_vap_ifp_check_is_simplex(struct ieee80211vap *vap)
{
	return ((vap->iv_ifp->if_flags & IFF_SIMPLEX) != 0);
}

bool
ieee80211_vap_ifp_check_is_running(struct ieee80211vap *vap)
{
	return ((vap->iv_ifp->if_flags & IFF_RUNNING) != 0);
}

void
ieee80211_vap_ifp_set_running_state(struct ieee80211vap *vap, bool state)
{
	if (state)
		vap->iv_ifp->if_flags |= IFF_RUNNING;
	else
		vap->iv_ifp->if_flags &= ~IFF_RUNNING;
}

const uint8_t *
ieee80211_vap_get_broadcast_address(struct ieee80211vap *vap)
{
	return (etherbroadcastaddr);
}

/**
 * @brief net80211 printf() (not vap/ic related)
 */
void
net80211_printf(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
}

/**
 * @brief VAP specific printf()
 */
void
net80211_vap_printf(const struct ieee80211vap *vap, const char *fmt, ...)
{
	char if_fmt[256];
	va_list ap;

	va_start(ap, fmt);
	snprintf(if_fmt, sizeof(if_fmt), "%s: %s", if_name(vap->iv_ifp), fmt);
	vprintf(if_fmt, ap);
	va_end(ap);
}

/**
 * @brief ic specific printf()
 */
void
net80211_ic_printf(const struct ieee80211com *ic, const char *fmt, ...)
{
	char if_fmt[256];
	va_list ap;

	snprintf(if_fmt, sizeof(if_fmt), "%s: %s", ic->ic_name, fmt);
	va_start(ap, fmt);
	vprintf(if_fmt, ap);
	va_end(ap);
}

/*
 * Start the stack: run its initialisation, register its parts and
 * attach the wlan cloner.  Called before the first device attaches.
 */
static int
ieee80211_init0_once(void)
{

#ifdef DIAGNOSTIC
	mutex_init(&rlock_sites_lock, MUTEX_DEFAULT, IPL_SOFTNET);
#endif
	ieee80211_compat_init();
	if_clone_attach(&wlan_cloner);
	(void)pfil_add_ihook(wlan_iflladdr, NULL, PFIL_IFADDR, if_pfil);
	return 0;
}

void
ieee80211_init0(void)
{
	static ONCE_DECL(ieee80211_init_once);

	RUN_ONCE(&ieee80211_init_once, ieee80211_init0_once);
}
