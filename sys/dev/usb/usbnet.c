/*	$NetBSD: usbnet.c,v 1.122 2026/02/01 03:33:19 riastradh Exp $	*/

/*
 * Copyright (c) 2019 Matthew R. Green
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
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Common code shared between USB network drivers.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: usbnet.c,v 1.122 2026/02/01 03:33:19 riastradh Exp $");

#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/module.h>
#include <sys/atomic.h>
#include <sys/threadpool.h>
#include <sys/cpu.h>

#ifdef _KERNEL_OPT
#include "opt_netcons.h"
#endif
#if defined(NETCONS) || defined(NETCONS_NOAUTH)
#define	USBNET_NETCONS
#include <net/netcons.h>
#include <sys/intr.h>
#include <ddb/db_active.h>
#endif

#include <dev/usb/usbnet.h>
#include <dev/usb/usbdivar.h>	/* usb_needs_reattach */
#include <dev/usb/usbhist.h>

struct usbnet_cdata {
	struct usbnet_chain	*uncd_tx_chain;
	struct usbnet_chain	*uncd_rx_chain;

	int			uncd_tx_prod;
	int			uncd_tx_cnt;
};

struct usbnet_private {
	/*
	 * - unp_miilock protects the MII / media data and tick scheduling.
	 * - unp_rxlock protects the rx path and its data
	 * - unp_txlock protects the tx path and its data
	 *
	 * the lock ordering is:
	 *	ifnet lock -> unp_miilock
	 *		   -> unp_rxlock
	 *		   -> unp_txlock
	 *		   -> unp_mcastlock
	 */
	kmutex_t		unp_miilock;
	kmutex_t		unp_rxlock;
	kmutex_t		unp_txlock;

	kmutex_t		unp_mcastlock;
	bool			unp_mcastactive;

	struct usbnet_cdata	unp_cdata;

	struct ethercom		unp_ec;
	struct mii_data		unp_mii;
	struct usb_task		unp_ticktask;
	struct callout		unp_stat_ch;
	struct usbd_pipe	*unp_ep[USBNET_ENDPT_MAX];

	volatile bool		unp_dying;
	bool			unp_stopped;
	bool			unp_rxstopped;
	bool			unp_txstopped;
	bool			unp_attached;
	bool			unp_ifp_attached;
	bool			unp_link;

	int			unp_timer;

	/*
	 * Stall watchdog (usbnet_stall_check).  A device can go deaf
	 * while its USB transfers still complete: frames leave, none
	 * arrive, and nothing reports an error.
	 *
	 * unp_rxlock: when a frame last arrived, the running average
	 * of the gaps between frames (0: none arrived yet), how many
	 * transmissions had completed then, how many neighbours the
	 * interface had lost then (if_nud_lost), and the step taken
	 * last in this silence (USBNET_STALL_*).
	 * unp_txlock: transmissions completed, and transmit watchdog
	 * timeouts in a row.  unp_stall_backoff: how much longer than
	 * usual the next silence must last, after resets that brought
	 * nothing back.
	 *
	 * The reset (usbnet_reset): unp_miilock: it is scheduled or
	 * running, and why it was asked for.  It runs as a job of the
	 * system's thread pool, in a thread of its own while it runs:
	 * it sleeps for seconds, and it stops the tick, which runs in
	 * the USB task thread.
	 */
	uint64_t		unp_rx_last_ms;
	unsigned		unp_rx_gap_ms;
	unsigned		unp_rx_tx_mark;
	unsigned		unp_stall_step;
	unsigned		unp_rx_nud_mark;
	unsigned		unp_stall_probes;	/* asked, this silence */
	uint64_t		unp_stall_probe_ms;	/* and when last */
	volatile unsigned	unp_tx_done;
	unsigned		unp_tx_timeouts;
	unsigned		unp_stall_backoff;
	bool			unp_reset_queued;
	bool			unp_reset_asked;	/* by a driver: any way */
	bool			unp_reset_noplace;	/* not in place: found */
	bool			unp_halt_refused;	/* said (restart_rx) */

	/*
	 * A receive pipe known to be dead (unp_rxlock): how many of its
	 * transfers the host controller did not take when they were
	 * handed back, that it has told us (usbnet_rx_pipe_state, which
	 * sets unp_rx_givenup_ev) it has given the endpoint up, or
	 * that usbnet_restart_rx() left the interface without a pipe,
	 * and since when (usbnet_rx_dead_check).
	 */
	unsigned		unp_rx_refused;
	bool			unp_rx_givenup;
	bool			unp_rx_lost;
	volatile unsigned	unp_rx_givenup_ev;	/* told (atomic) */
	uint64_t		unp_rx_dead_ms;
	const char		*unp_reset_why;
	struct threadpool_job	unp_reset_job;
	struct threadpool	*unp_reset_pool;
	struct usbnet		*unp_un;
	struct evcnt		unp_ev_rxrestart;
	struct evcnt		unp_ev_rxdead;
	struct evcnt		unp_ev_reset;
	struct evcnt		unp_ev_reenum;
	struct evcnt		unp_ev_probe;

	unsigned short		unp_if_flags;
	unsigned		unp_number;

	krndsource_t		unp_rndsrc;

	struct timeval		unp_rx_notice;
	struct timeval		unp_tx_notice;
	struct timeval		unp_intr_notice;

#ifdef USBNET_NETCONS
	/*
	 * Network console transmit: transfers of its own on the TX pipe
	 * (the ifnet's chains stay the ifnet's), a bit each in
	 * unp_nc_busy while queued, and one mbuf to hand frames to the
	 * driver's uno_tx_prepare.  unp_nc_ready (under unp_txlock):
	 * the pipes are open and the transfers exist.
	 */
#define	USBNET_NC_NXFER	8
	struct usbnet_chain	unp_nc_chain[USBNET_NC_NXFER];
	volatile unsigned	unp_nc_busy;
	volatile unsigned	unp_nc_stuck;	/* polled, not seen done */
	bool			unp_nc_ready;
	struct mbuf		*unp_nc_m;
	void			*unp_nc_si;	/* runs netcons_intr */
#endif
};

#define un_cdata(un)	(&(un)->un_pri->unp_cdata)

#ifdef USBNET_NETCONS
static void usbnet_nc_input_done(struct usbnet *);
#endif

volatile unsigned usbnet_number;

static void usbnet_isowned_rx(struct usbnet *);
static void usbnet_isowned_tx(struct usbnet *);

static inline void
usbnet_isowned_mii(struct usbnet *un)
{
	KASSERT(mutex_owned(&un->un_pri->unp_miilock));
}

static int usbnet_modcmd(modcmd_t, void *);

#ifdef USB_DEBUG
#ifndef USBNET_DEBUG
#define usbnetdebug 0
#else
static int usbnetdebug = 0;
#endif /* USBNET_DEBUG */
#endif /* USB_DEBUG */

/* hw.usbnet.stall_reset: recover a device that has gone deaf.  */
static int usbnet_stall_reset = 1;

SYSCTL_SETUP(sysctl_hw_usbnet_setup, "sysctl hw.usbnet setup")
{
	int err;
	const struct sysctlnode *rnode;
	const struct sysctlnode *cnode;

	err = sysctl_createv(clog, 0, NULL, &rnode,
	    CTLFLAG_PERMANENT, CTLTYPE_NODE, "usbnet",
	    SYSCTL_DESCR("usbnet global controls"),
	    NULL, 0, NULL, 0, CTL_HW, CTL_CREATE, CTL_EOL);
	if (err)
		goto fail;

	err = sysctl_createv(clog, 0, &rnode, &cnode,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT,
	    "stall_reset", SYSCTL_DESCR("Restart the receive pipe of, then "
		"reset, a device that receives nothing while it transmits; "
		"reset one whose transmissions time out twice in a row "
		"(a receive pipe known to be dead is started anew either "
		"way)"),
	    NULL, 0, &usbnet_stall_reset, sizeof(usbnet_stall_reset),
	    CTL_CREATE, CTL_EOL);
	if (err)
		goto fail;

#if defined(USB_DEBUG) && defined(USBNET_DEBUG)
	/* control debugging printfs */
	err = sysctl_createv(clog, 0, &rnode, &cnode,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT,
	    "debug", SYSCTL_DESCR("Enable debugging output"),
	    NULL, 0, &usbnetdebug, sizeof(usbnetdebug), CTL_CREATE, CTL_EOL);
	if (err)
		goto fail;
#endif

	return;
fail:
	aprint_error("%s: sysctl_createv failed (err = %d)\n", __func__, err);
}

#define DPRINTF(FMT,A,B,C,D)	USBHIST_LOGN(usbnetdebug,1,FMT,A,B,C,D)
#define DPRINTFN(N,FMT,A,B,C,D)	USBHIST_LOGN(usbnetdebug,N,FMT,A,B,C,D)
#define USBNETHIST_FUNC()	USBHIST_FUNC()
#define USBNETHIST_CALLED(name)	USBHIST_CALLED(usbnetdebug)
#define USBNETHIST_CALLARGS(FMT,A,B,C,D) \
				USBHIST_CALLARGS(usbnetdebug,FMT,A,B,C,D)
#define USBNETHIST_CALLARGSN(N,FMT,A,B,C,D) \
				USBHIST_CALLARGSN(usbnetdebug,N,FMT,A,B,C,D)

/* Callback vectors. */

static void
uno_stop(struct usbnet *un, struct ifnet *ifp, int disable)
{
	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);
	if (un->un_ops->uno_stop)
		(*un->un_ops->uno_stop)(ifp, disable);
}

static int
uno_ioctl(struct usbnet *un, struct ifnet *ifp, u_long cmd, void *data)
{

	KASSERTMSG(cmd != SIOCADDMULTI, "%s", ifp->if_xname);
	KASSERTMSG(cmd != SIOCDELMULTI, "%s", ifp->if_xname);
	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);

	if (un->un_ops->uno_ioctl)
		return (*un->un_ops->uno_ioctl)(ifp, cmd, data);
	return 0;
}

static int
uno_override_ioctl(struct usbnet *un, struct ifnet *ifp, u_long cmd, void *data)
{

	switch (cmd) {
	case SIOCADDMULTI:
	case SIOCDELMULTI:
		break;
	default:
		KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);
	}

	return (*un->un_ops->uno_override_ioctl)(ifp, cmd, data);
}

static int
uno_init(struct usbnet *un, struct ifnet *ifp)
{
	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);
	return un->un_ops->uno_init ? (*un->un_ops->uno_init)(ifp) : 0;
}

static int
uno_read_reg(struct usbnet *un, int phy, int reg, uint16_t *val)
{
	usbnet_isowned_mii(un);
	return (*un->un_ops->uno_read_reg)(un, phy, reg, val);
}

static int
uno_write_reg(struct usbnet *un, int phy, int reg, uint16_t val)
{
	usbnet_isowned_mii(un);
	return (*un->un_ops->uno_write_reg)(un, phy, reg, val);
}

static void
uno_mii_statchg(struct usbnet *un, struct ifnet *ifp)
{
	usbnet_isowned_mii(un);
	(*un->un_ops->uno_statchg)(ifp);
}

static unsigned
uno_tx_prepare(struct usbnet *un, struct mbuf *m, struct usbnet_chain *c)
{
	usbnet_isowned_tx(un);
	return (*un->un_ops->uno_tx_prepare)(un, m, c);
}

static void
uno_rx_loop(struct usbnet *un, struct usbnet_chain *c, uint32_t total_len)
{
	usbnet_isowned_rx(un);
	(*un->un_ops->uno_rx_loop)(un, c, total_len);
}

static void
uno_tick(struct usbnet *un)
{
	if (un->un_ops->uno_tick)
		(*un->un_ops->uno_tick)(un);
}

static void
uno_intr(struct usbnet *un, usbd_status status)
{
	if (un->un_ops->uno_intr)
		(*un->un_ops->uno_intr)(un, status);
}

/* Interrupt handling. */

static struct mbuf *
usbnet_newbuf(size_t buflen)
{
	struct mbuf *m;

	if (buflen > MCLBYTES - ETHER_ALIGN)
		return NULL;

	MGETHDR(m, M_DONTWAIT, MT_DATA);
	if (m == NULL)
		return NULL;

	if (buflen > MHLEN - ETHER_ALIGN) {
		MCLGET(m, M_DONTWAIT);
		if (!(m->m_flags & M_EXT)) {
			m_freem(m);
			return NULL;
		}
	}

	m->m_len = m->m_pkthdr.len = ETHER_ALIGN + buflen;
	m_adj(m, ETHER_ALIGN);

	return m;
}

/*
 * usbnet_rxeof() is designed to be the done callback for rx completion.
 * it provides generic setup and finalisation, calls a different usbnet
 * rx_loop callback in the middle, which can use usbnet_enqueue() to
 * enqueue a packet for higher levels (or usbnet_input() if previously
 * using if_input() path.)
 */
void
usbnet_enqueue(struct usbnet * const un, uint8_t *buf, size_t buflen,
	       int csum_flags, uint32_t csum_data, int mbuf_flags)
{
	USBNETHIST_FUNC();
	struct ifnet * const ifp = usbnet_ifp(un);
	struct usbnet_private * const unp __unused = un->un_pri;
	struct mbuf *m;

	USBNETHIST_CALLARGSN(5, "%jd: enter: len=%ju csf %#jx mbf %#jx",
	    unp->unp_number, buflen, csum_flags, mbuf_flags);

	usbnet_isowned_rx(un);

#ifdef USBNET_NETCONS
	if (netcons_input(ifp, buf, buflen)) {
		usbnet_nc_input_done(un);
		return;
	}
#endif

	m = usbnet_newbuf(buflen);
	if (m == NULL) {
		DPRINTF("%jd: no memory", unp->unp_number, 0, 0, 0);
		if_statinc(ifp, if_ierrors);
		return;
	}
	MCLAIM(m, &unp->unp_ec.ec_rx_mowner);

	m_set_rcvif(m, ifp);
	m->m_pkthdr.csum_flags = csum_flags;
	m->m_pkthdr.csum_data = csum_data;
	m->m_flags |= mbuf_flags;
	memcpy(mtod(m, uint8_t *), buf, buflen);

	/* push the packet up */
	if_percpuq_enqueue(ifp->if_percpuq, m);
}

void
usbnet_input(struct usbnet * const un, uint8_t *buf, size_t buflen)
{
	USBNETHIST_FUNC();
	struct ifnet * const ifp = usbnet_ifp(un);
	struct usbnet_private * const unp __unused = un->un_pri;
	struct mbuf *m;

	USBNETHIST_CALLARGSN(5, "%jd: enter: buf %#jx len %ju",
	    unp->unp_number, (uintptr_t)buf, buflen, 0);

	usbnet_isowned_rx(un);

#ifdef USBNET_NETCONS
	if (netcons_input(ifp, buf, buflen)) {
		usbnet_nc_input_done(un);
		return;
	}
#endif

	m = usbnet_newbuf(buflen);
	if (m == NULL) {
		if_statinc(ifp, if_ierrors);
		return;
	}
	MCLAIM(m, &unp->unp_ec.ec_rx_mowner);

	m_set_rcvif(m, ifp);
	memcpy(mtod(m, char *), buf, buflen);

	/* push the packet up */
	if_input(ifp, m);
}

/*
 * Stall watchdog.
 */

/* Limits on how long a device may hear nothing while it transmits.  */
#define	USBNET_STALL_MIN_MS	2000	/* never less */
#define	USBNET_STALL_MAX_MS	8000	/* nor more, before backing off */
#define	USBNET_STALL_NOHIST_MS	3000	/* no rhythm known yet */
#define	USBNET_STALL_GAPS	4	/* times the usual gap */
#define	USBNET_STALL_ACTIVE_MS	2000	/* a gap under this is traffic */
#define	USBNET_STALL_TX		4	/* transfers sent unanswered */
#define	USBNET_STALL_BACKOFF	10	/* doublings at most (x1024) */
#define	USBNET_STALL_PROBE_MS	60000	/* between two askings at most */
#define	USBNET_STALL_ASKED_MS	5000	/* an asking's answers come within */

/* A receive pipe known to be dead is started anew this often. */
#define	USBNET_RX_DEAD_MS	60000

/* What the stall check finds is to be done (usbnet_stall_verdict). */
#define	USBNET_STALL_NONE	0
#define	USBNET_STALL_RESTART	1	/* the receive pipe anew */
#define	USBNET_STALL_RESET	2	/* the device, in place */
#define	USBNET_STALL_SAY	3	/* nothing left to try */
#define	USBNET_STALL_PROBE	4	/* ask whether the neighbours are there */

static int usbnet_if_init(struct ifnet *);
static void usbnet_stop(struct usbnet *, struct ifnet *, int);
static bool usbnet_reset_ask(struct usbnet * const, const char *, bool);
static void usbnet_reenumerate(struct usbnet * const);
static int usbnet_media_upd(struct ifnet *);
static int usbnet_rx_list_init(struct usbnet * const);
static void usbnet_rx_list_fini(struct usbnet * const);
static void usbnet_rx_start_locked(struct usbnet * const);

static uint64_t
usbnet_now_ms(void)
{
	struct timespec ts;

	getnanouptime(&ts);
	return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/*
 * The running average of the gaps between frames received while there
 * is traffic, in ms, with one more gap.  0 is "no rhythm known yet"
 * and nothing else: frames a fraction of a millisecond apart average
 * to 1.
 */
static unsigned
usbnet_stall_gap(unsigned avg_ms, uint64_t gap_ms)
{

	/*
	 * A longer gap is idleness, not the rhythm of the traffic: it
	 * says nothing of how soon a frame is due while frames go out,
	 * and is left out altogether.
	 */
	if (gap_ms >= USBNET_STALL_ACTIVE_MS)
		return avg_ms;
	if (avg_ms != 0)
		gap_ms = (7 * (uint64_t)avg_ms + gap_ms) / 8;
	return MAX(1, (unsigned)gap_ms);
}

/* A frame arrived (unp_rxlock): note when, and the gap before it.  */
static void
usbnet_rx_seen(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;
	const uint64_t now = usbnet_now_ms();
	uint64_t gap = now - unp->unp_rx_last_ms;

	KASSERT(mutex_owned(&unp->unp_rxlock));
	unp->unp_rx_gap_ms = usbnet_stall_gap(unp->unp_rx_gap_ms, gap);
	unp->unp_rx_last_ms = now;
	unp->unp_rx_tx_mark = atomic_load_relaxed(&unp->unp_tx_done);
	unp->unp_rx_nud_mark =
	    atomic_load_relaxed(&usbnet_ifp(un)->if_nud_lost);
	unp->unp_stall_step = USBNET_STALL_NONE;
	/*
	 * Traffic again: the next silence is asked about at once.  A
	 * frame after a long gap leaves the askings as far apart as
	 * they were, and so do the frames that follow an asking: the
	 * neighbours' answers are no traffic.
	 */
	if (gap < USBNET_STALL_ACTIVE_MS &&
	    now - unp->unp_stall_probe_ms >= USBNET_STALL_ASKED_MS)
		unp->unp_stall_probes = 0;
	if (atomic_load_relaxed(&unp->unp_stall_backoff) != 0)
		atomic_store_relaxed(&unp->unp_stall_backoff, 0);
}

/* How the receive and transmit pipes stand, for the log.  */
static void
usbnet_print_pipes(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;
	struct usbd_pipe * const rx = unp->unp_ep[USBNET_ENDPT_RX];
	struct usbd_pipe * const tx = unp->unp_ep[USBNET_ENDPT_TX];
	struct usbd_pipe_info ri, ti;

	if (rx == NULL || tx == NULL)
		return;
	usbd_get_pipe_info(rx, &ri);
	usbd_get_pipe_info(tx, &ti);
	device_printf(un->un_dev, "receive endpoint %s, %u transfers "
	    "waiting; transmit endpoint %s, %u waiting\n",
	    usbd_epstate_name(ri.upi_epstate), ri.upi_queued,
	    usbd_epstate_name(ti.upi_epstate), ti.upi_queued);
}

/*
 * usbnet_reset(un, why)
 *
 *	Ask for the device to be reset and set up again as it was at
 *	attach, with the interface kept: its addresses, routes and
 *	listeners stay, and so does whatever is stacked on it.  The
 *	reset is done later, from a thread of its own
 *	(usbnet_reset_job); this only asks, and may be called from
 *	where sleeping is not allowed for long.
 *
 *	Nothing is done unless the interface is running, nor if a
 *	reset is already on its way.  The caller holds the softc: the
 *	tick runs only while the interface runs, and a driver's own
 *	callers must be gone before it calls usbnet_detach
 *	(tests/models/usb/UsbnetReset.tla).
 */
void
usbnet_reset(struct usbnet * const un, const char *why)
{

	usbnet_reset_ask(un, why, true);
}

/*
 * asked: a driver, for its user, asks (usbnet_reset): a device that
 * cannot be reset in place is detached and attached anew instead.
 * Not so for the watchdogs: what they know does not justify taking the
 * interface away.
 */
static bool
usbnet_reset_ask(struct usbnet * const un, const char *why, bool asked)
{
	struct usbnet_private * const unp = un->un_pri;
	bool done = false;

	mutex_enter(&unp->unp_miilock);
	if (unp->unp_reset_pool != NULL && !unp->unp_stopped &&
	    !usbnet_isdying(un) && !unp->unp_reset_queued) {
		unp->unp_reset_queued = true;
		unp->unp_reset_why = why;
		unp->unp_reset_asked = asked;
		threadpool_schedule_job(unp->unp_reset_pool,
		    &unp->unp_reset_job);
		done = true;
	} else if (unp->unp_reset_queued)
		done = true;	/* one is on its way */
	mutex_exit(&unp->unp_miilock);
	return done;
}

/*
 * usbnet_reset_stopped(un, why)
 *
 *	The device reset in place while its interface is down, for a
 *	driver's uno_init to call (IFNET_LOCK held, the interface not
 *	running) when it finds that the device does not answer and
 *	nothing but a reset will make it: the device is reset and the
 *	chip set up as the attach routine did (uno_reset); uno_init
 *	then goes on.  Without this a device that stopped answering
 *	while its interface was down could not be brought up again:
 *	usbnet_reset() acts on a running interface only.
 *
 *	0, or an error with which uno_init fails; a device that cannot
 *	be reset in place is detached and attached anew.
 */
int
usbnet_reset_stopped(struct usbnet * const un, const char *why)
{
	struct usbnet_private * const unp = un->un_pri;
	struct ifnet * const ifp = usbnet_ifp(un);
	usbd_status err;
	int error;

	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);
	KASSERTMSG((ifp->if_flags & IFF_RUNNING) == 0, "%s", ifp->if_xname);

	if (usbnet_isdying(un))
		return EIO;
	device_printf(un->un_dev, "%s: resetting the device\n", why);
	unp->unp_ev_reset.ev_count++;
	if (un->un_ops->uno_reset == NULL) {
		device_printf(un->un_dev,
		    "no reset in place: attaching it anew\n");
		usbnet_reenumerate(un);
		return EIO;
	}
	err = usbd_reset_device(un->un_udev);
	switch (err) {
	case USBD_NORMAL_COMPLETION:
		break;
	case USBD_CANCELLED:
		return EIO;
	case USBD_INVAL:
	case USBD_IN_USE:
		device_printf(un->un_dev,
		    "no reset in place (%s): attaching it anew\n",
		    usbd_errstr(err));
		usbnet_reenumerate(un);
		return EIO;
	default:
		/* The hub is detaching it already. */
		device_printf(un->un_dev,
		    "reset failed (%s): it is attached anew\n",
		    usbd_errstr(err));
		unp->unp_ev_reenum.ev_count++;
		return EIO;
	}
	if (usbnet_isdying(un))
		return EIO;
	error = (*un->un_ops->uno_reset)(un);
	if (error) {
		device_printf(un->un_dev, "did not start after its reset "
		    "(error %d): attaching it anew\n", error);
		usbnet_reenumerate(un);
		return error;
	}
	device_printf(un->un_dev, "reset done\n");
	return 0;
}

/*
 * The device cannot be reset in place, or did not start again after
 * it: have the hub detach it and attach it anew.  The interface that
 * attaches then is a new one.
 */
static void
usbnet_reenumerate(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;

	unp->unp_ev_reenum.ev_count++;
	usb_needs_reattach(un->un_udev);
}

/*
 * The reset, with IFNET_LOCK held and the interface running: stop it,
 * reset the device (usbd_reset_device), have the driver set the chip
 * up as its attach routine did (uno_reset), and start the interface
 * as "ifconfig up" does, with its media selected again.  Said first
 * in the message buffer: the device may carry the console.
 *
 * A driver without uno_reset has not said how to set its device up
 * from nothing, and a host controller may be unable to reset a device
 * in place: such a device is detached and attached anew instead.
 */
static void
usbnet_reset_locked(struct usbnet * const un, const char *why, bool asked)
{
	struct usbnet_private * const unp = un->un_pri;
	struct ifnet * const ifp = usbnet_ifp(un);
	struct mii_data * const mii = usbnet_mii(un);
	usbd_status err;
	int error;

	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);

	/* Only on request is a device without it attached anew. */
	if (un->un_ops->uno_reset == NULL && !asked)
		return;

	device_printf(un->un_dev, "%s: resetting the device\n", why);
	unp->unp_ev_reset.ev_count++;

	usbnet_stop(un, ifp, 1);

	if (un->un_ops->uno_reset == NULL) {
		device_printf(un->un_dev,
		    "no reset in place: attaching it anew\n");
		usbnet_reenumerate(un);
		return;
	}

	err = usbd_reset_device(un->un_udev);
	switch (err) {
	case USBD_NORMAL_COMPLETION:
		break;
	case USBD_CANCELLED:
		/* It is being detached. */
		return;
	case USBD_INVAL:
	case USBD_IN_USE:
		/* Nothing was done to it. */
		if (!asked) {
			device_printf(un->un_dev,
			    "no reset in place (%s): left as it is\n",
			    usbd_errstr(err));
			/* The watchdogs do not try again. */
			unp->unp_reset_noplace = true;
			(void)usbnet_if_init(ifp);
			return;
		}
		device_printf(un->un_dev,
		    "no reset in place (%s): attaching it anew\n",
		    usbd_errstr(err));
		usbnet_reenumerate(un);
		return;
	default:
		/* The hub is detaching it already. */
		device_printf(un->un_dev,
		    "reset failed (%s): it is attached anew\n",
		    usbd_errstr(err));
		unp->unp_ev_reenum.ev_count++;
		return;
	}

	if (usbnet_isdying(un))
		return;

	error = (*un->un_ops->uno_reset)(un);
	if (error == 0)
		error = usbnet_if_init(ifp);
	if (error) {
		if (!usbnet_isdying(un)) {
			device_printf(un->un_dev, "did not start after its "
			    "reset (error %d): attaching it anew\n", error);
			usbnet_reenumerate(un);
		}
		return;
	}

	/*
	 * The PHY starts from its reset too: the media chosen for the
	 * interface again, and no frame until the link is up.
	 */
	if (mii) {
		mutex_enter(&unp->unp_miilock);
		(void)usbnet_media_upd(ifp);
		mutex_exit(&unp->unp_miilock);
	}

	device_printf(un->un_dev, "reset done\n");
}

static void
usbnet_reset_job(struct threadpool_job *job)
{
	struct usbnet_private * const unp =
	    container_of(job, struct usbnet_private, unp_reset_job);
	struct usbnet * const un = unp->unp_un;
	struct ifnet * const ifp = usbnet_ifp(un);
	const char *why;
	bool asked;

	IFNET_LOCK(ifp);
	mutex_enter(&unp->unp_miilock);
	why = unp->unp_reset_why;
	asked = unp->unp_reset_asked;
	mutex_exit(&unp->unp_miilock);
	if (!usbnet_isdying(un) && (ifp->if_flags & IFF_RUNNING) != 0)
		usbnet_reset_locked(un, why, asked);
	IFNET_UNLOCK(ifp);

	/* Another may be asked for from here on. */
	mutex_enter(&unp->unp_miilock);
	unp->unp_reset_queued = false;
	threadpool_job_done(job);
	mutex_exit(&unp->unp_miilock);
}

/*
 * From the host controller, with its lock held: noted and no more --
 * unp_rxlock is held around usbd_transfer, which takes that lock.
 * The tick reads it.  The pipe is closed, which ends these calls,
 * before the softc goes.
 */
static void
usbnet_rx_pipe_state(struct usbd_pipe *pipe, void *arg, int state)
{
	struct usbnet * const un = arg;

	atomic_store_relaxed(&un->un_pri->unp_rx_givenup_ev,
	    state == USBD_EP_GIVENUP);
}

/*
 * Start the receive side anew, from the tick task: its transfers
 * taken back, the pipe closed and opened again -- which gives the
 * host controller a fresh endpoint, whatever state the old one was
 * left in (halted after an error nobody cleared, say) -- and the halt
 * cleared on the device, which puts its data toggle or sequence
 * number where that of a pipe just opened is.  The device keeps its
 * registers and the interface keeps running.
 *
 * A device that answers the request with a stall says that the
 * endpoint is not there in the state it is in (USB 2.0, 9.4.5): it has
 * lost its configuration -- a device that restarted by itself is deaf
 * in just this way -- or it does not do the request at all, as some
 * do not though they must.  GET_CONFIGURATION, which every state
 * answers, tells the two apart.
 *
 * usbnet_stop() waits for the tick task before it touches the pipes;
 * if it has begun meanwhile, the receive side is left stopped for it.
 * NULL, or why the pipe could not be started again -- which is more
 * than silence, and has the device reset, in place or not.
 */
static const char *
usbnet_restart_rx(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;
	struct usbd_pipe *pipe = unp->unp_ep[USBNET_ENDPT_RX];
	const usb_config_descriptor_t *cd;
	const char *why;
	uint8_t conf;
	usbd_status err;

	mutex_enter(&unp->unp_rxlock);
	if (unp->unp_rx_lost) {
		/* An earlier run left no pipe: from the opening on. */
		KASSERT(unp->unp_rxstopped);
		KASSERT(pipe == NULL);
		unp->unp_rx_lost = false;
	} else if (unp->unp_rxstopped || pipe == NULL) {
		mutex_exit(&unp->unp_rxlock);
		return NULL;	/* stopping: nothing to do */
	}
	/* Completions give their transfers back from here on. */
	unp->unp_rxstopped = true;
	mutex_exit(&unp->unp_rxlock);

	if (pipe != NULL) {
		usbd_abort_pipe(pipe);
		usbnet_rx_list_fini(un);
		usbd_close_pipe(pipe);
		unp->unp_ep[USBNET_ENDPT_RX] = NULL;
	}

	err = usbd_open_pipe(un->un_iface, un->un_ed[USBNET_ENDPT_RX],
	    USBD_EXCLUSIVE_USE | USBD_MPSAFE, &unp->unp_ep[USBNET_ENDPT_RX]);
	if (err) {
		device_printf(un->un_dev, "receive pipe: open failed: %s\n",
		    usbd_errstr(err));
		why = "its receive pipe does not open";
		goto fail;
	}
	atomic_store_relaxed(&unp->unp_rx_givenup_ev, 0);
	usbd_pipe_set_state_callback(unp->unp_ep[USBNET_ENDPT_RX],
	    usbnet_rx_pipe_state, un);
	err = usbd_clear_endpoint_stall(unp->unp_ep[USBNET_ENDPT_RX]);
	if (err == USBD_STALLED) {
		cd = usbd_get_config_descriptor(un->un_udev);
		conf = 0;
		err = usbd_get_config(un->un_udev, &conf);
		if (err || cd == NULL || conf != cd->bConfigurationValue) {
			if (err)
				device_printf(un->un_dev, "receive pipe: the "
				    "device refuses to clear the endpoint's "
				    "halt and does not tell its "
				    "configuration: %s\n", usbd_errstr(err));
			else
				device_printf(un->un_dev, "receive pipe: the "
				    "device refuses to clear the endpoint's "
				    "halt: it is in configuration %u, not "
				    "%u\n", conf,
				    cd ? cd->bConfigurationValue : 0);
			why = "it has lost its configuration";
			goto fail;
		}
		/* Said once: such a device does it every time. */
		if (!unp->unp_halt_refused) {
			unp->unp_halt_refused = true;
			device_printf(un->un_dev, "receive pipe: the device "
			    "refuses to clear the endpoint's halt, with its "
			    "configuration intact: the new pipe is used\n");
		}
	} else if (err) {
		device_printf(un->un_dev, "receive pipe: clearing the "
		    "endpoint's halt failed: %s\n", usbd_errstr(err));
		why = "its receive pipe does not open";
		goto fail;
	}
	if (usbnet_rx_list_init(un)) {
		device_printf(un->un_dev, "receive pipe: no transfers\n");
		why = "its receive pipe does not open";
		goto fail;
	}

	mutex_enter(&unp->unp_rxlock);
	/*
	 * usbnet_stop() sets unp_stopped before it takes unp_rxlock
	 * to stop the receive side: seen here, or else it has yet to
	 * stop the receive side, after this.
	 */
	if (!unp->unp_stopped && !usbnet_isdying(un))
		usbnet_rx_start_locked(un);
	mutex_exit(&unp->unp_rxlock);

	return NULL;

fail:
	/*
	 * The interface is left without a receive pipe, in one state
	 * whatever failed.  The device's reset, which the caller asks
	 * for where it may, opens it with the others; where that does
	 * not come, usbnet_rx_dead_check() has this tried again.
	 */
	usbnet_rx_list_fini(un);
	if (unp->unp_ep[USBNET_ENDPT_RX] != NULL) {
		usbd_close_pipe(unp->unp_ep[USBNET_ENDPT_RX]);
		unp->unp_ep[USBNET_ENDPT_RX] = NULL;
	}
	mutex_enter(&unp->unp_rxlock);
	unp->unp_rx_lost = true;
	unp->unp_rx_dead_ms = usbnet_now_ms();
	mutex_exit(&unp->unp_rxlock);
	return why;
}

/*
 * A receive pipe known to be dead: the host controller has given the
 * endpoint up, error after error -- it then takes no transfer handed
 * to the pipe, and one that was already waiting on it when that
 * happened stays there and never completes, so the controller tells
 * us (usbnet_rx_pipe_state; one that cannot is never heard from, and
 * nothing changes for it) --, or it did not take a transfer
 * for another reason, or no pipe could be opened when the last one
 * was closed.  That is not the silence
 * the stall watchdog weighs, which may be the network's: nothing can
 * arrive, whatever the neighbours do, and nothing below will change
 * that by itself.  So the pipe is started anew, slowly, every
 * USBNET_RX_DEAD_MS for as long as it stays so, whether the stall
 * watchdog is switched on (it is usually there first, if anything is
 * sent) or off: hw.usbnet.stall_reset=0 says not to act on silence,
 * not to leave a dead pipe dead -- on a machine whose root is on this
 * interface that would be for good.  The device is reset only where
 * the switch allows it.
 */
static void
usbnet_rx_refused(struct usbnet * const un, usbd_status err)
{
	struct usbnet_private * const unp = un->un_pri;

	KASSERT(mutex_owned(&unp->unp_rxlock));

	if (unp->unp_rx_refused++ != 0)
		return;
	unp->unp_rx_dead_ms = usbnet_now_ms();
	device_printf(un->un_dev, "receive pipe: a transfer was not taken "
	    "(%s): the pipe is started anew in %u s, if nothing else has "
	    "by then\n", usbd_errstr(err), USBNET_RX_DEAD_MS / 1000);
}

static void
usbnet_rx_dead_check(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;
	struct ifnet * const ifp = usbnet_ifp(un);
	const uint64_t now = usbnet_now_ms();
	unsigned refused;
	const char *why;
	bool lost, givenup = false, first = false;

	if (usbnet_isdying(un) || (ifp->if_flags & IFF_RUNNING) == 0)
		return;
	givenup = atomic_load_relaxed(&unp->unp_rx_givenup_ev) != 0;

	mutex_enter(&unp->unp_rxlock);
	refused = unp->unp_rx_refused;
	lost = unp->unp_rx_lost;
	if (!givenup) {
		/* Never told, or taken up again since. */
		unp->unp_rx_givenup = false;
	} else if (!unp->unp_rx_givenup && !unp->unp_rxstopped) {
		unp->unp_rx_givenup = true;
		/* Unless a refused transfer has started the time. */
		if (refused == 0) {
			unp->unp_rx_dead_ms = now;
			first = true;
		}
	}
	givenup = unp->unp_rx_givenup;
	if ((refused == 0 && !lost && !givenup) ||
	    (unp->unp_rxstopped && !lost) ||
	    now - unp->unp_rx_dead_ms < USBNET_RX_DEAD_MS) {
		mutex_exit(&unp->unp_rxlock);
		if (first)
			device_printf(un->un_dev, "receive pipe: the host "
			    "controller has given its endpoint up: the pipe "
			    "is started anew in %u s, if nothing else has "
			    "by then\n", USBNET_RX_DEAD_MS / 1000);
		return;
	}
	unp->unp_rx_dead_ms = now;
	mutex_exit(&unp->unp_rxlock);

	if (lost)
		device_printf(un->un_dev, "no receive pipe for %u s: "
		    "opening one\n", USBNET_RX_DEAD_MS / 1000);
	else
		device_printf(un->un_dev, "receive endpoint %s, %u of %u "
		    "receive transfers not taken, for %u s: starting the "
		    "receive pipe anew\n",
		    givenup ? "given up by the host controller" : "in use",
		    refused, un->un_rx_list_cnt, USBNET_RX_DEAD_MS / 1000);
	usbnet_print_pipes(un);
	unp->unp_ev_rxdead.ev_count++;

	if ((why = usbnet_restart_rx(un)) == NULL)
		return;
	if (usbnet_stall_reset && usbnet_reset_ask(un, why, true))
		return;
	device_printf(un->un_dev, "%s: tried again in %u s\n", why,
	    USBNET_RX_DEAD_MS / 1000);
}

/*
 * Has the device gone deaf?  What the tick knows, and what is to be
 * done about it: nothing, the receive pipe started anew, the device
 * reset in place, or -- nothing left to try -- that said.
 *
 * Silence alone says nothing: on a network that has nothing to say,
 * frames leave, their transfers complete, and none arrives, for as
 * long as one likes.  A deaf device shows in that a neighbour which
 * had answered stops answering: the stack probes a neighbour it has
 * not heard from when it sends to it, and counts the ones that fail
 * (if_nud_lost).  So, all of:
 * - frames went out and their transfers completed (unanswered, at
 *   least USBNET_STALL_TX);
 * - none arrived for a few times the gap between frames that this
 *   interface has under traffic (gap_ms; 0: not known yet), two to
 *   eight seconds, doubled for each reset that brought nothing back
 *   (backoff);
 * - a neighbour was lost since the last frame arrived (lost).
 * The stack would find that out in its own time, half a minute and
 * more; so when the first two hold and no neighbour is lost, it is
 * asked to probe the neighbours in use now (nd_probe_now): within
 * some three seconds one of them answers, which is a frame received,
 * or is lost.  The silence is no more than the occasion to ask, so
 * the limit can be short: asking in vain costs a few probes.  While
 * the answers are all that arrives, or nobody is in use, it is asked
 * again after twice as long each time, a minute at most (probes,
 * since_probe_ms); frames closer together than idleness is taken to
 * begin at (usbnet_rx_seen) end that.
 * A neighbour that goes away on a network otherwise silent looks the
 * same; what is done then costs little and does no harm.
 *
 * The cheaper step first: the receive pipe is started anew, which
 * cures what is wrong on the host's side of it.  If the silence lasts
 * as long again, the device is reset where it can be reset in place
 * (can_reset).  It is never detached and attached anew for this: that
 * would take the interface and all that is configured on it away, on
 * no more than the above.
 */
static int
usbnet_stall_verdict(uint64_t silent_ms, unsigned gap_ms, unsigned unanswered,
    unsigned backoff, unsigned lost, unsigned probes, uint64_t since_probe_ms,
    int step, bool can_reset)
{
	uint64_t limit;

	if (gap_ms == 0)
		limit = USBNET_STALL_NOHIST_MS;
	else
		limit = MIN(MAX((uint64_t)gap_ms * USBNET_STALL_GAPS,
		    USBNET_STALL_MIN_MS), USBNET_STALL_MAX_MS);
	limit <<= MIN(backoff, USBNET_STALL_BACKOFF);
	if (unanswered < USBNET_STALL_TX || silent_ms < limit)
		return USBNET_STALL_NONE;
	if (lost == 0) {
		if (probes != 0 && since_probe_ms <
		    MIN(limit << MIN(probes, USBNET_STALL_BACKOFF),
		    USBNET_STALL_PROBE_MS))
			return USBNET_STALL_NONE;
		return USBNET_STALL_PROBE;
	}
	switch (step) {
	case USBNET_STALL_NONE:
		return USBNET_STALL_RESTART;
	case USBNET_STALL_SAY:
		return USBNET_STALL_NONE;
	default:
		return can_reset ? USBNET_STALL_RESET : USBNET_STALL_SAY;
	}
}

/*
 * From the tick: the above, and its verdict carried out.  What the
 * host controller says of the endpoints is logged each time: it tells
 * which side was stuck.
 */
static void
usbnet_stall_check(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;
	struct ifnet * const ifp = usbnet_ifp(un);
	const bool can_reset = un->un_ops->uno_reset != NULL &&
	    unp->unp_reset_pool != NULL && !unp->unp_reset_noplace;
	uint64_t now, silent;
	unsigned unanswered, backoff, lost, nprobed;
	const char *why;
	int step, v;

	if (!usbnet_stall_reset || usbnet_isdying(un) ||
	    (ifp->if_flags & IFF_RUNNING) == 0 || !unp->unp_link)
		return;

	backoff = atomic_load_relaxed(&unp->unp_stall_backoff);

	mutex_enter(&unp->unp_rxlock);
	now = usbnet_now_ms();
	silent = now - unp->unp_rx_last_ms;
	unanswered = atomic_load_relaxed(&unp->unp_tx_done) -
	    unp->unp_rx_tx_mark;
	lost = atomic_load_relaxed(&ifp->if_nud_lost) - unp->unp_rx_nud_mark;
	step = unp->unp_stall_step;
	v = unp->unp_rxstopped ? USBNET_STALL_NONE :
	    usbnet_stall_verdict(silent, unp->unp_rx_gap_ms, unanswered,
		backoff, lost, unp->unp_stall_probes,
		now - unp->unp_stall_probe_ms, step, can_reset);
	if (v == USBNET_STALL_NONE) {
		mutex_exit(&unp->unp_rxlock);
		return;
	}
	if (v == USBNET_STALL_PROBE) {
		mutex_exit(&unp->unp_rxlock);
		/*
		 * No lock of ours held: the stack's are taken.  Said in
		 * a counter, not a line: on a network where the answers
		 * come, this is all that happens, time and again.
		 */
		if (nd_probe_now(ifp, &nprobed) == 0) {
			unp->unp_ev_probe.ev_count++;
			mutex_enter(&unp->unp_rxlock);
			unp->unp_stall_probe_ms = now;
			if (unp->unp_stall_probes < UINT_MAX)
				unp->unp_stall_probes++;
			mutex_exit(&unp->unp_rxlock);
		}
		return;
	}
	/* The next step waits as long again, for as many sent. */
	unp->unp_stall_step = v;
	unp->unp_rx_last_ms = now;
	unp->unp_rx_tx_mark = atomic_load_relaxed(&unp->unp_tx_done);
	mutex_exit(&unp->unp_rxlock);

	device_printf(un->un_dev, "nothing received for %ju ms while %u "
	    "transfers were sent and %u neighbour%s stopped answering\n",
	    (uintmax_t)silent, unanswered, lost, lost == 1 ? "" : "s");
	usbnet_print_pipes(un);

	switch (v) {
	case USBNET_STALL_RESTART:
		unp->unp_ev_rxrestart.ev_count++;
		device_printf(un->un_dev, "starting the receive pipe anew\n");
		/*
		 * A pipe that cannot be opened again, or a device that
		 * has lost its configuration, is more than silence: the
		 * device is reset, in place where that can be done, and
		 * attached anew where not -- there is no interface to
		 * keep on a device that is not configured.
		 */
		if ((why = usbnet_restart_rx(un)) != NULL &&
		    !usbnet_reset_ask(un, why, true))
			device_printf(un->un_dev, "no reset could be asked "
			    "for: the receive pipe is tried again in %u "
			    "s\n", USBNET_RX_DEAD_MS / 1000);
		break;
	case USBNET_STALL_RESET:
		atomic_store_relaxed(&unp->unp_stall_backoff, backoff + 1);
		usbnet_reset_ask(un, "receives nothing", false);
		break;
	case USBNET_STALL_SAY:
		device_printf(un->un_dev, "still nothing received; this "
		    "device cannot be reset in place: left as it is\n");
		break;
	}
}

/*
 * A frame has been uploaded: pass the resulting mbuf chain up to
 * the higher level protocols.
 */
static void
usbnet_rxeof(struct usbd_xfer *xfer, void *priv, usbd_status status)
{
	USBNETHIST_FUNC();
	struct usbnet_chain * const c = priv;
	struct usbnet * const un = c->unc_un;
	struct usbnet_private * const unp = un->un_pri;
	uint32_t total_len;

	USBNETHIST_CALLARGSN(5, "%jd: enter: status %#jx xfer %#jx",
	    unp->unp_number, status, (uintptr_t)xfer, 0);

	mutex_enter(&unp->unp_rxlock);

	if (usbnet_isdying(un) || unp->unp_rxstopped ||
	    status == USBD_INVAL || status == USBD_NOT_STARTED ||
	    status == USBD_CANCELLED)
		goto out;

	if (status != USBD_NORMAL_COMPLETION) {
		if (usbd_ratecheck(&unp->unp_rx_notice))
			device_printf(un->un_dev, "usb errors on rx: %s\n",
			    usbd_errstr(status));
		if (status == USBD_STALLED)
			usbd_clear_endpoint_stall_async(unp->unp_ep[USBNET_ENDPT_RX]);
		goto done;
	}

	usbd_get_xfer_status(xfer, NULL, NULL, &total_len, NULL);

	if (total_len > un->un_rx_bufsz) {
		device_printf(un->un_dev,
		    "rxeof: too large transfer (%u > %u)\n",
		    total_len, un->un_rx_bufsz);
		goto done;
	}

	uno_rx_loop(un, c, total_len);
	usbnet_isowned_rx(un);
	if (total_len > 0)
		usbnet_rx_seen(un);

done:
	if (usbnet_isdying(un) || unp->unp_rxstopped)
		goto out;

	mutex_exit(&unp->unp_rxlock);

	/* Setup new transfer. */
	usbd_setup_xfer(xfer, c, c->unc_buf, un->un_rx_bufsz,
	    un->un_rx_xfer_flags, USBD_NO_TIMEOUT, usbnet_rxeof);
	status = usbd_transfer(xfer);
	if (status != USBD_IN_PROGRESS && status != USBD_NORMAL_COMPLETION) {
		/* It is off the pipe, and nothing brings it back. */
		mutex_enter(&unp->unp_rxlock);
		if (!usbnet_isdying(un) && !unp->unp_rxstopped)
			usbnet_rx_refused(un, status);
		mutex_exit(&unp->unp_rxlock);
	}
	return;

out:
	mutex_exit(&unp->unp_rxlock);
}

static void
usbnet_txeof(struct usbd_xfer *xfer, void *priv, usbd_status status)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct usbnet_chain * const c = priv;
	struct usbnet * const un = c->unc_un;
	struct usbnet_cdata * const cd = un_cdata(un);
	struct usbnet_private * const unp = un->un_pri;
	struct ifnet * const ifp = usbnet_ifp(un);

	USBNETHIST_CALLARGSN(5, "%jd: enter: status %#jx xfer %#jx",
	    unp->unp_number, status, (uintptr_t)xfer, 0);

#ifdef USBNET_NETCONS
	/*
	 * In ddb or after a panic, polling may complete this while the
	 * lock's owner is a thread that cannot run (preempted by the
	 * soft interrupt ddb was entered from): go on without it then,
	 * as nothing else runs.
	 */
	bool locked = true;

	if (netcons_forcing())
		locked = mutex_tryenter(&unp->unp_txlock);
	else
		mutex_enter(&unp->unp_txlock);
#define	USBNET_TXEOF_UNLOCK()	do {					\
	if (locked)							\
		mutex_exit(&unp->unp_txlock);				\
} while (0)
#else
	mutex_enter(&unp->unp_txlock);
#define	USBNET_TXEOF_UNLOCK()	mutex_exit(&unp->unp_txlock)
#endif
	if (unp->unp_txstopped || usbnet_isdying(un)) {
		USBNET_TXEOF_UNLOCK();
		return;
	}

	KASSERT(cd->uncd_tx_cnt > 0);
	cd->uncd_tx_cnt--;

	unp->unp_timer = 0;

	switch (status) {
	case USBD_NOT_STARTED:
	case USBD_CANCELLED:
		break;

	case USBD_NORMAL_COMPLETION:
		if_statinc(ifp, if_opackets);
		atomic_store_relaxed(&unp->unp_tx_done,
		    unp->unp_tx_done + 1);
		unp->unp_tx_timeouts = 0;
		break;

	default:

		if_statinc(ifp, if_oerrors);
		if (usbd_ratecheck(&unp->unp_tx_notice))
			device_printf(un->un_dev, "usb error on tx: %s\n",
			    usbd_errstr(status));
		if (status == USBD_STALLED)
			usbd_clear_endpoint_stall_async(unp->unp_ep[USBNET_ENDPT_TX]);
		break;
	}

	USBNET_TXEOF_UNLOCK();
#undef	USBNET_TXEOF_UNLOCK

	if (status == USBD_NORMAL_COMPLETION && !IFQ_IS_EMPTY(&ifp->if_snd))
		(*ifp->if_start)(ifp);
}

static void
usbnet_pipe_intr(struct usbd_xfer *xfer, void *priv, usbd_status status)
{
	USBNETHIST_FUNC();
	struct usbnet * const un = priv;
	struct usbnet_private * const unp = un->un_pri;
	struct usbnet_intr * const uni __unused = un->un_intr;

	if (usbnet_isdying(un) ||
	    status == USBD_INVAL || status == USBD_NOT_STARTED ||
	    status == USBD_CANCELLED) {
		USBNETHIST_CALLARGS("%jd: uni %#jx dying %#jx status %#jx",
		    unp->unp_number, (uintptr_t)uni,
		    usbnet_isdying(un), status);
		return;
	}

	if (status != USBD_NORMAL_COMPLETION) {
		if (usbd_ratecheck(&unp->unp_intr_notice)) {
			device_printf(un->un_dev, "usb error on intr: %s\n",
			    usbd_errstr(status));
		}
		if (status == USBD_STALLED)
			usbd_clear_endpoint_stall_async(unp->unp_ep[USBNET_ENDPT_INTR]);
		USBNETHIST_CALLARGS("%jd: not normal status %#jx",
		    unp->unp_number, status, 0, 0);
		return;
	}

	uno_intr(un, status);
}

static void
usbnet_start_locked(struct ifnet *ifp)
{
	USBNETHIST_FUNC();
	struct usbnet * const un = ifp->if_softc;
	struct usbnet_cdata * const cd = un_cdata(un);
	struct usbnet_private * const unp = un->un_pri;
	struct mbuf *m;
	unsigned length;
	bool done_transmit = false;
	int idx, count;

	USBNETHIST_CALLARGS("%jd: tx_cnt %jd list_cnt %jd link %jd",
	    unp->unp_number, cd->uncd_tx_cnt, un->un_tx_list_cnt,
	    unp->unp_link);

	usbnet_isowned_tx(un);
	KASSERT(cd->uncd_tx_cnt <= un->un_tx_list_cnt);
	KASSERT(!unp->unp_txstopped);

	if (!unp->unp_link) {
		DPRINTF("start called no link (%jx)",
		    unp->unp_link, 0, 0, 0);
		return;
	}

	if (cd->uncd_tx_cnt == un->un_tx_list_cnt) {
		DPRINTF("start called, tx busy (%#jx == %#jx)",
		    cd->uncd_tx_cnt, un->un_tx_list_cnt, 0, 0);
		return;
	}

	idx = cd->uncd_tx_prod;
	count = 0;
	while (cd->uncd_tx_cnt < un->un_tx_list_cnt) {
		IFQ_DEQUEUE(&ifp->if_snd, m);
		if (m == NULL) {
			DPRINTF("start called, queue empty", 0, 0, 0, 0);
			break;
		}
		if ((unsigned)m->m_pkthdr.len > un->un_tx_bufsz) {
			DPRINTF("oversize packet, %ju > %ju",
			    (unsigned)m->m_pkthdr.len, un->un_tx_bufsz, 0, 0);
			if_statinc(ifp, if_oerrors);
			m_freem(m);
			continue;
		}
		KASSERTMSG((unsigned)m->m_pkthdr.len <= un->un_tx_bufsz,
		    "m->m_pkthdr.len=%d bufsz=%u",
		    m->m_pkthdr.len, un->un_tx_bufsz);

		struct usbnet_chain *const c = &cd->uncd_tx_chain[idx];
		KASSERT(c->unc_xfer != NULL);

		length = uno_tx_prepare(un, m, c);
		if (length == 0) {
			DPRINTF("uno_tx_prepare gave zero length", 0, 0, 0, 0);
			if_statinc(ifp, if_oerrors);
			m_freem(m);
			continue;
		}

		usbd_setup_xfer(c->unc_xfer, c, c->unc_buf, length,
		    un->un_tx_xfer_flags, 10000, usbnet_txeof);

		/* Transmit */
		usbd_status err = usbd_transfer(c->unc_xfer);
		if (err != USBD_IN_PROGRESS) {
			DPRINTF("usbd_transfer on %#jx for %ju bytes: %jd",
			    (uintptr_t)c->unc_buf, length, err, 0);
			if_statinc(ifp, if_oerrors);
			m_freem(m);
			continue;
		}
		done_transmit = true;

		/*
		 * If there's a BPF listener, bounce a copy of this frame
		 * to him.
		 */
		bpf_mtap(ifp, m, BPF_D_OUT);
		m_freem(m);

		idx = (idx + 1) % un->un_tx_list_cnt;
		cd->uncd_tx_cnt++;
		count++;
	}
	cd->uncd_tx_prod = idx;

	DPRINTF("finished with start; tx_cnt %jd list_cnt %jd link %jd",
	    cd->uncd_tx_cnt, un->un_tx_list_cnt, unp->unp_link, 0);

	/*
	 * Set a timeout in case the chip goes out to lunch.
	 */
	if (done_transmit)
		unp->unp_timer = 5;

	if (count != 0)
		rnd_add_uint32(&unp->unp_rndsrc, count);
}

static void
usbnet_if_start(struct ifnet *ifp)
{
	struct usbnet * const un = ifp->if_softc;
	struct usbnet_private * const unp = un->un_pri;

	USBNETHIST_FUNC();
	USBNETHIST_CALLARGS("%jd: txstopped %jd",
	    unp->unp_number, unp->unp_txstopped, 0, 0);

	mutex_enter(&unp->unp_txlock);
	if (!unp->unp_txstopped)
		usbnet_start_locked(ifp);
	mutex_exit(&unp->unp_txlock);
}

/*
 * Chain management.
 *
 * RX and TX are identical. Keep them that way.
 */

/* Start of common RX functions */

static size_t
usbnet_rx_list_size(struct usbnet_cdata * const cd, struct usbnet * const un)
{
	return sizeof(*cd->uncd_rx_chain) * un->un_rx_list_cnt;
}

static void
usbnet_rx_list_alloc(struct usbnet * const un)
{
	struct usbnet_cdata * const cd = un_cdata(un);

	cd->uncd_rx_chain = kmem_zalloc(usbnet_rx_list_size(cd, un), KM_SLEEP);
}

static void
usbnet_rx_list_free(struct usbnet * const un)
{
	struct usbnet_cdata * const cd = un_cdata(un);

	if (cd->uncd_rx_chain) {
		kmem_free(cd->uncd_rx_chain, usbnet_rx_list_size(cd, un));
		cd->uncd_rx_chain = NULL;
	}
}

static int
usbnet_rx_list_init(struct usbnet * const un)
{
	struct usbnet_cdata * const cd = un_cdata(un);
	struct usbnet_private * const unp = un->un_pri;

	for (size_t i = 0; i < un->un_rx_list_cnt; i++) {
		struct usbnet_chain *c = &cd->uncd_rx_chain[i];

		c->unc_un = un;
		if (c->unc_xfer == NULL) {
			int err = usbd_create_xfer(unp->unp_ep[USBNET_ENDPT_RX],
			    un->un_rx_bufsz, un->un_rx_xfer_flags, 0,
			    &c->unc_xfer);
			if (err)
				return err;
			c->unc_buf = usbd_get_buffer(c->unc_xfer);
		}
	}

	return 0;
}

static void
usbnet_rx_list_fini(struct usbnet * const un)
{
	struct usbnet_cdata * const cd = un_cdata(un);

	for (size_t i = 0; i < un->un_rx_list_cnt; i++) {
		struct usbnet_chain *c = &cd->uncd_rx_chain[i];

		if (c->unc_xfer != NULL) {
			usbd_destroy_xfer(c->unc_xfer);
			c->unc_xfer = NULL;
			c->unc_buf = NULL;
		}
	}
}

/* End of common RX functions */

static void
usbnet_rx_start_locked(struct usbnet * const un)
{
	struct usbnet_cdata * const cd = un_cdata(un);
	struct usbnet_private * const unp = un->un_pri;

	KASSERT(mutex_owned(&unp->unp_rxlock));
	KASSERT(unp->unp_rxstopped);
	unp->unp_rxstopped = false;
	unp->unp_rx_refused = 0;
	unp->unp_rx_givenup = false;
	unp->unp_rx_lost = false;

	for (size_t i = 0; i < un->un_rx_list_cnt; i++) {
		struct usbnet_chain *c = &cd->uncd_rx_chain[i];
		usbd_status err;

		usbd_setup_xfer(c->unc_xfer, c, c->unc_buf, un->un_rx_bufsz,
		    un->un_rx_xfer_flags, USBD_NO_TIMEOUT, usbnet_rxeof);
		err = usbd_transfer(c->unc_xfer);
		if (err != USBD_IN_PROGRESS && err != USBD_NORMAL_COMPLETION)
			usbnet_rx_refused(un, err);
	}
}

static void
usbnet_rx_start_pipes(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;

	mutex_enter(&unp->unp_rxlock);
	usbnet_rx_start_locked(un);
	mutex_exit(&unp->unp_rxlock);
}

/* Start of common TX functions */

static size_t
usbnet_tx_list_size(struct usbnet_cdata * const cd, struct usbnet * const un)
{
	return sizeof(*cd->uncd_tx_chain) * un->un_tx_list_cnt;
}

static void
usbnet_tx_list_alloc(struct usbnet * const un)
{
	struct usbnet_cdata * const cd = un_cdata(un);

	cd->uncd_tx_chain = kmem_zalloc(usbnet_tx_list_size(cd, un), KM_SLEEP);
}

static void
usbnet_tx_list_free(struct usbnet * const un)
{
	struct usbnet_cdata * const cd = un_cdata(un);

	if (cd->uncd_tx_chain) {
		kmem_free(cd->uncd_tx_chain, usbnet_tx_list_size(cd, un));
		cd->uncd_tx_chain = NULL;
	}
}

static int
usbnet_tx_list_init(struct usbnet * const un)
{
	struct usbnet_cdata * const cd = un_cdata(un);
	struct usbnet_private * const unp = un->un_pri;

	for (size_t i = 0; i < un->un_tx_list_cnt; i++) {
		struct usbnet_chain *c = &cd->uncd_tx_chain[i];

		c->unc_un = un;
		if (c->unc_xfer == NULL) {
			int err = usbd_create_xfer(unp->unp_ep[USBNET_ENDPT_TX],
			    un->un_tx_bufsz, un->un_tx_xfer_flags, 0,
			    &c->unc_xfer);
			if (err)
				return err;
			c->unc_buf = usbd_get_buffer(c->unc_xfer);
		}
	}

	return 0;
}

static void
usbnet_tx_list_fini(struct usbnet * const un)
{
	struct usbnet_cdata * const cd = un_cdata(un);

	for (size_t i = 0; i < un->un_tx_list_cnt; i++) {
		struct usbnet_chain *c = &cd->uncd_tx_chain[i];

		if (c->unc_xfer != NULL) {
			usbd_destroy_xfer(c->unc_xfer);
			c->unc_xfer = NULL;
			c->unc_buf = NULL;
		}
	}
	cd->uncd_tx_prod = cd->uncd_tx_cnt = 0;
}

/* End of common TX functions */

#ifdef USBNET_NETCONS
/*
 * Network console, for every usbnet driver.  Frames go out on transfers
 * of their own, prepared by the driver's uno_tx_prepare like any other.
 * Normally they are queued like the ifnet's, from where an adaptive lock
 * may be taken (netcons' retry timer; printf itself holds a spin lock,
 * so it gets EBUSY and the text waits for the timer).  In ddb and after
 * a panic, with the other CPUs stopped, the host controller is polled:
 * each frame is sent and waited for, and nco_poll runs the controller's
 * completions, which bring received frames to netcons_input.
 */
static void usbnet_nc_txeof(struct usbd_xfer *, void *, usbd_status);

/*
 * What a command asks for (reset, ddb) is done by netcons_intr, with no
 * locks held.  Not from the transfer callback: ddb entered there would
 * stop the receive pipe, whose next transfer starts only after the
 * callback returns, and with it the console's input.  A soft interrupt
 * of its own instead; in ddb, netcons' getc calls netcons_intr itself.
 * After a panic outside ddb nothing calls it: a reset that arrives then
 * is not acted on.  A break or panic inside a receive callback stops
 * the console's input the same way, for the same reason: ddb then needs
 * another console's keyboard.
 */
static void
usbnet_nc_intr(void *arg)
{

	netcons_intr();
}

static void
usbnet_nc_input_done(struct usbnet *un)
{
	struct usbnet_private * const unp = un->un_pri;

	if (unp->unp_nc_si != NULL && !netcons_forcing())
		softint_schedule(unp->unp_nc_si);
}

static bool
usbnet_nc_init(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;

	if (unp->unp_nc_m == NULL)
		return false;
	for (size_t i = 0; i < USBNET_NC_NXFER; i++) {
		struct usbnet_chain *c = &unp->unp_nc_chain[i];

		c->unc_un = un;
		if (c->unc_xfer != NULL)
			continue;
		if (usbd_create_xfer(unp->unp_ep[USBNET_ENDPT_TX],
		    un->un_tx_bufsz, un->un_tx_xfer_flags, 0,
		    &c->unc_xfer) != 0) {
			aprint_error_dev(un->un_dev,
			    "no network console transfers\n");
			return false;
		}
		c->unc_buf = usbd_get_buffer(c->unc_xfer);
	}
	unp->unp_nc_busy = unp->unp_nc_stuck = 0;
	return true;
}

/* After the pipes were aborted: nothing is queued any more. */
static void
usbnet_nc_fini(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;

	for (size_t i = 0; i < USBNET_NC_NXFER; i++) {
		struct usbnet_chain *c = &unp->unp_nc_chain[i];

		if (c->unc_xfer != NULL) {
			usbd_destroy_xfer(c->unc_xfer);
			c->unc_xfer = NULL;
			c->unc_buf = NULL;
		}
	}
	unp->unp_nc_busy = unp->unp_nc_stuck = 0;
}

static void
usbnet_nc_txeof(struct usbd_xfer *xfer, void *priv, usbd_status status)
{
	struct usbnet_chain * const c = priv;
	struct usbnet * const un = c->unc_un;
	struct usbnet_private * const unp = un->un_pri;
	const unsigned b = c - unp->unp_nc_chain;

	if (status == USBD_STALLED && !netcons_forcing())
		usbd_clear_endpoint_stall_async(unp->unp_ep[USBNET_ENDPT_TX]);
	atomic_and_uint(&unp->unp_nc_busy, ~(1U << b));
}

/*
 * Polling, in ddb or after a panic.  usbd_set_polling takes the bus
 * lock outside ddb, which after a panic may belong to a CPU that will
 * not let it go (or to this one, in the USB code): then there is no
 * polling.  The check races with CPUs still running after a panic; at
 * worst usbd_set_polling then waits for the lock.
 */
static bool
usbnet_nc_poll_enter(struct usbnet * const un)
{
	struct usbd_bus * const bus = un->un_udev->ud_bus;

	if (!db_active) {
		if (!mutex_tryenter(bus->ub_lock))
			return false;
		mutex_exit(bus->ub_lock);
	}
	usbd_set_polling(un->un_udev, 1);
	return true;
}

static void
usbnet_nc_poll_exit(struct usbnet * const un)
{

	usbd_set_polling(un->un_udev, 0);
}

static int
usbnet_nc_send(void *arg, const void *frame, size_t len)
{
	struct usbnet * const un = arg;
	struct usbnet_private * const unp = un->un_pri;
	const bool forcing = netcons_forcing();
	struct usbd_bus * const bus = un->un_udev->ud_bus;
	struct usbnet_chain *c;
	struct mbuf * const m = unp->unp_nc_m;
	unsigned length, b, i, stuck;
	bool locked = false, polling = false;
	int error = 0;

	if (len > MCLBYTES)
		return EMSGSIZE;
	if (!forcing) {
		/* Queueing a transfer takes adaptive locks. */
		if (cpu_intr_p() || curcpu()->ci_mtx_count != 0 ||
		    mutex_owned(bus->ub_lock))
			return EBUSY;
		if (!mutex_tryenter(&unp->unp_txlock))
			return EBUSY;
		locked = true;
	}
	/*
	 * Forcing, the TX lock is not taken: polling runs the
	 * interface's own completions, and usbnet_txeof takes it.
	 */
	if (!unp->unp_nc_ready || unp->unp_txstopped || !unp->unp_link ||
	    usbnet_isdying(un)) {
		error = ENETDOWN;
		goto out;
	}

	/*
	 * Frames that polling did not see done have no timeout running
	 * (none is armed while polling); abort them now that the bus
	 * lock may be taken, which hands their slots back.
	 */
	if (locked && (stuck = atomic_swap_uint(&unp->unp_nc_stuck, 0)) != 0) {
		mutex_enter(bus->ub_lock);
		for (b = 0; b < USBNET_NC_NXFER; b++) {
			c = &unp->unp_nc_chain[b];
			if ((stuck & (1U << b)) != 0 &&
			    c->unc_xfer->ux_status == USBD_IN_PROGRESS)
				usbd_xfer_abort(c->unc_xfer);
		}
		mutex_exit(bus->ub_lock);
	}

	if (forcing && !(polling = usbnet_nc_poll_enter(un))) {
		error = EBUSY;
		goto out;
	}

	b = ffs(~unp->unp_nc_busy & ((1U << USBNET_NC_NXFER) - 1));
	if (b == 0) {
		error = ENOBUFS;
		goto out;
	}
	b--;
	c = &unp->unp_nc_chain[b];

	memcpy(mtod(m, void *), frame, len);
	if (len < ETHER_MIN_LEN - ETHER_CRC_LEN) {
		memset(mtod(m, char *) + len, 0,
		    ETHER_MIN_LEN - ETHER_CRC_LEN - len);
		len = ETHER_MIN_LEN - ETHER_CRC_LEN;
	}
	m->m_len = m->m_pkthdr.len = len;
	m->m_pkthdr.csum_flags = 0;
	m->m_pkthdr.csum_data = 0;
	length = (*un->un_ops->uno_tx_prepare)(un, m, c);
	if (length == 0) {
		error = EMSGSIZE;
		goto out;
	}

	atomic_or_uint(&unp->unp_nc_busy, 1U << b);
	usbd_setup_xfer(c->unc_xfer, c, c->unc_buf, length,
	    un->un_tx_xfer_flags, 10000, usbnet_nc_txeof);
	if (usbd_transfer(c->unc_xfer) != USBD_IN_PROGRESS) {
		atomic_and_uint(&unp->unp_nc_busy, ~(1U << b));
		error = EIO;
		goto out;
	}
	/* Polled: see it out, for up to 200ms. */
	for (i = 0; polling && i < 20000 &&
	    (unp->unp_nc_busy & (1U << b)) != 0; i++) {
		usbd_dopoll(un->un_iface);
		DELAY(10);
	}
	if (polling && (unp->unp_nc_busy & (1U << b)) != 0)
		atomic_or_uint(&unp->unp_nc_stuck, 1U << b);
out:
	if (polling)
		usbnet_nc_poll_exit(un);
	if (locked)
		mutex_exit(&unp->unp_txlock);
	return error;
}

/* Interrupts do this normally; in ddb and after a panic, polling. */
static void
usbnet_nc_poll(void *arg)
{
	struct usbnet * const un = arg;
	struct usbnet_private * const unp = un->un_pri;

	if (!netcons_forcing() || !unp->unp_nc_ready || usbnet_isdying(un))
		return;
	if (usbnet_nc_poll_enter(un)) {
		usbd_dopoll(un->un_iface);
		usbnet_nc_poll_exit(un);
	}
}

static const struct netcons_ops usbnet_nc_ops = {
	.nco_send = usbnet_nc_send,
	.nco_poll = usbnet_nc_poll,
};
#endif	/* USBNET_NETCONS */

/* Endpoint pipe management. */

static void
usbnet_ep_close_pipes(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;

	for (size_t i = 0; i < __arraycount(unp->unp_ep); i++) {
		if (unp->unp_ep[i] == NULL)
			continue;
		usbd_close_pipe(unp->unp_ep[i]);
		unp->unp_ep[i] = NULL;
	}
}

static usbd_status
usbnet_ep_open_pipes(struct usbnet * const un)
{
	struct usbnet_intr * const uni = un->un_intr;
	struct usbnet_private * const unp = un->un_pri;

	for (size_t i = 0; i < __arraycount(unp->unp_ep); i++) {
		usbd_status err;

		if (un->un_ed[i] == 0)
			continue;

		if (i == USBNET_ENDPT_INTR && uni) {
			err = usbd_open_pipe_intr(un->un_iface, un->un_ed[i],
			    USBD_EXCLUSIVE_USE | USBD_MPSAFE, &unp->unp_ep[i], un,
			    uni->uni_buf, uni->uni_bufsz, usbnet_pipe_intr,
			    uni->uni_interval);
		} else {
			err = usbd_open_pipe(un->un_iface, un->un_ed[i],
			    USBD_EXCLUSIVE_USE | USBD_MPSAFE, &unp->unp_ep[i]);
		}
		if (err) {
			usbnet_ep_close_pipes(un);
			return err;
		}
		if (i == USBNET_ENDPT_RX) {
			atomic_store_relaxed(&unp->unp_rx_givenup_ev, 0);
			usbd_pipe_set_state_callback(unp->unp_ep[i],
			    usbnet_rx_pipe_state, un);
		}
	}

	return USBD_NORMAL_COMPLETION;
}

static void
usbnet_ep_stop_pipes(struct usbnet * const un)
{
	struct usbnet_private * const unp = un->un_pri;

	for (size_t i = 0; i < __arraycount(unp->unp_ep); i++) {
		if (unp->unp_ep[i] == NULL)
			continue;
		usbd_abort_pipe(unp->unp_ep[i]);
	}
}

static int
usbnet_init_rx_tx(struct usbnet * const un)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct usbnet_private * const unp = un->un_pri;
	struct ifnet * const ifp = usbnet_ifp(un);
	usbd_status err;
	int error = 0;

	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);

	if (usbnet_isdying(un)) {
		return EIO;
	}

	/* Open RX and TX pipes. */
	err = usbnet_ep_open_pipes(un);
	if (err) {
		aprint_error_dev(un->un_dev, "open rx/tx pipes failed: %s\n",
		    usbd_errstr(err));
		error = EIO;
		goto out;
	}

	/* Init RX ring. */
	if (usbnet_rx_list_init(un)) {
		aprint_error_dev(un->un_dev, "rx list init failed\n");
		error = ENOBUFS;
		goto out;
	}

	/* Init TX ring. */
	if (usbnet_tx_list_init(un)) {
		aprint_error_dev(un->un_dev, "tx list init failed\n");
		error = ENOBUFS;
		goto out;
	}

	/* The stall watchdog starts afresh (gaps, backoff kept).  */
	mutex_enter(&unp->unp_rxlock);
	unp->unp_rx_last_ms = usbnet_now_ms();
	unp->unp_rx_tx_mark = atomic_load_relaxed(&unp->unp_tx_done);
	mutex_exit(&unp->unp_rxlock);
	mutex_enter(&unp->unp_txlock);
	unp->unp_tx_timeouts = 0;
	mutex_exit(&unp->unp_txlock);

	/* Indicate we are up and running. */
	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);
	ifp->if_flags |= IFF_RUNNING;

	/*
	 * If the hardware has a multicast filter, program it and then
	 * allow updates to it while we're running.
	 */
	if (un->un_ops->uno_mcast) {
		mutex_enter(&unp->unp_mcastlock);
		KASSERTMSG(!unp->unp_mcastactive, "%s", ifp->if_xname);
		unp->unp_if_flags = ifp->if_flags;
		(*un->un_ops->uno_mcast)(ifp);
		unp->unp_mcastactive = true;
		mutex_exit(&unp->unp_mcastlock);
	}

	/* Allow transmit.  */
#ifdef USBNET_NETCONS
	bool nc = usbnet_nc_init(un);
#endif
	mutex_enter(&unp->unp_txlock);
	KASSERT(unp->unp_txstopped);
	unp->unp_txstopped = false;
#ifdef USBNET_NETCONS
	unp->unp_nc_ready = nc;
#endif
	mutex_exit(&unp->unp_txlock);

	/* Start up the receive pipe(s). */
	usbnet_rx_start_pipes(un);

	/* Kick off the watchdog/stats/mii tick.  */
	mutex_enter(&unp->unp_miilock);
	unp->unp_stopped = false;
	callout_schedule(&unp->unp_stat_ch, hz);
	mutex_exit(&unp->unp_miilock);

out:
	if (error) {
		usbnet_rx_list_fini(un);
		usbnet_tx_list_fini(un);
#ifdef USBNET_NETCONS
		usbnet_nc_fini(un);
#endif
		usbnet_ep_close_pipes(un);
	}

	/*
	 * For devices without any media autodetection, treat success
	 * here as an active link.
	 */
	if (un->un_ops->uno_statchg == NULL) {
		mutex_enter(&unp->unp_miilock);
		usbnet_set_link(un, error == 0);
		mutex_exit(&unp->unp_miilock);
	}

	return error;
}

/* MII management. */

static int
usbnet_mii_readreg(device_t dev, int phy, int reg, uint16_t *val)
{
	USBNETHIST_FUNC();
	struct usbnet * const un = device_private(dev);
	int err;

	/* MII layer ensures miilock is held. */
	usbnet_isowned_mii(un);

	if (usbnet_isdying(un)) {
		return EIO;
	}

	err = uno_read_reg(un, phy, reg, val);
	if (err) {
		USBNETHIST_CALLARGS("%jd: read PHY failed: %jd",
		    un->un_pri->unp_number, err, 0, 0);
		return err;
	}

	return 0;
}

static int
usbnet_mii_writereg(device_t dev, int phy, int reg, uint16_t val)
{
	USBNETHIST_FUNC();
	struct usbnet * const un = device_private(dev);
	int err;

	/* MII layer ensures miilock is held. */
	usbnet_isowned_mii(un);

	if (usbnet_isdying(un)) {
		return EIO;
	}

	err = uno_write_reg(un, phy, reg, val);
	if (err) {
		USBNETHIST_CALLARGS("%jd: write PHY failed: %jd",
		    un->un_pri->unp_number, err, 0, 0);
		return err;
	}

	return 0;
}

static void
usbnet_mii_statchg(struct ifnet *ifp)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct usbnet * const un = ifp->if_softc;

	/* MII layer ensures miilock is held. */
	usbnet_isowned_mii(un);

	uno_mii_statchg(un, ifp);
}

static int
usbnet_media_upd(struct ifnet *ifp)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct usbnet * const un = ifp->if_softc;
	struct usbnet_private * const unp = un->un_pri;
	struct mii_data * const mii = usbnet_mii(un);

	/* ifmedia layer ensures miilock is held. */
	usbnet_isowned_mii(un);

	/* ifmedia changes only with IFNET_LOCK held.  */
	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);

	if (usbnet_isdying(un))
		return EIO;

	unp->unp_link = false;

	if (mii->mii_instance) {
		struct mii_softc *miisc;

		LIST_FOREACH(miisc, &mii->mii_phys, mii_list)
			mii_phy_reset(miisc);
	}

	return ether_mediachange(ifp);
}

/* ioctl */

/*
 * usbnet_ifflags_cb(ec)
 *
 *	Called by if_ethersubr when interface flags change
 *	(SIOCSIFFLAGS), or ethernet capabilities change
 *	(SIOCSETHERCAP), on a running interface.
 */
static int
usbnet_ifflags_cb(struct ethercom *ec)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct ifnet *ifp = &ec->ec_if;
	struct usbnet *un = ifp->if_softc;
	struct usbnet_private * const unp = un->un_pri;

	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);

	const u_short changed = ifp->if_flags ^ unp->unp_if_flags;

	/*
	 * If any user-settable flags have changed other than
	 * IFF_DEBUG, just reset the interface.
	 */
	if ((changed & ~(IFF_CANTCHANGE | IFF_DEBUG)) != 0)
		return ENETRESET;

	/*
	 * Otherwise, cache the flags change so we can read the flags
	 * under unp_mcastlock for multicast updates in SIOCADDMULTI or
	 * SIOCDELMULTI without IFNET_LOCK.
	 */
	mutex_enter(&unp->unp_mcastlock);
	unp->unp_if_flags = ifp->if_flags;
	mutex_exit(&unp->unp_mcastlock);

	/*
	 * If we're switching on or off promiscuous mode, reprogram the
	 * hardware multicast filter now.
	 *
	 * XXX Actually, reset the interface, because some usbnet
	 * drivers (e.g., aue(4)) initialize the hardware differently
	 * in uno_init depending on IFF_PROMISC.  But some (again,
	 * aue(4)) _also_ need to know whether IFF_PROMISC is set in
	 * uno_mcast and do something different with it there.  Maybe
	 * the logic can be unified, but it will require an audit and
	 * testing of all the usbnet drivers.
	 */
	if (changed & IFF_PROMISC)
		return ENETRESET;

	return 0;
}

bool
usbnet_ispromisc(struct usbnet *un)
{
	struct ifnet * const ifp = usbnet_ifp(un);
	struct usbnet_private * const unp = un->un_pri;

	KASSERTMSG(mutex_owned(&unp->unp_mcastlock) || IFNET_LOCKED(ifp),
	    "%s", ifp->if_xname);

	return unp->unp_if_flags & IFF_PROMISC;
}

static int
usbnet_if_ioctl(struct ifnet *ifp, u_long cmd, void *data)
{
	USBNETHIST_FUNC();
	struct usbnet * const un = ifp->if_softc;
	struct usbnet_private * const unp __unused = un->un_pri;
	int error;

	USBNETHIST_CALLARGSN(11, "%jd: enter %#jx data %#jx",
	    unp->unp_number, cmd, (uintptr_t)data, 0);

	if (un->un_ops->uno_override_ioctl)
		return uno_override_ioctl(un, ifp, cmd, data);

	error = ether_ioctl(ifp, cmd, data);
	if (error == ENETRESET) {
		switch (cmd) {
		case SIOCADDMULTI:
		case SIOCDELMULTI:
			/*
			 * If there's a hardware multicast filter, and
			 * it has been programmed by usbnet_init_rx_tx
			 * and is active, update it now.  Otherwise,
			 * drop the update on the floor -- it will be
			 * observed by usbnet_init_rx_tx next time we
			 * bring the interface up.
			 */
			if (un->un_ops->uno_mcast) {
				mutex_enter(&unp->unp_mcastlock);
				if (unp->unp_mcastactive)
					(*un->un_ops->uno_mcast)(ifp);
				mutex_exit(&unp->unp_mcastlock);
			}
			error = 0;
			break;
		default:
			error = uno_ioctl(un, ifp, cmd, data);
		}
	}

	return error;
}

/*
 * Generic stop network function:
 *	- mark as stopping
 *	- call DD routine to stop the device
 *	- turn off running, timer, statchg callout, link
 *	- stop transfers
 *	- free RX and TX resources
 *	- close pipes
 *
 * usbnet_if_stop() is for the if_stop handler.
 */
static void
usbnet_stop(struct usbnet *un, struct ifnet *ifp, int disable)
{
	struct usbnet_private * const unp = un->un_pri;
	struct mii_data * const mii = usbnet_mii(un);

	USBNETHIST_FUNC(); USBNETHIST_CALLED();

	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);
	KASSERTMSG(ifp->if_flags & IFF_RUNNING, "%s", ifp->if_xname);

	/*
	 * For drivers with hardware multicast filter update callbacks:
	 * Prevent concurrent access to the hardware registers by
	 * multicast filter updates, which happens without IFNET_LOCK.
	 */
	if (un->un_ops->uno_mcast) {
		mutex_enter(&unp->unp_mcastlock);
		KASSERTMSG(unp->unp_mcastactive, "%p", ifp->if_xname);
		unp->unp_mcastactive = false;
		unp->unp_if_flags = 0;
		mutex_exit(&unp->unp_mcastlock);
	}

	/*
	 * Prevent new activity (rescheduling ticks, xfers, &c.) and
	 * clear the watchdog timer.
	 */
	mutex_enter(&unp->unp_miilock);
	unp->unp_stopped = true;
	mutex_exit(&unp->unp_miilock);

	mutex_enter(&unp->unp_rxlock);
	unp->unp_rxstopped = true;
	unp->unp_rx_refused = 0;
	unp->unp_rx_givenup = false;
	unp->unp_rx_lost = false;
	mutex_exit(&unp->unp_rxlock);

	mutex_enter(&unp->unp_txlock);
	unp->unp_txstopped = true;
	unp->unp_timer = 0;
#ifdef USBNET_NETCONS
	unp->unp_nc_ready = false;
#endif
	mutex_exit(&unp->unp_txlock);

	/*
	 * Stop the timer first, then the task -- if the timer was
	 * already firing, we stop the task or wait for it complete
	 * only after it last fired.  Setting unp_stopped prevents the
	 * timer task from being scheduled again.
	 */
	callout_halt(&unp->unp_stat_ch, NULL);
	usb_rem_task_wait(un->un_udev, &unp->unp_ticktask, USB_TASKQ_DRIVER,
	    NULL);

	/*
	 * Now that we have stopped calling mii_tick, bring the MII
	 * state machine down.
	 */
	if (mii) {
		mutex_enter(&unp->unp_miilock);
		mii_down(mii);
		mutex_exit(&unp->unp_miilock);
	}

	/* Stop transfers. */
	usbnet_ep_stop_pipes(un);

	/*
	 * Now that the software is quiescent, ask the driver to stop
	 * the hardware.  The driver's uno_stop routine now has
	 * exclusive access to any registers that might previously have
	 * been used by to ifmedia, mii, or ioctl callbacks.
	 *
	 * Don't bother if the device is being detached, though -- if
	 * it's been unplugged then there's no point in trying to touch
	 * the registers.
	 */
	if (!usbnet_isdying(un))
		uno_stop(un, ifp, disable);

	/* Free RX/TX resources. */
	usbnet_rx_list_fini(un);
	usbnet_tx_list_fini(un);
#ifdef USBNET_NETCONS
	usbnet_nc_fini(un);
#endif

	/* Close pipes. */
	usbnet_ep_close_pipes(un);

	/* Everything is quesced now. */
	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);
	ifp->if_flags &= ~IFF_RUNNING;
}

static void
usbnet_if_stop(struct ifnet *ifp, int disable)
{
	struct usbnet * const un = ifp->if_softc;

	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);

	/*
	 * If we're already stopped, nothing to do.
	 *
	 * XXX This should be an assertion, but it may require some
	 * analysis -- and possibly some tweaking -- of sys/net to
	 * ensure.
	 */
	if ((ifp->if_flags & IFF_RUNNING) == 0)
		return;

	usbnet_stop(un, ifp, disable);
}

/*
 * Generic tick task function.
 *
 * usbnet_tick() is triggered from a callout, and triggers a call to
 * usbnet_tick_task() from the usb_task subsystem.
 */
static void
usbnet_tick(void *arg)
{
	USBNETHIST_FUNC();
	struct usbnet * const un = arg;
	struct usbnet_private * const unp = un->un_pri;

	USBNETHIST_CALLARGSN(10, "%jd: enter", unp->unp_number, 0, 0, 0);

	/* Perform periodic stuff in process context */
	usb_add_task(un->un_udev, &unp->unp_ticktask, USB_TASKQ_DRIVER);
}

static void
usbnet_watchdog(struct ifnet *ifp)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct usbnet * const un = ifp->if_softc;
	struct usbnet_private * const unp = un->un_pri;
	struct usbnet_cdata * const cd = un_cdata(un);

	if_statinc(ifp, if_oerrors);
	device_printf(un->un_dev, "watchdog timeout\n");

	/* Twice in a row: the device, not a busy wire.  */
	mutex_enter(&unp->unp_txlock);
	const bool again = ++unp->unp_tx_timeouts >= 2;
	if (again)
		unp->unp_tx_timeouts = 0;
	mutex_exit(&unp->unp_txlock);
	/*
	 * Transfers that do not complete are the device's or the host
	 * controller's doing, whatever the network: reset in place,
	 * where the driver can.
	 */
	if (again && usbnet_stall_reset && un->un_ops->uno_reset != NULL &&
	    !unp->unp_reset_noplace) {
		usbnet_print_pipes(un);
		usbnet_reset_ask(un, "transmission timed out twice", false);
	}

	if (cd->uncd_tx_cnt > 0) {
		DPRINTF("uncd_tx_cnt=%ju non zero, aborting pipe", 0, 0, 0, 0);
		usbd_abort_pipe(unp->unp_ep[USBNET_ENDPT_TX]);
		if (cd->uncd_tx_cnt != 0)
			DPRINTF("uncd_tx_cnt now %ju", cd->uncd_tx_cnt, 0, 0, 0);
	}

	if (!IFQ_IS_EMPTY(&ifp->if_snd))
		(*ifp->if_start)(ifp);
}

static void
usbnet_tick_task(void *arg)
{
	USBNETHIST_FUNC();
	struct usbnet * const un = arg;
	struct usbnet_private * const unp = un->un_pri;
	struct ifnet * const ifp = usbnet_ifp(un);
	struct mii_data * const mii = usbnet_mii(un);

	USBNETHIST_CALLARGSN(8, "%jd: enter", unp->unp_number, 0, 0, 0);

	mutex_enter(&unp->unp_txlock);
	const bool timeout = unp->unp_timer != 0 && --unp->unp_timer == 0;
	mutex_exit(&unp->unp_txlock);
	if (timeout)
		usbnet_watchdog(ifp);

	usbnet_rx_dead_check(un);
	usbnet_stall_check(un);

	/* Call driver if requested. */
	uno_tick(un);

	mutex_enter(&unp->unp_miilock);
	DPRINTFN(8, "mii %#jx ifp %#jx", (uintptr_t)mii, (uintptr_t)ifp, 0, 0);
	if (mii) {
		mii_tick(mii);
		if (!unp->unp_link)
			(*mii->mii_statchg)(ifp);
	}

	if (!unp->unp_stopped && !usbnet_isdying(un))
		callout_schedule(&unp->unp_stat_ch, hz);
	mutex_exit(&unp->unp_miilock);
}

static int
usbnet_if_init(struct ifnet *ifp)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct usbnet * const un = ifp->if_softc;
	int error;

	KASSERTMSG(IFNET_LOCKED(ifp), "%s", ifp->if_xname);

	/*
	 * Prevent anyone from bringing the interface back up once
	 * we're detaching.
	 */
	if (usbnet_isdying(un))
		return EIO;

	/*
	 * If we're already running, stop the interface first -- we're
	 * reinitializing it.
	 *
	 * XXX Grody for sys/net to call if_init to reinitialize.  This
	 * should be an assertion, not a branch, but it will require
	 * some tweaking of sys/net to avoid.  See also the comment in
	 * usbnet_ifflags_cb about if_init vs uno_mcast on reinitialize.
	 */
	if (ifp->if_flags & IFF_RUNNING)
		usbnet_stop(un, ifp, /*disable*/1/*XXX???*/);
	KASSERTMSG((ifp->if_flags & IFF_RUNNING) == 0, "%s", ifp->if_xname);

	error = uno_init(un, ifp);
	if (error)
		return error;
	error = usbnet_init_rx_tx(un);
	if (error)
		return error;

	return 0;
}


/* Various accessors. */

void
usbnet_set_link(struct usbnet *un, bool link)
{
	usbnet_isowned_mii(un);
	un->un_pri->unp_link = link;
}

/*
 * usbnet_link_update(un, link)
 *
 *	For a driver without mii(4) that reads the link state from its
 *	device (from uno_tick): record it, so that transmission waits for
 *	a link, and report a change to the network stack.
 */
void
usbnet_link_update(struct usbnet *un, bool link)
{
	struct ifnet * const ifp = usbnet_ifp(un);

	mutex_enter(&un->un_pri->unp_miilock);
	un->un_pri->unp_link = link;
	mutex_exit(&un->un_pri->unp_miilock);
	if_link_state_change(ifp, link ? LINK_STATE_UP : LINK_STATE_DOWN);
}

struct ifnet *
usbnet_ifp(struct usbnet *un)
{
	return &un->un_pri->unp_ec.ec_if;
}

struct ethercom *
usbnet_ec(struct usbnet *un)
{
	return &un->un_pri->unp_ec;
}

struct mii_data *
usbnet_mii(struct usbnet *un)
{
	return un->un_pri->unp_ec.ec_mii;
}

krndsource_t *
usbnet_rndsrc(struct usbnet *un)
{
	return &un->un_pri->unp_rndsrc;
}

void *
usbnet_softc(struct usbnet *un)
{
	return un->un_sc;
}

bool
usbnet_havelink(struct usbnet *un)
{
	return un->un_pri->unp_link;
}

bool
usbnet_isdying(struct usbnet *un)
{
	return atomic_load_relaxed(&un->un_pri->unp_dying);
}


/* Locking. */

static void
usbnet_isowned_rx(struct usbnet *un)
{
	KASSERT(mutex_owned(&un->un_pri->unp_rxlock));
}

static void
usbnet_isowned_tx(struct usbnet *un)
{
	KASSERT(mutex_owned(&un->un_pri->unp_txlock));
}

/* Autoconf management. */

static bool
usbnet_empty_eaddr(struct usbnet * const un)
{
	return (un->un_eaddr[0] == 0 && un->un_eaddr[1] == 0 &&
		un->un_eaddr[2] == 0 && un->un_eaddr[3] == 0 &&
		un->un_eaddr[4] == 0 && un->un_eaddr[5] == 0);
}

/*
 * usbnet_attach() and usbnet_attach_ifp() perform setup of the relevant
 * 'usbnet'.  The first is enough to enable device access (eg, endpoints
 * are connected and commands can be sent), and the second connects the
 * device to the system networking.
 *
 * Always call usbnet_detach(), even if usbnet_attach_ifp() is skipped.
 * Also usable as driver detach directly.
 *
 * To skip ethernet configuration (eg, point-to-point), make sure that
 * the un_eaddr[] is fully zero.
 */

void
usbnet_attach(struct usbnet *un)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();

	/* Required inputs.  */
	KASSERT(un->un_ops->uno_tx_prepare);
	KASSERT(un->un_ops->uno_rx_loop);
	KASSERT(un->un_rx_bufsz);
	KASSERT(un->un_tx_bufsz);
	KASSERT(un->un_rx_list_cnt);
	KASSERT(un->un_tx_list_cnt);

	/* Unfortunate fact.  */
	KASSERT(un == device_private(un->un_dev));

	un->un_pri = kmem_zalloc(sizeof(*un->un_pri), KM_SLEEP);
	struct usbnet_private * const unp = un->un_pri;

	usb_init_task(&unp->unp_ticktask, usbnet_tick_task, un,
	    USB_TASKQ_MPSAFE);
	unp->unp_un = un;
	evcnt_attach_dynamic(&unp->unp_ev_rxrestart, EVCNT_TYPE_MISC, NULL,
	    device_xname(un->un_dev), "stalls: receive pipe restarted");
	evcnt_attach_dynamic(&unp->unp_ev_rxdead, EVCNT_TYPE_MISC, NULL,
	    device_xname(un->un_dev), "dead receive pipe started anew");
	evcnt_attach_dynamic(&unp->unp_ev_reset, EVCNT_TYPE_MISC, NULL,
	    device_xname(un->un_dev), "device resets");
	evcnt_attach_dynamic(&unp->unp_ev_reenum, EVCNT_TYPE_MISC, NULL,
	    device_xname(un->un_dev), "device resets by re-enumeration");
	evcnt_attach_dynamic(&unp->unp_ev_probe, EVCNT_TYPE_MISC, NULL,
	    device_xname(un->un_dev), "stalls: neighbours probed");
	callout_init(&unp->unp_stat_ch, CALLOUT_MPSAFE);
	callout_setfunc(&unp->unp_stat_ch, usbnet_tick, un);

	mutex_init(&unp->unp_txlock, MUTEX_DEFAULT, IPL_SOFTUSB);
	mutex_init(&unp->unp_rxlock, MUTEX_DEFAULT, IPL_SOFTUSB);
	mutex_init(&unp->unp_miilock, MUTEX_DEFAULT, IPL_NONE);
	mutex_init(&unp->unp_mcastlock, MUTEX_DEFAULT, IPL_SOFTCLOCK);

	threadpool_job_init(&unp->unp_reset_job, usbnet_reset_job,
	    &unp->unp_miilock, "%srst", device_xname(un->un_dev));
	if (threadpool_get(&unp->unp_reset_pool, PRI_NONE) != 0) {
		/* Without it the device is not reset (usbnet_reset). */
		unp->unp_reset_pool = NULL;
	}

	rnd_attach_source(&unp->unp_rndsrc, device_xname(un->un_dev),
	    RND_TYPE_NET, RND_FLAG_DEFAULT);

	usbnet_rx_list_alloc(un);
	usbnet_tx_list_alloc(un);

	unp->unp_number = atomic_inc_uint_nv(&usbnet_number);

	unp->unp_stopped = true;
	unp->unp_rxstopped = true;
	unp->unp_txstopped = true;
	unp->unp_attached = true;
}

static void
usbnet_attach_mii(struct usbnet *un, const struct usbnet_mii *unm)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct usbnet_private * const unp = un->un_pri;
	struct mii_data * const mii = &unp->unp_mii;
	struct ifnet * const ifp = usbnet_ifp(un);

	KASSERT(un->un_ops->uno_read_reg);
	KASSERT(un->un_ops->uno_write_reg);
	KASSERT(un->un_ops->uno_statchg);

	mii->mii_ifp = ifp;
	mii->mii_readreg = usbnet_mii_readreg;
	mii->mii_writereg = usbnet_mii_writereg;
	mii->mii_statchg = usbnet_mii_statchg;
	mii->mii_flags = MIIF_AUTOTSLEEP;

	usbnet_ec(un)->ec_mii = mii;
	ifmedia_init_with_lock(&mii->mii_media, 0,
	    usbnet_media_upd, ether_mediastatus, &unp->unp_miilock);
	mii_attach(un->un_dev, mii, unm->un_mii_capmask, unm->un_mii_phyloc,
	    unm->un_mii_offset, unm->un_mii_flags);

	if (LIST_FIRST(&mii->mii_phys) == NULL) {
		ifmedia_add(&mii->mii_media, IFM_ETHER | IFM_NONE, 0, NULL);
		ifmedia_set(&mii->mii_media, IFM_ETHER | IFM_NONE);
	} else
		ifmedia_set(&mii->mii_media, IFM_ETHER | IFM_AUTO);
}

void
usbnet_attach_ifp(struct usbnet *un,
		  unsigned if_flags,		/* additional if_flags */
		  unsigned if_extflags,		/* additional if_extflags */
		  const struct usbnet_mii *unm)	/* additional mii_attach flags */
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct usbnet_private * const unp = un->un_pri;
	struct ifnet * const ifp = usbnet_ifp(un);

	KASSERT(unp->unp_attached);
	KASSERT(!unp->unp_ifp_attached);

	ifp->if_softc = un;
	strlcpy(ifp->if_xname, device_xname(un->un_dev), IFNAMSIZ);
	ifp->if_flags = if_flags;
	ifp->if_extflags = IFEF_MPSAFE | if_extflags;
	ifp->if_ioctl = usbnet_if_ioctl;
	ifp->if_start = usbnet_if_start;
	ifp->if_init = usbnet_if_init;
	ifp->if_stop = usbnet_if_stop;

	if (unm)
		usbnet_attach_mii(un, unm);
	else
		unp->unp_link = true;

	/* Attach the interface. */
	if_initialize(ifp);
	if (ifp->_if_input == NULL)
		ifp->if_percpuq = if_percpuq_create(ifp);
	if_register(ifp);
	unp->unp_ifp_attached = true;

	/*
	 * If ethernet address is all zero, skip ether_ifattach() and
	 * instead attach bpf here..
	 */
	if (!usbnet_empty_eaddr(un)) {
		ether_set_ifflags_cb(&unp->unp_ec, usbnet_ifflags_cb);
		aprint_normal_dev(un->un_dev, "Ethernet address %s\n",
		    ether_sprintf(un->un_eaddr));
		ether_ifattach(ifp, un->un_eaddr);
	} else {
		if_alloc_sadl(ifp);
		bpf_attach(ifp, DLT_RAW, 0);
	}

	/* Now ready, and attached. */
	IFQ_SET_READY(&ifp->if_snd);

#ifdef USBNET_NETCONS
	if (!usbnet_empty_eaddr(un) && un->un_ops->uno_tx_prepare != NULL) {
		struct mbuf *m = m_gethdr(M_WAIT, MT_DATA);

		MCLGET(m, M_WAIT);
		unp->unp_nc_m = m;
		unp->unp_nc_si = softint_establish(SOFTINT_NET | SOFTINT_MPSAFE,
		    usbnet_nc_intr, un);
		netcons_register(ifp, &usbnet_nc_ops, un);
	}
#endif

	/* Reset for silence before it attached again: the backoff holds.  */

	usbd_add_drv_event(USB_EVENT_DRIVER_ATTACH, un->un_udev, un->un_dev);

	if (!pmf_device_register(un->un_dev, NULL, NULL))
		aprint_error_dev(un->un_dev, "couldn't establish power handler\n");
}

int
usbnet_detach(device_t self, int flags)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct usbnet * const un = device_private(self);
	struct usbnet_private * const unp = un->un_pri;

	/* Detached before attached finished, so just bail out. */
	if (unp == NULL || !unp->unp_attached)
		return 0;

	struct ifnet * const ifp = usbnet_ifp(un);
	struct mii_data * const mii = usbnet_mii(un);

	/*
	 * Prevent new activity.  After we stop the interface, it
	 * cannot be brought back up.
	 */
	atomic_store_relaxed(&unp->unp_dying, true);

	/*
	 * No reset is asked for from here on: a request under way has
	 * either scheduled the job, under unp_miilock, or sees us
	 * dying.  A job scheduled is taken back, and one running is
	 * waited for: usb_disconnect_port has ended its
	 * usbd_reset_device, and it starts nothing once we are dying.
	 * Not under IFNET_LOCK, which the reset takes.
	 *
	 * A detach that is not the hub's (drvctl -d, a module unloaded)
	 * has not ended a usbd_reset_device the job may wait in: done
	 * here, so that this does not wait for the bus to be explored.
	 * Kept so until the interface is stopped below: a thread
	 * bringing the interface up may be in usbnet_reset_stopped, or
	 * get there having seen us not dying yet, with IFNET_LOCK held.
	 */
	usbd_reset_device_block(un->un_udev);
	if (unp->unp_reset_pool != NULL) {
		mutex_enter(&unp->unp_miilock);
		threadpool_cancel_job(unp->unp_reset_pool,
		    &unp->unp_reset_job);
		mutex_exit(&unp->unp_miilock);
	}

#ifdef USBNET_NETCONS
	if (unp->unp_nc_m != NULL)
		netcons_deregister(ifp);
#endif

	/*
	 * If we're still running on the network, stop and wait for all
	 * asynchronous activity to finish.
	 *
	 * If usbnet_attach_ifp never ran, IFNET_LOCK won't work, but
	 * no activity is possible, so just skip this part.
	 */
	if (unp->unp_ifp_attached) {
		IFNET_LOCK(ifp);
		if (ifp->if_flags & IFF_RUNNING) {
			usbnet_if_stop(ifp, 1);
		}
		IFNET_UNLOCK(ifp);
	}
	/* Whoever takes IFNET_LOCK from here on sees us dying. */
	usbd_reset_device_unblock(un->un_udev);

	/*
	 * The callout and tick task can't be scheduled anew at this
	 * point, and usbnet_if_stop has waited for them to complete.
	 */
	KASSERT(!callout_pending(&unp->unp_stat_ch));
	KASSERT(!usb_task_pending(un->un_udev, &unp->unp_ticktask));

	if (mii) {
		mii_detach(mii, MII_PHY_ANY, MII_OFFSET_ANY);
		ifmedia_fini(&mii->mii_media);
	}
	if (unp->unp_ifp_attached) {
		if (!usbnet_empty_eaddr(un))
			ether_ifdetach(ifp);
		else
			bpf_detach(ifp);
		if_detach(ifp);
	}
	usbnet_ec(un)->ec_mii = NULL;

	usbnet_rx_list_free(un);
	usbnet_tx_list_free(un);
#ifdef USBNET_NETCONS
	if (unp->unp_nc_si != NULL) {
		softint_disestablish(unp->unp_nc_si);
		unp->unp_nc_si = NULL;
	}
	if (unp->unp_nc_m != NULL) {
		m_freem(unp->unp_nc_m);
		unp->unp_nc_m = NULL;
	}
#endif

	rnd_detach_source(&unp->unp_rndsrc);

	threadpool_job_destroy(&unp->unp_reset_job);
	if (unp->unp_reset_pool != NULL)
		threadpool_put(unp->unp_reset_pool, PRI_NONE);

	mutex_destroy(&unp->unp_mcastlock);
	mutex_destroy(&unp->unp_miilock);
	mutex_destroy(&unp->unp_rxlock);
	mutex_destroy(&unp->unp_txlock);

	callout_destroy(&unp->unp_stat_ch);

	pmf_device_deregister(un->un_dev);

	/*
	 * Notify userland that we're going away, if we arrived in the
	 * first place.
	 */
	if (unp->unp_ifp_attached) {
		usbd_add_drv_event(USB_EVENT_DRIVER_DETACH, un->un_udev,
		    un->un_dev);
	}

	evcnt_detach(&unp->unp_ev_probe);
	evcnt_detach(&unp->unp_ev_reenum);
	evcnt_detach(&unp->unp_ev_reset);
	evcnt_detach(&unp->unp_ev_rxdead);
	evcnt_detach(&unp->unp_ev_rxrestart);

	kmem_free(unp, sizeof(*unp));
	un->un_pri = NULL;

	return 0;
}

int
usbnet_activate(device_t self, devact_t act)
{
	USBNETHIST_FUNC(); USBNETHIST_CALLED();
	struct usbnet * const un = device_private(self);
	struct usbnet_private * const unp = un->un_pri;
	struct ifnet * const ifp = usbnet_ifp(un);

	switch (act) {
	case DVACT_DEACTIVATE:
		if_deactivate(ifp);

		atomic_store_relaxed(&unp->unp_dying, true);

		mutex_enter(&unp->unp_miilock);
		unp->unp_stopped = true;
		mutex_exit(&unp->unp_miilock);

		mutex_enter(&unp->unp_rxlock);
		unp->unp_rxstopped = true;
		mutex_exit(&unp->unp_rxlock);

		mutex_enter(&unp->unp_txlock);
		unp->unp_txstopped = true;
		mutex_exit(&unp->unp_txlock);

		return 0;
	default:
		return EOPNOTSUPP;
	}
}

MODULE(MODULE_CLASS_MISC, usbnet, NULL);

static int
usbnet_modcmd(modcmd_t cmd, void *arg)
{
	switch (cmd) {
	case MODULE_CMD_INIT:
		return 0;
	case MODULE_CMD_FINI:
		return 0;
	case MODULE_CMD_STAT:
	case MODULE_CMD_AUTOUNLOAD:
	default:
		return ENOTTY;
	}
}
