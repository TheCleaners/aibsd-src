/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2001 Atsushi Onoe
 * Copyright (c) 2002-2009 Sam Leffler, Errno Consulting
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
 * IEEE 802.11 ioctl support: FreeBSD's dist/net80211/ieee80211_ioctl.c,
 * with NetBSD's interface ioctl entry point.  The FreeBSD file is
 * compiled here as it is, its ieee80211_ioctl() under another name and
 * not called; ieee80211_ioctl() below follows it, with NetBSD's
 * conventions for the generic interface ioctls (ifioctl_common,
 * ENETRESET from ether_ioctl, SIOCINITIFADDR), and uses the FreeBSD
 * file's request handlers.  When FreeBSD changes its ieee80211_ioctl(),
 * carry the change over.
 */

/* FreeBSD's link-level address ioctl; NetBSD uses SIOCALIFADDR. */
#define	SIOCSIFLLADDR	_IOW('i', 255, struct ifreq)

/* The request handler sets FreeBSD's ieee80211_freebsd.h declares. */
SET_DECLARE(ieee80211_ioctl_getset, ieee80211_ioctl_getfunc);
SET_DECLARE(ieee80211_ioctl_setset, ieee80211_ioctl_setfunc);

#define	ieee80211_ioctl	ieee80211_ioctl_freebsd
#include "dist/net80211/ieee80211_ioctl.c"
#undef	ieee80211_ioctl

int	ieee80211_ioctl(struct ifnet *, u_long, void *);

int
ieee80211_ioctl(struct ifnet *ifp, u_long cmd, void *data)
{
	struct ieee80211vap *vap = ifp->if_softc;
	struct ieee80211com *ic = vap->iv_ic;
	int error = 0, wait = 0, ic_used;
	struct ifreq *ifr;
	struct ifaddr *ifa;
	struct ieee80211req *ireq;
	void *wdata = NULL;
	size_t wired;

	ic_used = (cmd != SIOCSIFMTU && cmd != SIOCG80211STATS);
	if (ic_used && (error = ieee80211_com_vincref(vap)) != 0)
		return (error);

	switch (cmd) {
	case SIOCSIFFLAGS:
		/* The flags are set here, then acted upon. */
		if ((error = ifioctl_common(ifp, cmd, data)) != 0)
			break;
		IEEE80211_LOCK(ic);
		if ((ifp->if_flags ^ vap->iv_ifflags) & IFF_PROMISC) {
			/*
			 * Enable promiscuous mode when:
			 * 1. Interface is not a member of bridge, or
			 * 2. Requested by user, or
			 * 3. In monitor (or adhoc-demo) mode.
			 */
			if (ifp->if_bridge == NULL ||
			    (ifp->if_flags & IFF_PROMISC) != 0 ||
			    vap->iv_opmode == IEEE80211_M_MONITOR ||
			    (vap->iv_opmode == IEEE80211_M_AHDEMO &&
			    (vap->iv_caps & IEEE80211_C_TDMA) == 0)) {
				ieee80211_promisc(vap,
				    ifp->if_flags & IFF_PROMISC);
				vap->iv_ifflags ^= IFF_PROMISC;
			}
		}
		if ((ifp->if_flags ^ vap->iv_ifflags) & IFF_ALLMULTI) {
			ieee80211_allmulti(vap, ifp->if_flags & IFF_ALLMULTI);
			vap->iv_ifflags ^= IFF_ALLMULTI;
		}
		if (ifp->if_flags & IFF_UP) {
			/*
			 * Bring ourself up unless we're already operational.
			 * If we're the first vap and the parent is not up
			 * then it will automatically be brought up as a
			 * side-effect of bringing ourself up.
			 */
			if (vap->iv_state == IEEE80211_S_INIT) {
				if (ic->ic_nrunning == 0)
					wait = 1;
				ieee80211_start_locked(vap);
			}
		} else if (ieee80211_vap_ifp_check_is_running(vap)) {
			/*
			 * Stop ourself.  If we are the last vap to be
			 * marked down the parent will also be taken down.
			 */
			if (ic->ic_nrunning == 1)
				wait = 1;
			ieee80211_stop_locked(vap);
		}
		IEEE80211_UNLOCK(ic);
		/* Wait for parent ioctl handler if it was queued */
		if (wait) {
			ieee80211_waitfor_parent(ic);
			ieee80211_vap_sync_mac_address(vap);
		}
		break;
	case SIOCADDMULTI:
	case SIOCDELMULTI:
		/* ether_ioctl keeps the list; ENETRESET: it changed. */
		error = ether_ioctl(ifp, cmd, data);
		if (error == ENETRESET) {
			ieee80211_runtask(ic, &ic->ic_mcast_task);
			error = 0;
		}
		break;
	case SIOCSIFMEDIA:
	case SIOCGIFMEDIA:
		ifr = (struct ifreq *)data;
		error = ifmedia_ioctl(ifp, ifr, &vap->iv_media, cmd);
		break;
	case SIOCG80211:
		error = ieee80211_ioctl_get80211(vap, cmd,
				(struct ieee80211req *) data);
		break;
	case SIOCS80211:
		error = ieee80211_priv_check_vap_manage(cmd, vap, ifp);
		if (error != 0)
			break;
		ireq = (struct ieee80211req *)data;
		/*
		 * An application IE is copied in with the com lock held
		 * (setappie()).  A fault there would sleep for the pager
		 * with the lock that the stack's callouts wait for, so
		 * the pages are held in memory around the request.
		 * Lengths that setappie() refuses are left to it.
		 */
		wired = 0;
		if (ireq->i_type == IEEE80211_IOC_APPIE &&
		    ireq->i_len != 0 && ireq->i_len <= IEEE80211_MAX_APPIE) {
			wired = ireq->i_len;
			wdata = ireq->i_data;
			error = uvm_vslock(curproc->p_vmspace, wdata, wired,
			    VM_PROT_READ);
			if (error != 0)
				break;
		}
		error = ieee80211_ioctl_set80211(vap, cmd, ireq);
		if (wired != 0)
			uvm_vsunlock(curproc->p_vmspace, wdata, wired);
		break;
	case SIOCG80211STATS:
		ifr = (struct ifreq *)data;
		error = copyout(&vap->iv_stats, ifr->ifr_data,
		    sizeof(vap->iv_stats));
		break;
	case SIOCSIFMTU:
		ifr = (struct ifreq *)data;
		if (!(IEEE80211_MTU_MIN <= ifr->ifr_mtu &&
		    ifr->ifr_mtu <= IEEE80211_MTU_MAX))
			error = EINVAL;
		else
			ifp->if_mtu = ifr->ifr_mtu;
		break;
	case SIOCINITIFADDR:
		/*
		 * Handled here so that bringing the interface up goes
		 * through the stack, as SIOCSIFFLAGS does.
		 */
		ifa = (struct ifaddr *) data;
		if ((ifp->if_flags & IFF_UP) == 0) {
			ifp->if_flags |= IFF_UP;
			ieee80211_init(vap);
		}
#ifdef INET
		if (ifa->ifa_addr->sa_family == AF_INET)
			arp_ifinit(ifp, ifa);
#endif
		break;
	default:
		/*
		 * Pass unknown ioctls first to the driver, and if it
		 * returns ENOTTY, then to the generic Ethernet handler.
		 */
		if (ic->ic_ioctl != NULL &&
		    (error = ic->ic_ioctl(ic, cmd, data)) != ENOTTY)
			break;
		error = ether_ioctl(ifp, cmd, data);
		/* ENETRESET: nothing to reprogram in the stack. */
		if (error == ENETRESET)
			error = 0;
		break;
	}

	if (ic_used)
		ieee80211_com_vdecref(vap);

	return (error);
}
