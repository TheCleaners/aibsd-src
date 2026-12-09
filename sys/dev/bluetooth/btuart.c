/*	$NetBSD: btuart.c,v 1.32 2024/07/05 04:31:50 rin Exp $	*/

/*-
 * Copyright (c) 2006, 2007 KIYOHARA Takashi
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
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: btuart.c,v 1.32 2024/07/05 04:31:50 rin Exp $");

#include <sys/param.h>
#include <sys/conf.h>
#include <sys/device.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/kauth.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/mbuf.h>
#include <sys/proc.h>
#include <sys/syslimits.h>
#include <sys/systm.h>
#include <sys/poll.h>
#include <sys/select.h>
#include <sys/tty.h>

#include <sys/bus.h>
#include <sys/intr.h>

#include <netbt/bluetooth.h>
#include <netbt/hci.h>

#include "ioconf.h"

struct btuart_softc {
	device_t	sc_dev;
	struct tty *	sc_tp;		/* tty pointer */

	bool		sc_enabled;	/* device is enabled */
	struct hci_unit *sc_unit;	/* Bluetooth HCI handle */
	struct bt_stats	sc_stats;

	int		sc_state;	/* receive state */
	int		sc_want;	/* how much we want */
	struct mbuf *	sc_rxp;		/* incoming packet */
	uint8_t		sc_hunt[5];	/* header candidate */
	int		sc_huntlen;
	u_int		sc_skipped;	/* bytes skipped while hunting */
	uint8_t		sc_skipbuf[12];	/* the first of them, for the report */
	bool		sc_rescanning;
	struct timeval	sc_synclast;	/* last lost sync report */

	bool		sc_xmit;	/* transmit is active */
	struct mbuf *	sc_txp;		/* outgoing packet */

	bool		sc_dead;	/* the controller stopped */
	struct selinfo	sc_rsel;	/* waiting for that */

	/* transmit queues */
	MBUFQ_HEAD()	sc_cmdq;
	MBUFQ_HEAD()	sc_aclq;
	MBUFQ_HEAD()	sc_scoq;
};

/* sc_state */
#define BTUART_RECV_PKT_TYPE	0	/* packet type */
#define BTUART_RECV_HDR		1	/* packet header */
#define BTUART_RECV_DATA	2	/* packet payload */
#define BTUART_HUNT		3	/* lost sync, looking for a header */

/* Bytes of a dropped packet looked through again for a header. */
#define BTUART_RESCAN		64

static int btuart_match(device_t, cfdata_t, void *);
static void btuart_attach(device_t, device_t, void *);
static int btuart_detach(device_t, int);

static int btuartopen(dev_t, struct tty *);
static int btuartclose(struct tty *, int);
static int btuartioctl(struct tty *, u_long, void *, int, struct lwp *);
static int btuartinput(int, struct tty *);
static void btuart_byte(struct btuart_softc *, uint8_t);
static void btuart_lostsync(struct btuart_softc *, struct mbuf *);

static const struct timeval btuart_synclog = { 10, 0 };
static int btuartstart(struct tty *);
static int btuartpoll(struct tty *, int, struct lwp *);
static void btuart_dead(device_t);

static int btuart_enable(device_t);
static void btuart_disable(device_t);
static void btuart_output_cmd(device_t, struct mbuf *);
static void btuart_output_acl(device_t, struct mbuf *);
static void btuart_output_sco(device_t, struct mbuf *);
static void btuart_stats(device_t, struct bt_stats *, int);

/*
 * It doesn't need to be exported, as only btuartattach() uses it,
 * but there's no "official" way to make it static.
 */
CFATTACH_DECL_NEW(btuart, sizeof(struct btuart_softc),
    btuart_match, btuart_attach, btuart_detach, NULL);

static struct linesw btuart_disc = {
	.l_name =	"btuart",
	.l_open =	btuartopen,
	.l_close =	btuartclose,
	.l_read =	ttyerrio,
	.l_write =	ttyerrio,
	.l_ioctl =	btuartioctl,
	.l_rint =	btuartinput,
	.l_start =	btuartstart,
	.l_modem =	ttymodem,
	.l_poll =	btuartpoll,
};

static const struct hci_if btuart_hci = {
	.enable =	btuart_enable,
	.disable =	btuart_disable,
	.output_cmd =	btuart_output_cmd,
	.output_acl =	btuart_output_acl,
	.output_sco =	btuart_output_sco,
	.get_stats =	btuart_stats,
	.ipl =		IPL_TTY,
	.dead =		btuart_dead,
};

/*****************************************************************************
 *
 *	autoconf(9) functions
 */

/*
 * pseudo-device attach routine.
 */
void
btuartattach(int num __unused)
{
	int error;

	error = ttyldisc_attach(&btuart_disc);
	if (error) {
		aprint_error("%s: unable to register line discipline, "
		    "error = %d\n", btuart_cd.cd_name, error);

		return;
	}

	error = config_cfattach_attach(btuart_cd.cd_name, &btuart_ca);
	if (error) {
		aprint_error("%s: unable to register cfattach, error = %d\n",
		    btuart_cd.cd_name, error);

		config_cfdriver_detach(&btuart_cd);
		(void) ttyldisc_detach(&btuart_disc);
	}
}

/*
 * Autoconf match routine.
 */
static int
btuart_match(device_t self __unused, cfdata_t cfdata __unused,
	     void *arg __unused)
{

	/* pseudo-device; always present */
	return 1;
}

/*
 * Autoconf attach routine.
 * Called by config_attach_pseudo(9) when we open the line discipline.
 */
static void
btuart_attach(device_t parent __unused, device_t self, void *aux __unused)
{
	struct btuart_softc *sc = device_private(self);

	sc->sc_dev = self;
	selinit(&sc->sc_rsel);

	MBUFQ_INIT(&sc->sc_cmdq);
	MBUFQ_INIT(&sc->sc_aclq);
	MBUFQ_INIT(&sc->sc_scoq);

	/* Attach Bluetooth unit */
	sc->sc_unit = hci_attach_pcb(&btuart_hci, self, 0);
	if (sc->sc_unit == NULL)
		aprint_error_dev(self, "HCI attach failed\n");
}

/*
 * Autoconf detach routine.
 * Called when we close the line discipline.
 */
static int
btuart_detach(device_t self, int flags __unused)
{
	struct btuart_softc *sc = device_private(self);

	btuart_disable(self);

	if (sc->sc_unit) {
		hci_detach_pcb(sc->sc_unit);
		sc->sc_unit = NULL;
	}
	seldestroy(&sc->sc_rsel);

	return 0;
}

/*****************************************************************************
 *
 *	Line discipline functions.
 */

/*
 * The tty polls as hung up once the controller has stopped: its
 * program (btattach) closes the line and opens it again, which starts
 * the chip from power-up where the port can do that.
 */
static int
btuartpoll(struct tty *tp, int events __unused, struct lwp *l)
{
	struct btuart_softc *sc = tp->t_sc;

	if (sc == NULL)
		return POLLHUP;
	/*
	 * Record first: a dead() after the check below then finds us.
	 * selrecord() and selnotify() share a lock, so a dead() before
	 * the record is seen by the check.
	 */
	selrecord(l, &sc->sc_rsel);
	return sc->sc_dead ? POLLHUP : 0;
}

static void
btuart_dead(device_t self)
{
	struct btuart_softc *sc = device_private(self);

	if (sc->sc_dead)
		return;
	sc->sc_dead = true;
	aprint_error_dev(self, "controller stopped, hanging up the line\n");
	selnotify(&sc->sc_rsel, POLLHUP, 0);
}

static int
btuartopen(dev_t devno __unused, struct tty *tp)
{
	struct btuart_softc *sc;
	device_t dev;
	cfdata_t cfdata;
	struct lwp *l = curlwp;		/* XXX */
	int error, unit, s;

	error = kauth_authorize_device(l->l_cred, KAUTH_DEVICE_BLUETOOTH_BTUART,
	    KAUTH_ARG(KAUTH_REQ_DEVICE_BLUETOOTH_BTUART_ADD), NULL, NULL, NULL);
	if (error)
		return (error);

	s = spltty();

	if (tp->t_linesw == &btuart_disc) {
		sc = tp->t_sc;
		if (sc != NULL) {
			splx(s);
			return EBUSY;
		}
	}

	cfdata = malloc(sizeof(struct cfdata), M_DEVBUF, M_WAITOK);
	for (unit = 0; unit < btuart_cd.cd_ndevs; unit++)
		if (device_lookup(&btuart_cd, unit) == NULL)
			break;

	cfdata->cf_name = btuart_cd.cd_name;
	cfdata->cf_atname = btuart_cd.cd_name;
	cfdata->cf_unit = unit;
	cfdata->cf_fstate = FSTATE_STAR;

	dev = config_attach_pseudo(cfdata);
	if (dev == NULL) {
		free(cfdata, M_DEVBUF);
		splx(s);
		return EIO;
	}
	sc = device_private(dev);

	aprint_normal_dev(dev, "major %llu minor %llu\n",
	    (unsigned long long)major(tp->t_dev),
	    (unsigned long long)minor(tp->t_dev));

	sc->sc_tp = tp;
	tp->t_sc = sc;

	ttylock(tp);
	ttyflush(tp, FREAD | FWRITE);
	ttyunlock(tp);

	splx(s);

	return 0;
}

static int
btuartclose(struct tty *tp, int flag __unused)
{
	struct btuart_softc *sc = tp->t_sc;
	cfdata_t cfdata;
	int s;

	s = spltty();

	ttylock(tp);
	ttyflush(tp, FREAD | FWRITE);
	ttyunlock(tp);	/* XXX */

	ttyldisc_release(tp->t_linesw);
	tp->t_linesw = ttyldisc_default();

	if (sc != NULL) {
		tp->t_sc = NULL;
		if (sc->sc_tp == tp) {
			cfdata = device_cfdata(sc->sc_dev);
			config_detach(sc->sc_dev, 0);
			free(cfdata, M_DEVBUF);
		}
	}

	splx(s);

	return 0;
}

static int
btuartioctl(struct tty *tp, u_long cmd, void *data __unused,
    int flag __unused, struct lwp *l __unused)
{
	struct btuart_softc *sc = tp->t_sc;
	int error;

	/*
	 * XXX
	 * This function can be called without KERNEL_LOCK when caller's
	 * struct cdevsw is set D_MPSAFE. Is KERNEL_LOCK required?
	 */

	if (sc == NULL || tp != sc->sc_tp)
		return EPASSTHROUGH;

	switch(cmd) {
	default:
		error = EPASSTHROUGH;
		break;
	}

	return error;
}

/*
 * H4 has no framing beyond the packet type byte and the length in each
 * header, so a byte lost on the wire makes the parser read the next
 * packet's bytes as part of the current one.  Headers are checked
 * against what a controller may send; on a bad one the receiver drops
 * the packet and hunts, byte by byte, for the next plausible header.
 */

/* Connection handles run up to 0x0eff. */
#define BTUART_HANDLE_MAX	0x0eff

/* Longest ACL payload a controller passes up: a 3-DH5 packet. */
#define BTUART_ACL_MAXLEN	1021

static int
btuart_hdrlen(uint8_t type)
{

	switch (type) {
	case HCI_ACL_DATA_PKT:
		return sizeof(hci_acldata_hdr_t);
	case HCI_SCO_DATA_PKT:
		return sizeof(hci_scodata_hdr_t);
	case HCI_EVENT_PKT:
		return sizeof(hci_event_hdr_t);
	default:
		return 0;
	}
}

/*
 * Check a complete header (type byte first).  Return the payload
 * length, or -1 when no controller sends such a header.
 */
static int
btuart_hdrcheck(struct btuart_softc *sc, const uint8_t *p)
{
	uint16_t h, len;

	switch (p[0]) {
	case HCI_ACL_DATA_PKT:
		h = le16dec(p + 1);
		len = le16dec(p + 3);
		/*
		 * From a controller: a connection handle, a start or
		 * continuing fragment, point to point.
		 */
		if (HCI_CON_HANDLE(h) > BTUART_HANDLE_MAX ||
		    HCI_PB_FLAG(h) == 0 || HCI_PB_FLAG(h) == 3 ||
		    HCI_BC_FLAG(h) != 0 ||
		    len > MAX(BTUART_ACL_MAXLEN, sc->sc_unit->hci_max_acl_size))
			return -1;
		return len;

	case HCI_SCO_DATA_PKT:
		h = le16dec(p + 1);
		if (HCI_CON_HANDLE(h) > BTUART_HANDLE_MAX)
			return -1;
		return p[3];

	case HCI_EVENT_PKT:
		len = p[2];
		switch (p[1]) {
		case 0x00:
			return -1;
		case HCI_EVENT_CON_COMPL:
			return len == sizeof(hci_con_compl_ep) ? len : -1;
		case HCI_EVENT_DISCON_COMPL:
			return len == sizeof(hci_discon_compl_ep) ? len : -1;
		case HCI_EVENT_COMMAND_COMPL:
			return len >= sizeof(hci_command_compl_ep) ? len : -1;
		case HCI_EVENT_COMMAND_STATUS:
			return len == sizeof(hci_command_status_ep) ? len : -1;
		case HCI_EVENT_NUM_COMPL_PKTS:
			/* a count, then a handle and a number for each */
			return len >= 5 && (len - 1) % 4 == 0 ? len : -1;
		case HCI_EVENT_BT_LOGO:
		case HCI_EVENT_VENDOR:
			return len;
		default:
			/* event codes defined so far */
			return p[1] <= 0x5f ? len : -1;
		}

	default:
		return -1;
	}
}

/* Check a complete packet whose payload has a structure to check. */
static bool
btuart_pktcheck(struct mbuf *m)
{
	uint8_t hdr[4];

	if (m->m_pkthdr.len < 4)
		return true;
	m_copydata(m, 0, sizeof(hdr), hdr);
	if (hdr[0] == HCI_EVENT_PKT && hdr[1] == HCI_EVENT_NUM_COMPL_PKTS)
		return hdr[2] == 1 + 4 * hdr[3];
	return true;
}

static void
btuart_deliver(struct btuart_softc *sc)
{
	struct mbuf *m = sc->sc_rxp;
	uint8_t type;

	sc->sc_rxp = NULL;
	type = *mtod(m, uint8_t *);

	if (!btuart_pktcheck(m)) {
		btuart_lostsync(sc, m);
		return;
	}

	switch (type) {
	case HCI_ACL_DATA_PKT:
		if (!hci_input_acl(sc->sc_unit, m))
			sc->sc_stats.err_rx++;
		sc->sc_stats.acl_rx++;
		break;
	case HCI_SCO_DATA_PKT:
		if (!hci_input_sco(sc->sc_unit, m))
			sc->sc_stats.err_rx++;
		sc->sc_stats.sco_rx++;
		break;
	case HCI_EVENT_PKT:
		if (!hci_input_event(sc->sc_unit, m))
			sc->sc_stats.err_rx++;
		sc->sc_stats.evt_rx++;
		break;
	}
	sc->sc_state = BTUART_RECV_PKT_TYPE;
}

/*
 * Drop a packet that cannot be right and look for the next header in
 * its bytes after the type byte, then in what follows.
 */
static void
btuart_lostsync(struct btuart_softc *sc, struct mbuf *m)
{
	uint8_t buf[BTUART_RESCAN];
	int n = 0, i;

	sc->sc_stats.err_rx++;
	if (m != NULL) {
		n = MIN(m->m_pkthdr.len - 1, (int)sizeof(buf));
		if (n > 0)
			m_copydata(m, 1, n, buf);
		m_freem(m);
	}
	sc->sc_rxp = NULL;

	if (sc->sc_state != BTUART_HUNT) {
		sc->sc_state = BTUART_HUNT;
		sc->sc_huntlen = 0;
		sc->sc_skipped = 0;
	}

	/* Not from inside a rescan: drop what it would rescan again. */
	if (sc->sc_rescanning)
		return;
	sc->sc_rescanning = true;
	for (i = 0; i < n; i++)
		btuart_byte(sc, buf[i]);
	sc->sc_rescanning = false;
}

/* Take a header found while hunting and continue with its payload. */
static void
btuart_hunt(struct btuart_softc *sc, uint8_t c)
{
	struct mbuf *m;
	int hl = 0, len = 0;

	sc->sc_hunt[sc->sc_huntlen++] = c;

	while (sc->sc_huntlen > 0) {
		hl = btuart_hdrlen(sc->sc_hunt[0]);
		if (hl != 0 && sc->sc_huntlen < hl)
			return;		/* want more */
		if (hl != 0 && (len = btuart_hdrcheck(sc, sc->sc_hunt)) >= 0)
			break;

		/* no packet starts here */
		if (sc->sc_skipped < sizeof(sc->sc_skipbuf))
			sc->sc_skipbuf[sc->sc_skipped] = sc->sc_hunt[0];
		memmove(sc->sc_hunt, sc->sc_hunt + 1, --sc->sc_huntlen);
		sc->sc_skipped++;
	}
	if (sc->sc_huntlen == 0)
		return;

	MGETHDR(m, M_DONTWAIT, MT_DATA);
	if (m == NULL) {
		sc->sc_huntlen = 0;
		return;
	}
	memcpy(mtod(m, uint8_t *), sc->sc_hunt, hl);
	m->m_pkthdr.len = m->m_len = hl;
	sc->sc_rxp = m;
	sc->sc_huntlen = 0;

	if (ratecheck(&sc->sc_synclast, &btuart_synclog)) {
		u_int i;

		aprint_error_dev(sc->sc_dev,
		    "lost sync, resynchronized after %u bytes:",
		    sc->sc_skipped);
		for (i = 0; i < MIN(sc->sc_skipped, sizeof(sc->sc_skipbuf));
		    i++)
			printf(" %02x", sc->sc_skipbuf[i]);
		printf("%s, then", sc->sc_skipped > sizeof(sc->sc_skipbuf) ?
		    " ..." : "");
		for (i = 0; i < (u_int)hl; i++)
			printf(" %02x", sc->sc_hunt[i]);
		printf("\n");
	}

	sc->sc_state = BTUART_RECV_DATA;
	sc->sc_want = len;
	if (len == 0)
		btuart_deliver(sc);
}

/* Add a byte to the packet being received. */
static bool
btuart_append(struct btuart_softc *sc, uint8_t c)
{
	struct mbuf *m = sc->sc_rxp;
	int space = 0;

	if (m != NULL) {
		while (m->m_next)
			m = m->m_next;
		space = M_TRAILINGSPACE(m);
	}

	if (space == 0) {
		if (m == NULL) {
			MGETHDR(m, M_DONTWAIT, MT_DATA);
			if (m == NULL)
				return false;
			m->m_pkthdr.len = m->m_len = 0;
			sc->sc_rxp = m;
		} else {
			MGET(m->m_next, M_DONTWAIT, MT_DATA);
			if (m->m_next == NULL)
				return false;
			m = m->m_next;
			m->m_len = 0;
			if (sc->sc_want > MINCLSIZE)
				MCLGET(m, M_DONTWAIT);
		}
	}

	mtod(m, uint8_t *)[m->m_len++] = c;
	sc->sc_rxp->m_pkthdr.len++;
	return true;
}

static void
btuart_byte(struct btuart_softc *sc, uint8_t c)
{
	uint8_t hdr[sizeof(hci_acldata_hdr_t)];
	int hl, len;

	if (sc->sc_state == BTUART_HUNT) {
		btuart_hunt(sc, c);
		return;
	}

	if (sc->sc_state == BTUART_RECV_PKT_TYPE) {
		if ((hl = btuart_hdrlen(c)) == 0) {
			btuart_lostsync(sc, NULL);
			btuart_hunt(sc, c);
			return;
		}
		sc->sc_state = BTUART_RECV_HDR;
		sc->sc_want = hl;
	}

	if (!btuart_append(sc, c)) {
		aprint_error_dev(sc->sc_dev, "out of memory\n");
		btuart_lostsync(sc, sc->sc_rxp);
		return;
	}

	if (--sc->sc_want > 0)
		return;		/* want more */

	if (sc->sc_state == BTUART_RECV_HDR) {
		/* headers fit the first mbuf */
		memcpy(hdr, mtod(sc->sc_rxp, uint8_t *), sc->sc_rxp->m_len);
		if ((len = btuart_hdrcheck(sc, hdr)) < 0) {
			btuart_lostsync(sc, sc->sc_rxp);
			return;
		}
		sc->sc_state = BTUART_RECV_DATA;
		sc->sc_want = len;
		if (len > 0)
			return;
	}

	btuart_deliver(sc);
}

static int
btuartinput(int c, struct tty *tp)
{
	struct btuart_softc *sc = tp->t_sc;

	if (!sc->sc_enabled)
		return 0;

	sc->sc_stats.byte_rx++;
	btuart_byte(sc, c & TTY_CHARMASK);
	return 0;
}

static int
btuartstart(struct tty *tp)
{
	struct btuart_softc *sc = tp->t_sc;
	struct mbuf *m;
	int count, rlen;
	uint8_t *rptr;

	if (!sc->sc_enabled)
		return 0;

	m = sc->sc_txp;
	if (m == NULL) {
		if (MBUFQ_FIRST(&sc->sc_cmdq)) {
			MBUFQ_DEQUEUE(&sc->sc_cmdq, m);
			sc->sc_stats.cmd_tx++;
		} else if (MBUFQ_FIRST(&sc->sc_scoq)) {
			MBUFQ_DEQUEUE(&sc->sc_scoq, m);
			sc->sc_stats.sco_tx++;
		} else if (MBUFQ_FIRST(&sc->sc_aclq)) {
			MBUFQ_DEQUEUE(&sc->sc_aclq, m);
			sc->sc_stats.acl_tx++;
		} else {
			sc->sc_xmit = false;
			return 0; /* no more to send */
		}

		sc->sc_txp = m;
		sc->sc_xmit = true;
	}

	count = 0;
	rlen = 0;
	rptr = mtod(m, uint8_t *);

	for(;;) {
		if (rlen >= m->m_len) {
			m = m->m_next;
			if (m == NULL) {
				m = sc->sc_txp;
				sc->sc_txp = NULL;

				if (M_GETCTX(m, void *) == NULL)
					m_freem(m);
				else if (!hci_complete_sco(sc->sc_unit, m))
					sc->sc_stats.err_tx++;

				break;
			}

			rlen = 0;
			rptr = mtod(m, uint8_t *);
			continue;
		}

		if (putc(*rptr++, &tp->t_outq) < 0) {
			/*
			 * Trim what went out from the head of the packet:
			 * the next call starts there, and earlier mbufs of
			 * the chain would otherwise go out again.
			 */
			m_adj(sc->sc_txp, count);
			break;
		}
		rlen++;
		count++;
	}

	sc->sc_stats.byte_tx += count;

	if (tp->t_outq.c_cc != 0 && tp->t_oproc != NULL)
		(*tp->t_oproc)(tp);

	return 0;
}

/*****************************************************************************
 *
 *	bluetooth(9) functions
 */

static int
btuart_enable(device_t self)
{
	struct btuart_softc *sc = device_private(self);
	int s;

	if (sc->sc_enabled)
		return 0;

	s = spltty();

	sc->sc_enabled = true;
	sc->sc_xmit = false;

	splx(s);

	return 0;
}

static void
btuart_disable(device_t self)
{
	struct btuart_softc *sc = device_private(self);
	int s;

	if (!sc->sc_enabled)
		return;

	s = spltty();

	m_freem(sc->sc_rxp);
	sc->sc_rxp = NULL;
	sc->sc_state = BTUART_RECV_PKT_TYPE;
	sc->sc_huntlen = 0;

	m_freem(sc->sc_txp);
	sc->sc_txp = NULL;

	MBUFQ_DRAIN(&sc->sc_cmdq);
	MBUFQ_DRAIN(&sc->sc_aclq);
	MBUFQ_DRAIN(&sc->sc_scoq);

	sc->sc_enabled = false;

	splx(s);
}

static void
btuart_output_cmd(device_t self, struct mbuf *m)
{
	struct btuart_softc *sc = device_private(self);
	int s;

	KASSERT(sc->sc_enabled);

	M_SETCTX(m, NULL);

	s = spltty();
	MBUFQ_ENQUEUE(&sc->sc_cmdq, m);
	if (!sc->sc_xmit)
		btuartstart(sc->sc_tp);

	splx(s);
}

static void
btuart_output_acl(device_t self, struct mbuf *m)
{
	struct btuart_softc *sc = device_private(self);
	int s;

	KASSERT(sc->sc_enabled);

	M_SETCTX(m, NULL);

	s = spltty();
	MBUFQ_ENQUEUE(&sc->sc_aclq, m);
	if (!sc->sc_xmit)
		btuartstart(sc->sc_tp);

	splx(s);
}

static void
btuart_output_sco(device_t self, struct mbuf *m)
{
	struct btuart_softc *sc = device_private(self);
	int s;

	KASSERT(sc->sc_enabled);

	s = spltty();
	MBUFQ_ENQUEUE(&sc->sc_scoq, m);
	if (!sc->sc_xmit)
		btuartstart(sc->sc_tp);

	splx(s);
}

static void
btuart_stats(device_t self, struct bt_stats *dest, int flush)
{
	struct btuart_softc *sc = device_private(self);
	int s;

	s = spltty();

	memcpy(dest, &sc->sc_stats, sizeof(struct bt_stats));

	if (flush)
		memset(&sc->sc_stats, 0, sizeof(struct bt_stats));

	splx(s);
}
