/*
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Linux's packet sockets (AF_PACKET): capturing and sending whole frames,
 * as libpcap and DHCP clients do.
 *
 * A socket listens at the taps of bpf(4) as an in-kernel client of it, and
 * sends the way a bpf descriptor does.  What it captures is queued on the
 * socket's receive buffer, or, if the program asked for one, copied into a
 * ring of memory that the program maps.
 *
 * The packets are shown as Linux shows them: on a loopback interface with
 * an Ethernet header of zeroes, once as they go out and once as they come
 * in.
 *
 * Locks, taken in this order:
 *
 *	pk_cfg_lock	(adaptive, one for all) what is configured: binding,
 *			memberships, filter and ring.  Held across calls
 *			into bpf and the interfaces.  Never taken with a
 *			socket lock or an interface lock held.
 *	solock		one per socket: the receive buffer and so_error.
 *	pk_lock		(spin, per socket) what the tap uses.
 *	pk_spin		(spin) the sockets with work for the soft interrupt.
 *
 * The tap cannot take a socket lock (bpf_client_fn_t), so a soft interrupt
 * moves what it queued to the receive buffer and wakes the sleepers.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/callout.h>
#include <sys/condvar.h>
#include <sys/domain.h>
#include <sys/event.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/intr.h>
#include <sys/kauth.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/lwp.h>
#include <sys/mbuf.h>
#include <sys/mutex.h>
#include <sys/poll.h>
#include <sys/proc.h>
#include <sys/protosw.h>
#include <sys/psref.h>
#include <sys/queue.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/socketvar.h>
#include <sys/syscallargs.h>

#include <uvm/uvm_extern.h>
#include <uvm/uvm_object.h>

#include <net/bpf.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_ether.h>
#include <net/if_types.h>
#include <net/pfil.h>

#include <netinet/in.h>
#ifdef INET6
#include <netinet6/in6_var.h>
#endif

#include <compat/linux/common/linux_types.h>
#include <compat/linux/common/linux_socket.h>
#include <compat/linux/common/linux_packet.h>

/* The send buffer limits the frame that can be sent. */
#define	PK_SNDSPACE	(128 * 1024)
#define	PK_RCVSPACE	212992
#define	PK_MAXMREQS	256
/* Retirement time of a TPACKET_V3 block if the program names none. */
#define	PK_RETIRE_MS	8

/* The address of a packet socket: sockaddr_ll with our first two bytes. */
struct pk_sockaddr {
	uint8_t		spk_len;
	sa_family_t	spk_family;
	uint16_t	spk_protocol;
	int32_t		spk_ifindex;
	uint16_t	spk_hatype;
	uint8_t		spk_pkttype;
	uint8_t		spk_halen;
	uint8_t		spk_addr[8];
};
__CTASSERT(sizeof(struct pk_sockaddr) == sizeof(struct linux_sockaddr_ll));

/* What is queued with a packet, in the mbuf ahead of its data. */
struct pk_meta {
	struct pk_sockaddr		from;
	struct linux_tpacket_auxdata	aux;
	struct timespec			ts;
};
__CTASSERT(sizeof(struct pk_meta) <= MLEN);

/* A packet at a tap, as Linux shows it.  Made anew for each one. */
struct pk_view {
	/* taken apart */
	u_int		pv_skip;	/* bytes of the tap not shown */
	u_int		pv_linkoff;	/* link header bytes after those */
	bool		pv_synth;	/* a made-up Ethernet header */
	u_int		pv_maclen;	/* link header of the raw view */
	uint16_t	pv_protocol;	/* network order */
	uint8_t		pv_pkttype;
	uint8_t		pv_halen;
	uint8_t		pv_addr[8];
	struct ether_header pv_eh;	/* the made-up one */
	uint8_t		pv_intype;	/* of the way in, on loopback */
	/* put together */
	struct mbuf	pv_hdr;
	struct mbuf	pv_rest;
	struct mbuf	*pv_head;
	u_int		pv_len;
};

/* What the filter can ask for besides the packet. */
struct pk_filteraux {
	uint32_t	protocol;
	uint32_t	pkttype;
	uint32_t	ifindex;
};

/* A receive ring: blocks of memory, mapped here and by the program. */
struct pk_ring {
	struct uvm_object	*r_uobj;
	vaddr_t			r_kva;
	size_t			r_size;
	u_int			r_version;
	u_int			r_block_size;
	u_int			r_block_nr;
	u_int			r_frame_size;
	u_int			r_frame_nr;
	u_int			r_fpb;		/* frames per block */
	/* TPACKET_V1 and V2: the frame to fill. */
	u_int			r_head;
	/* TPACKET_V3: the block being filled. */
	u_int			r_blk;
	u_int			r_off;		/* of the next packet */
	u_int			r_last;		/* of the packet before */
	u_int			r_first;	/* of the first packet */
	u_int			r_tov;		/* in ticks */
	uint64_t		r_seq;
	bool			r_open;
	bool			r_frozen;
};

struct pk_mreq {
	LIST_ENTRY(pk_mreq)	pm_entry;
	int			pm_ifindex;
	uint16_t		pm_type;
	uint16_t		pm_alen;
	uint8_t			pm_addr[8];
};

struct linux_packet {
	struct socket		*pk_so;
	kcondvar_t		pk_cv;		/* the soft interrupt is done */
	LIST_ENTRY(linux_packet) pk_entry;	/* cfg and pk_spin */
	TAILQ_ENTRY(linux_packet) pk_pendq;	/* pk_spin */
	bool			pk_onpending;	/* pk_spin */
	bool			pk_downed;	/* pk_spin */
	volatile unsigned int	pk_busy;	/* soft interrupts at work */
	bool			pk_dead;	/* solock */

	/* pk_cfg_lock */
	struct bpf_client	*pk_client;
	LIST_HEAD(, pk_mreq)	pk_mreqs;
	u_int			pk_nmreqs;
	bool			pk_filter_locked;

	bool			pk_cooked;	/* SOCK_DGRAM */
	int			pk_sockproto;	/* as socket(2) was told */

	kmutex_t		pk_lock;
	/* Written with pk_cfg_lock and pk_lock, read with either. */
	uint16_t		pk_protocol;	/* network order; 0: none */
	int			pk_ifindex;	/* 0: any, -1: gone */
	struct bpf_insn		*pk_filter;
	u_int			pk_flen;
	struct pk_ring		*pk_ring;
	/* pk_lock */
	u_int			pk_version;
	u_int			pk_reserve;
	bool			pk_auxdata;
	bool			pk_ignore_outgoing;
	int			pk_tsopt;	/* SO_TIMESTAMP* or 0 */
	struct mbuf		*pk_qhead;
	struct mbuf		**pk_qtail;
	size_t			pk_qbytes;
	bool			pk_wake;
	uint32_t		pk_packets;
	uint32_t		pk_drops;
	uint32_t		pk_freezes;
	struct pk_view		pk_view;
	callout_t		pk_retire;
};

static kmutex_t			pk_cfg_lock;
static kmutex_t			pk_spin;
static LIST_HEAD(, linux_packet) pk_sockets = LIST_HEAD_INITIALIZER(pk_sockets);
static TAILQ_HEAD(, linux_packet) pk_pending =
    TAILQ_HEAD_INITIALIZER(pk_pending);
static void			*pk_sih;
static bpf_ctx_t		*pk_bpfctx;
static size_t			pk_ring_bytes;	/* pk_cfg_lock */

static struct domain packet_domain = {
	.dom_family	= AF_LINUX_PACKET,
	.dom_name	= "linux_packet",
};

static void	pk_tap(void *, const struct bpf_tap *);
static void	pk_retire_block(void *);

/* ------------------------------------------------------------------------ */
/* Deferring to the soft interrupt. */

static void
pk_enqueue_locked(struct linux_packet *pk)
{

	KASSERT(mutex_owned(&pk_spin));

	if (!pk->pk_onpending) {
		pk->pk_onpending = true;
		TAILQ_INSERT_TAIL(&pk_pending, pk, pk_pendq);
	}
	softint_schedule(pk_sih);
}

static void
pk_schedule(struct linux_packet *pk)
{

	mutex_spin_enter(&pk_spin);
	pk_enqueue_locked(pk);
	mutex_spin_exit(&pk_spin);
}

/* A control message for the queue, appended to *ctlp; false if none. */
static bool
pk_control(struct mbuf **ctlp, const void *data, size_t len, int type,
    int level)
{
	struct mbuf *m;

	m = sbcreatecontrol(__UNCONST(data), len, type, level);
	if (m == NULL)
		return false;
	while (*ctlp != NULL)
		ctlp = &(*ctlp)->m_next;
	*ctlp = m;
	return true;
}

/* Put one queued packet, with what goes with it, on the receive buffer. */
static bool
pk_append(struct linux_packet *pk, const struct pk_meta *meta,
    struct mbuf *data, bool auxdata, int tsopt)
{
	struct socket *so = pk->pk_so;
	struct mbuf *control = NULL;
	struct timeval tv;
	int64_t ts[2];
	uint32_t len;
	bool ok;

	len = meta->aux.tp_snaplen;
	ok = pk_control(&control, &len, sizeof(len), LINUX_PK_CMSG_LEN,
	    LINUX_SOL_PACKET);
	if (ok && auxdata)
		ok = pk_control(&control, &meta->aux, sizeof(meta->aux),
		    LINUX_PK_CMSG_AUXDATA, LINUX_SOL_PACKET);
	if (ok && (so->so_options & SO_TIMESTAMP) != 0) {
		/* The padding goes out too. */
		memset(&tv, 0, sizeof(tv));
		TIMESPEC_TO_TIMEVAL(&tv, &meta->ts);
		ok = pk_control(&control, &tv, sizeof(tv), SCM_TIMESTAMP,
		    SOL_SOCKET);
	} else if (ok && tsopt != 0) {
		ts[0] = meta->ts.tv_sec;
		ts[1] = tsopt == LINUX_SO_TIMESTAMP_NEW ?
		    meta->ts.tv_nsec / 1000 : meta->ts.tv_nsec;
		ok = pk_control(&control, ts, sizeof(ts), tsopt,
		    LINUX_SOL_PACKET);
	}
	if (ok && sbappendaddr(&so->so_rcv,
	    (const struct sockaddr *)&meta->from, data, control) != 0)
		return true;
	m_freem(control);
	m_freem(data);
	return false;
}

static void
pk_process(struct linux_packet *pk)
{
	struct socket *so = pk->pk_so;
	struct mbuf *q, *next, *data;
	struct pk_meta meta;
	bool downed, wake, auxdata;
	uint32_t lost = 0;
	int tsopt;

	KASSERT(solocked(so));

	mutex_spin_enter(&pk_spin);
	downed = pk->pk_downed;
	pk->pk_downed = false;
	mutex_spin_exit(&pk_spin);

	mutex_spin_enter(&pk->pk_lock);
	q = pk->pk_qhead;
	pk->pk_qhead = NULL;
	pk->pk_qtail = &pk->pk_qhead;
	pk->pk_qbytes = 0;
	wake = pk->pk_wake;
	pk->pk_wake = false;
	auxdata = pk->pk_auxdata;
	tsopt = pk->pk_tsopt;
	mutex_spin_exit(&pk->pk_lock);

	for (; q != NULL; q = next) {
		next = q->m_nextpkt;
		q->m_nextpkt = NULL;
		memcpy(&meta, mtod(q, void *), sizeof(meta));
		data = q->m_next;
		q->m_next = NULL;
		m_free(q);
		if (pk_append(pk, &meta, data, auxdata, tsopt))
			wake = true;
		else
			lost++;
	}
	if (lost != 0) {
		mutex_spin_enter(&pk->pk_lock);
		pk->pk_drops += lost;
		mutex_spin_exit(&pk->pk_lock);
	}
	if (downed) {
		so->so_error = ENETDOWN;
		wake = true;
		sowwakeup(so);
	}
	if (wake)
		sorwakeup(so);
}

static void
pk_softint(void *cookie)
{
	struct linux_packet *pk;
	struct socket *so;

	mutex_spin_enter(&pk_spin);
	while ((pk = TAILQ_FIRST(&pk_pending)) != NULL) {
		TAILQ_REMOVE(&pk_pending, pk, pk_pendq);
		pk->pk_onpending = false;
		atomic_inc_uint(&pk->pk_busy);
		mutex_spin_exit(&pk_spin);

		/* Detaching waits until we are done with it. */
		so = pk->pk_so;
		solock(so);
		if (!pk->pk_dead)
			pk_process(pk);
		atomic_dec_uint(&pk->pk_busy);
		cv_broadcast(&pk->pk_cv);
		sounlock(so);

		mutex_spin_enter(&pk_spin);
	}
	mutex_spin_exit(&pk_spin);
}

/* ------------------------------------------------------------------------ */
/* Taking packets apart. */

static uint16_t
pk_ip_protocol(const struct mbuf *m, u_int off, u_int len)
{
	uint8_t v;

	if (off >= len)
		return 0;
	m_copydata(__UNCONST(m), off, sizeof(v), &v);
	switch (v >> 4) {
	case 4:
		return htons(ETHERTYPE_IP);
	case 6:
		return htons(ETHERTYPE_IPV6);
	default:
		return 0;
	}
}

static uint16_t
pk_af_protocol(uint32_t af)
{

	switch (af) {
	case AF_INET:
		return htons(ETHERTYPE_IP);
	case AF_INET6:
		return htons(ETHERTYPE_IPV6);
	default:
		return 0;
	}
}

/* The protocol of an Ethernet frame of len bytes, which is m. */
static uint16_t
pk_ether_protocol(const struct ether_header *eh, const struct mbuf *m,
    u_int off, u_int len)
{
	uint16_t type = 0;

	if (ntohs(eh->ether_type) >= 0x600)
		return eh->ether_type;
	/* A length: 802.3 raw, or with an LLC header. */
	if (len >= off + sizeof(type))
		m_copydata(__UNCONST(m), off, sizeof(type), &type);
	return htons(type == 0xffff ? LINUX_ETH_P_802_3 : LINUX_ETH_P_802_2);
}

/* Whom a frame that came in was for. */
static uint8_t
pk_ether_pkttype(const uint8_t *dst, const void *own)
{

	if (memcmp(dst, etherbroadcastaddr, ETHER_ADDR_LEN) == 0)
		return LINUX_PACKET_BROADCAST;
	if (ETHER_IS_MULTICAST(dst))
		return LINUX_PACKET_MULTICAST;
	if (own != NULL && memcmp(dst, own, ETHER_ADDR_LEN) != 0)
		return LINUX_PACKET_OTHERHOST;
	return LINUX_PACKET_HOST;
}

/*
 * Find out what a tapped packet is.  The pkttype is that of the way in or
 * out; on loopback the caller sets it, once for each.
 */
static bool
pk_parse(const struct bpf_tap *bt, struct pk_view *pv)
{
	static const uint8_t zero[ETHER_ADDR_LEN];
	const struct ifnet *ifp = bt->bt_ifp;
	const struct sockaddr_dl *sdl;
	struct mbuf *m = __UNCONST(bt->bt_m);
	const bool out = bt->bt_direction == BPF_D_OUT;
	struct ether_header eh;
	struct m_tag *mtag;
	uint32_t af;
	uint16_t type;
	uint8_t ppp[4];

	pv->pv_skip = 0;
	pv->pv_linkoff = 0;
	pv->pv_synth = false;
	pv->pv_maclen = 0;
	pv->pv_protocol = 0;
	pv->pv_halen = 0;
	memset(pv->pv_addr, 0, sizeof(pv->pv_addr));
	pv->pv_pkttype = out ? LINUX_PACKET_OUTGOING : LINUX_PACKET_HOST;
	pv->pv_intype = LINUX_PACKET_HOST;

	switch (bt->bt_dlt) {
	case DLT_EN10MB:
		if (bt->bt_len < sizeof(eh))
			return false;
		m_copydata(m, 0, sizeof(eh), &eh);
		pv->pv_linkoff = pv->pv_maclen = sizeof(eh);
		pv->pv_protocol = pk_ether_protocol(&eh, m, sizeof(eh),
		    bt->bt_len);
		pv->pv_halen = ETHER_ADDR_LEN;
		memcpy(pv->pv_addr, eh.ether_shost, ETHER_ADDR_LEN);
		if (!out) {
			sdl = ifp->if_sadl;
			pv->pv_pkttype = pk_ether_pkttype(eh.ether_dhost,
			    sdl == NULL ? NULL : CLLADDR(sdl));
		}
		break;

	case DLT_NULL:
		/* The address family is in front. */
		if (bt->bt_len < sizeof(af))
			return false;
		m_copydata(m, 0, sizeof(af), &af);
		pv->pv_skip = sizeof(af);
		pv->pv_protocol = pk_af_protocol(af);
		if ((ifp->if_flags & IFF_LOOPBACK) == 0)
			break;
		pv->pv_synth = true;
		pv->pv_maclen = sizeof(eh);
		pv->pv_halen = ETHER_ADDR_LEN;
		memset(&pv->pv_eh, 0, sizeof(pv->pv_eh));
		pv->pv_eh.ether_type = pv->pv_protocol;
		/* A packet socket's frame still has its header. */
		if (out && bt->bt_pkt != NULL && (mtag = m_tag_find(bt->bt_pkt,
		    PACKET_TAG_LINUX_LINK)) != NULL) {
			memcpy(&pv->pv_eh, mtag + 1, sizeof(pv->pv_eh));
			pv->pv_protocol = pk_ether_protocol(&pv->pv_eh, m,
			    sizeof(af), bt->bt_len);
			memcpy(pv->pv_addr, pv->pv_eh.ether_shost,
			    ETHER_ADDR_LEN);
			pv->pv_intype = pk_ether_pkttype(pv->pv_eh.ether_dhost,
			    zero);
		}
		break;

	case DLT_RAW:
		pv->pv_protocol = pk_ip_protocol(m, 0, bt->bt_len);
		break;

	case DLT_PPP:
		if (bt->bt_len < sizeof(ppp))
			return false;
		m_copydata(m, 0, sizeof(ppp), ppp);
		pv->pv_skip = sizeof(ppp);
		type = (ppp[2] << 8) | ppp[3];
		pv->pv_protocol = type == 0x21 ? htons(ETHERTYPE_IP) :
		    type == 0x57 ? htons(ETHERTYPE_IPV6) : 0;
		break;

	default:
		break;
	}
	return true;
}

/* Make tmp the rest of the chain m from byte off on. */
static void
pk_skip(struct mbuf *tmp, const struct mbuf *m, u_int off)
{

	while (m != NULL && off >= (u_int)m->m_len) {
		off -= m->m_len;
		m = m->m_next;
	}
	tmp->m_type = MT_DATA;
	tmp->m_flags = 0;
	tmp->m_nextpkt = NULL;
	if (m == NULL) {
		tmp->m_next = NULL;
		tmp->m_data = tmp->m_dat;
		tmp->m_len = 0;
	} else {
		tmp->m_next = m->m_next;
		tmp->m_data = mtod(m, char *) + off;
		tmp->m_len = m->m_len - off;
	}
}

/* The packet as a socket of this kind reads it: pv_head and pv_len. */
static void
pk_build(const struct bpf_tap *bt, struct pk_view *pv, bool cooked)
{
	const u_int off = pv->pv_skip + (cooked ? pv->pv_linkoff : 0);

	pk_skip(&pv->pv_rest, bt->bt_m, off);
	pv->pv_head = &pv->pv_rest;
	pv->pv_len = bt->bt_len - off;

	if (pv->pv_synth && !cooked) {
		pv->pv_hdr.m_type = MT_DATA;
		pv->pv_hdr.m_flags = 0;
		pv->pv_hdr.m_nextpkt = NULL;
		pv->pv_hdr.m_next = &pv->pv_rest;
		pv->pv_hdr.m_data = pv->pv_hdr.m_dat;
		pv->pv_hdr.m_len = sizeof(pv->pv_eh);
		memcpy(pv->pv_hdr.m_dat, &pv->pv_eh, sizeof(pv->pv_eh));
		pv->pv_head = &pv->pv_hdr;
		pv->pv_len += sizeof(pv->pv_eh);
	}
}

/* A copy of the first len bytes of a view, for the queue. */
static struct mbuf *
pk_copy(struct mbuf *head, u_int len)
{
	struct mbuf *m, *n, **np;
	u_int off = 0, cnt;

	MGETHDR(m, M_DONTWAIT, MT_DATA);
	if (m == NULL)
		return NULL;
	m_reset_rcvif(m);
	m->m_len = 0;
	m->m_pkthdr.len = len;
	n = m;
	np = &m->m_next;
	for (;;) {
		if (len - off > (n == m ? MHLEN : MLEN)) {
			MCLGET(n, M_DONTWAIT);
			if ((n->m_flags & M_EXT) == 0)
				goto fail;
		}
		cnt = MIN(len - off, (n->m_flags & M_EXT) != 0 ? MCLBYTES :
		    n == m ? MHLEN : MLEN);
		m_copydata(head, off, cnt, mtod(n, void *));
		n->m_len = cnt;
		off += cnt;
		if (off == len)
			return m;
		MGET(n, M_DONTWAIT, MT_DATA);
		if (n == NULL)
			goto fail;
		*np = n;
		np = &n->m_next;
	}
fail:
	m_freem(m);
	return NULL;
}

static void
pk_fill_addr(struct pk_sockaddr *spk, const struct bpf_tap *bt,
    const struct pk_view *pv, uint8_t pkttype)
{

	memset(spk, 0, sizeof(*spk));
	spk->spk_len = sizeof(*spk);
	spk->spk_family = AF_LINUX_PACKET;
	spk->spk_protocol = pv->pv_protocol;
	spk->spk_ifindex = bt->bt_ifp->if_index;
	spk->spk_hatype = linux_iftype(bt->bt_ifp);
	spk->spk_pkttype = pkttype;
	spk->spk_halen = pv->pv_halen;
	memcpy(spk->spk_addr, pv->pv_addr, sizeof(spk->spk_addr));
}

/* ------------------------------------------------------------------------ */
/* The ring, filled.  All with pk_lock held. */

static inline void *
pk_block(const struct pk_ring *r, u_int i)
{

	return (void *)(r->r_kva + (size_t)i * r->r_block_size);
}

static inline void *
pk_frame(const struct pk_ring *r, u_int i)
{

	return (char *)pk_block(r, i / r->r_fpb) +
	    (size_t)(i % r->r_fpb) * r->r_frame_size;
}

/* Where sockaddr_ll follows the header of a frame of this version. */
static inline u_int
pk_sll_offset(u_int ver)
{

	return LINUX_TPACKET_ALIGN(ver == LINUX_TPACKET_V3 ?
	    sizeof(struct linux_tpacket3_hdr) :
	    sizeof(struct linux_tpacket2_hdr));
}

/* tp_hdrlen in the kernel's sense: the header and sockaddr_ll. */
static inline u_int
pk_hdrlen(u_int ver)
{

	return pk_sll_offset(ver) + sizeof(struct linux_sockaddr_ll);
}

static uint32_t
pk_frame_status(const struct pk_ring *r, u_int i)
{
	const void *f = pk_frame(r, i);

	if (r->r_version == LINUX_TPACKET_V1)
		return (uint32_t)atomic_load_acquire((const unsigned long *)f);
	return atomic_load_acquire((const uint32_t *)f);
}

static uint32_t
pk_block_status(const struct pk_ring *r, u_int i)
{
	const struct linux_tpacket_block_desc *bd = pk_block(r, i);

	return atomic_load_acquire(&bd->block_status);
}

/* Is there something the program has not yet given back? */
static bool
pk_ring_readable(const struct pk_ring *r)
{

	if (r->r_version == LINUX_TPACKET_V3)
		return pk_block_status(r, (r->r_blk + r->r_block_nr - 1) %
		    r->r_block_nr) != LINUX_TP_STATUS_KERNEL;
	return pk_frame_status(r, (r->r_head + r->r_frame_nr - 1) %
	    r->r_frame_nr) != LINUX_TP_STATUS_KERNEL;
}

static void
pk_block_close(struct linux_packet *pk, uint32_t flags)
{
	struct pk_ring *r = pk->pk_ring;
	struct linux_tpacket_block_desc *bd = pk_block(r, r->r_blk);
	struct linux_tpacket3_hdr *h;

	KASSERT(r->r_open);

	if (r->r_off > r->r_first) {
		h = (void *)((char *)bd + r->r_last);
		h->tp_next_offset = 0;
	}
	if (pk->pk_drops != 0)
		flags |= LINUX_TP_STATUS_LOSING;
	atomic_store_release(&bd->block_status,
	    LINUX_TP_STATUS_USER | flags);
	r->r_blk = (r->r_blk + 1) % r->r_block_nr;
	r->r_open = false;
	pk->pk_wake = true;
	pk_schedule(pk);
}

static bool
pk_block_open(struct linux_packet *pk, const struct timespec *ts)
{
	struct pk_ring *r = pk->pk_ring;
	struct linux_tpacket_block_desc *bd = pk_block(r, r->r_blk);

	if (pk_block_status(r, r->r_blk) != LINUX_TP_STATUS_KERNEL) {
		/* The queue freezes until this block is given back. */
		if (!r->r_frozen) {
			r->r_frozen = true;
			pk->pk_freezes++;
		}
		return false;
	}
	r->r_frozen = false;
	bd->version = LINUX_TPACKET_V3;
	bd->offset_to_priv = sizeof(*bd);
	bd->num_pkts = 0;
	bd->offset_to_first_pkt = r->r_first;
	bd->blk_len = r->r_first;
	bd->seq_num = ++r->r_seq;
	bd->ts_first_sec = bd->ts_last_sec = ts->tv_sec;
	bd->ts_first_nsec = bd->ts_last_nsec = ts->tv_nsec;
	r->r_off = r->r_first;
	r->r_open = true;
	callout_schedule(&pk->pk_retire, r->r_tov);
	return true;
}

static void
pk_retire_block(void *arg)
{
	struct linux_packet *pk = arg;

	mutex_spin_enter(&pk->pk_lock);
	if (pk->pk_ring != NULL && pk->pk_ring->r_open &&
	    pk->pk_ring->r_off > pk->pk_ring->r_first)
		pk_block_close(pk, LINUX_TP_STATUS_BLK_TMO);
	mutex_spin_exit(&pk->pk_lock);
}

/* Where the link header and the network header go in a frame. */
static void
pk_offsets(const struct linux_packet *pk, const struct pk_view *pv,
    u_int *macoffp, u_int *netoffp)
{
	const u_int hdrlen = pk_hdrlen(pk->pk_ring->r_version);

	if (pk->pk_cooked) {
		*macoffp = *netoffp = LINUX_TPACKET_ALIGN(hdrlen) + 16 +
		    pk->pk_reserve;
	} else {
		*netoffp = LINUX_TPACKET_ALIGN(hdrlen +
		    MAX(pv->pv_maclen, 16)) + pk->pk_reserve;
		*macoffp = *netoffp - pv->pv_maclen;
	}
}

static void
pk_fill_sll(void *p, const struct pk_sockaddr *spk)
{
	struct linux_sockaddr_ll sll;

	memcpy(&sll, spk, sizeof(sll));
	sll.sll_family = LINUX_AF_PACKET;
	memcpy(p, &sll, sizeof(sll));
}

static void
pk_ring_frame(struct linux_packet *pk, const struct pk_sockaddr *spk,
    u_int snaplen, uint32_t status, const struct timespec *ts)
{
	struct pk_ring *r = pk->pk_ring;
	const struct pk_view *pv = &pk->pk_view;
	struct linux_tpacket_hdr *h1;
	struct linux_tpacket2_hdr *h2;
	char *f = pk_frame(r, r->r_head);
	u_int macoff, netoff;

	if (pk_frame_status(r, r->r_head) != LINUX_TP_STATUS_KERNEL) {
		pk->pk_drops++;
		return;
	}
	pk_offsets(pk, pv, &macoff, &netoff);
	if (netoff > UINT16_MAX) {
		pk->pk_drops++;
		return;
	}
	if (macoff > r->r_frame_size) {
		macoff = r->r_frame_size;
		netoff = MIN(netoff, r->r_frame_size);
	}
	snaplen = MIN(snaplen, r->r_frame_size - macoff);
	if (pk->pk_drops != 0)
		status |= LINUX_TP_STATUS_LOSING;

	m_copydata(pv->pv_head, 0, snaplen, f + macoff);
	pk_fill_sll(f + pk_sll_offset(r->r_version), spk);
	if (r->r_version == LINUX_TPACKET_V1) {
		h1 = (void *)f;
		h1->tp_len = pv->pv_len;
		h1->tp_snaplen = snaplen;
		h1->tp_mac = macoff;
		h1->tp_net = netoff;
		h1->tp_sec = ts->tv_sec;
		h1->tp_usec = ts->tv_nsec / 1000;
#ifdef _LP64
		h1->tp_pad = 0;
#endif
		atomic_store_release(&h1->tp_status, status);
	} else {
		h2 = (void *)f;
		h2->tp_len = pv->pv_len;
		h2->tp_snaplen = snaplen;
		h2->tp_mac = macoff;
		h2->tp_net = netoff;
		h2->tp_sec = ts->tv_sec;
		h2->tp_nsec = ts->tv_nsec;
		h2->tp_vlan_tci = 0;
		h2->tp_vlan_tpid = 0;
		memset(h2->tp_padding, 0, sizeof(h2->tp_padding));
		atomic_store_release(&h2->tp_status, status);
	}
	r->r_head = (r->r_head + 1) % r->r_frame_nr;
	pk->pk_wake = true;
	pk_schedule(pk);
}

static void
pk_ring_block(struct linux_packet *pk, const struct pk_sockaddr *spk,
    u_int snaplen, uint32_t status, const struct timespec *ts)
{
	struct pk_ring *r = pk->pk_ring;
	const struct pk_view *pv = &pk->pk_view;
	struct linux_tpacket_block_desc *bd;
	struct linux_tpacket3_hdr *h;
	u_int macoff, netoff, max, need;

	pk_offsets(pk, pv, &macoff, &netoff);
	if (netoff > UINT16_MAX) {
		pk->pk_drops++;
		return;
	}
	max = r->r_block_size - r->r_first;
	if (macoff > max) {
		macoff = max;
		netoff = MIN(netoff, max);
	}
	snaplen = MIN(snaplen, max - macoff);
	need = roundup2(macoff + snaplen, 8);

	if (r->r_open && need > r->r_block_size - r->r_off)
		pk_block_close(pk, 0);
	if (!r->r_open && !pk_block_open(pk, ts)) {
		pk->pk_drops++;
		return;
	}
	bd = pk_block(r, r->r_blk);
	h = (void *)((char *)bd + r->r_off);
	memset(h, 0, sizeof(*h));
	h->tp_next_offset = need;
	h->tp_sec = ts->tv_sec;
	h->tp_nsec = ts->tv_nsec;
	h->tp_snaplen = snaplen;
	h->tp_len = pv->pv_len;
	h->tp_status = status;
	h->tp_mac = macoff;
	h->tp_net = netoff;
	pk_fill_sll((char *)h + pk_sll_offset(r->r_version), spk);
	m_copydata(pv->pv_head, 0, snaplen, (char *)h + macoff);

	bd->num_pkts++;
	bd->blk_len += need;
	bd->ts_last_sec = ts->tv_sec;
	bd->ts_last_nsec = ts->tv_nsec;
	r->r_last = r->r_off;
	r->r_off += need;
}

/* ------------------------------------------------------------------------ */
/* Capture. */

static void
pk_queue(struct linux_packet *pk, const struct pk_sockaddr *spk,
    u_int snaplen, uint32_t status, const struct timespec *ts)
{
	const struct pk_view *pv = &pk->pk_view;
	struct socket *so = pk->pk_so;
	struct pk_meta meta;
	struct mbuf *q, *data;

	if (pk->pk_qbytes + atomic_load_relaxed(&so->so_rcv.sb_cc) >=
	    atomic_load_relaxed(&so->so_rcv.sb_hiwat))
		goto drop;
	MGET(q, M_DONTWAIT, MT_DATA);
	if (q == NULL)
		goto drop;
	data = pk_copy(pv->pv_head, snaplen);
	if (data == NULL) {
		m_free(q);
		goto drop;
	}
	memset(&meta, 0, sizeof(meta));
	meta.from = *spk;
	meta.aux.tp_status = status;
	meta.aux.tp_len = pv->pv_len;
	meta.aux.tp_snaplen = snaplen;
	meta.aux.tp_net = pk->pk_cooked ? 0 : pv->pv_maclen;
	meta.ts = *ts;
	memcpy(mtod(q, void *), &meta, sizeof(meta));
	q->m_len = sizeof(meta);
	q->m_next = data;
	q->m_nextpkt = NULL;
	*pk->pk_qtail = q;
	pk->pk_qtail = &q->m_nextpkt;
	pk->pk_qbytes += snaplen;
	pk_schedule(pk);
	return;
drop:
	pk->pk_drops++;
}

static void
pk_deliver(struct linux_packet *pk, const struct bpf_tap *bt, uint8_t pkttype)
{
	struct pk_view *pv = &pk->pk_view;
	struct pk_filteraux aux;
	struct pk_sockaddr spk;
	struct timespec ts;
	uint32_t mem[BPF_MEMWORDS];
	bpf_args_t args;
	uint32_t status = LINUX_TP_STATUS_USER;
	u_int snaplen;

	pk_build(bt, pv, pk->pk_cooked);
	snaplen = pv->pv_len;
	if (pk->pk_filter != NULL) {
		aux.protocol = ntohs(pv->pv_protocol);
		aux.pkttype = pkttype;
		aux.ifindex = bt->bt_ifp->if_index;
		memset(&args, 0, sizeof(args));
		args.pkt = (const uint8_t *)pv->pv_head;
		args.wirelen = pv->pv_len;
		args.buflen = 0;	/* pkt is an mbuf chain */
		args.mem = mem;
		args.arg = &aux;
		snaplen = bpf_filter_ext(pk_bpfctx, pk->pk_filter, &args);
		if (snaplen == 0)
			return;
		snaplen = MIN(snaplen, pv->pv_len);
	}
	pk->pk_packets++;

	/* A checksum that the hardware has yet to fill in. */
	if (bt->bt_direction == BPF_D_OUT && bt->bt_pkt != NULL &&
	    (bt->bt_pkt->m_pkthdr.csum_flags & (M_CSUM_TCPv4 |
	    M_CSUM_UDPv4 | M_CSUM_TCPv6 | M_CSUM_UDPv6)) != 0)
		status |= LINUX_TP_STATUS_CSUMNOTREADY;
	pk_fill_addr(&spk, bt, pv, pkttype);
	nanotime(&ts);

	if (pk->pk_ring == NULL)
		pk_queue(pk, &spk, snaplen, status, &ts);
	else if (pk->pk_ring->r_version == LINUX_TPACKET_V3)
		pk_ring_block(pk, &spk, snaplen, status, &ts);
	else
		pk_ring_frame(pk, &spk, snaplen, status, &ts);
}

/* The listener of bpf: see bpf_client_fn_t. */
static void
pk_tap(void *arg, const struct bpf_tap *bt)
{
	struct linux_packet *pk = arg;
	struct pk_view *pv = &pk->pk_view;
	bool every, match;
	uint8_t pkttype;

	mutex_spin_enter(&pk->pk_lock);
	if (pk->pk_protocol == 0 || !pk_parse(bt, pv))
		goto out;
	every = pk->pk_protocol == htons(LINUX_ETH_P_ALL);
	match = every || pk->pk_protocol == pv->pv_protocol;
	pkttype = pv->pv_pkttype;

	if (bt->bt_direction == BPF_D_OUT) {
		/*
		 * What goes out is seen by sockets for every protocol,
		 * except the one that sends it.
		 */
		if (every && !bt->bt_own && !pk->pk_ignore_outgoing)
			pk_deliver(pk, bt, pkttype);
		/* What goes out on loopback also comes in. */
		if ((bt->bt_ifp->if_flags & IFF_LOOPBACK) != 0 &&
		    bt->bt_dlt == DLT_NULL && match)
			pk_deliver(pk, bt, pv->pv_intype);
	} else if (match) {
		pk_deliver(pk, bt, pkttype);
	}
out:
	mutex_spin_exit(&pk->pk_lock);
}

/* ------------------------------------------------------------------------ */
/* Binding.  With pk_cfg_lock held. */

static int
pk_bind(struct linux_packet *pk, int ifindex, uint16_t protocol)
{
	struct socket *so = pk->pk_so;
	struct ifnet *ifp = NULL;
	struct psref psref;
	bool down;
	int bound, error = 0;

	KASSERT(mutex_owned(&pk_cfg_lock));

	bound = curlwp_bind();
	if (ifindex != 0) {
		ifp = if_get_byindex(ifindex, &psref);
		if (ifp == NULL) {
			error = ENODEV;
			goto out;
		}
	}
	if (protocol == 0)
		protocol = pk->pk_protocol;

	if (protocol == 0) {
		bpf_client_unbind(pk->pk_client);
	} else if ((error = bpf_client_bind(pk->pk_client, ifp)) != 0) {
		error = ENODEV;		/* nothing can be captured there */
		goto put;
	}
	mutex_spin_enter(&pk->pk_lock);
	pk->pk_protocol = protocol;
	pk->pk_ifindex = ifindex;
	mutex_spin_exit(&pk->pk_lock);

	down = ifp != NULL && protocol != 0 && (ifp->if_flags & IFF_UP) == 0;
	if (down) {
		solock(so);
		so->so_error = ENETDOWN;
		sorwakeup(so);
		sounlock(so);
	}
put:
	if (ifp != NULL)
		if_put(ifp, &psref);
out:
	curlwp_bindx(bound);
	return error;
}

/* ------------------------------------------------------------------------ */
/* Memberships.  With pk_cfg_lock held. */

static int
pk_multi(struct ifnet *ifp, const struct sockaddr *sa, bool add)
{
	int error;

	KERNEL_LOCK_UNLESS_NET_MPSAFE();
	error = if_mcast_op(ifp, add ? SIOCADDMULTI : SIOCDELMULTI, sa);
	KERNEL_UNLOCK_UNLESS_NET_MPSAFE();
	return error;
}

static int
pk_mreq_apply(struct ifnet *ifp, const struct pk_mreq *pm, bool add)
{
	struct sockaddr_storage ss;
	struct sockaddr *sa = (struct sockaddr *)&ss;
	int error = 0;

	memset(&ss, 0, sizeof(ss));
	switch (pm->pm_type) {
	case LINUX_PACKET_MR_PROMISC:
	case LINUX_PACKET_MR_UNICAST:
		KERNEL_LOCK_UNLESS_NET_MPSAFE();
		error = ifpromisc(ifp, add);
		KERNEL_UNLOCK_UNLESS_NET_MPSAFE();
		break;
	case LINUX_PACKET_MR_MULTICAST:
		if ((ifp->if_flags & IFF_MULTICAST) == 0 ||
		    ifp->if_addrlen != ETHER_ADDR_LEN)
			break;
		sa->sa_len = sizeof(ss);
		sa->sa_family = AF_UNSPEC;
		memcpy(sa->sa_data, pm->pm_addr, ETHER_ADDR_LEN);
		error = pk_multi(ifp, sa, add);
		break;
	case LINUX_PACKET_MR_ALLMULTI:
		if ((ifp->if_flags & IFF_MULTICAST) == 0 ||
		    ifp->if_addrlen != ETHER_ADDR_LEN)
			break;
		/* The unspecified address stands for every group. */
		sa->sa_len = sizeof(struct sockaddr_in);
		sa->sa_family = AF_INET;
		error = pk_multi(ifp, sa, add);
#ifdef INET6
		if (error == 0 || !add) {
			memset(&ss, 0, sizeof(ss));
			sa->sa_len = sizeof(struct sockaddr_in6);
			sa->sa_family = AF_INET6;
			error = pk_multi(ifp, sa, add);
			if (error != 0 && add) {
				/* Both or neither. */
				memset(&ss, 0, sizeof(ss));
				sa->sa_len = sizeof(struct sockaddr_in);
				sa->sa_family = AF_INET;
				(void)pk_multi(ifp, sa, false);
			}
		}
#endif
		break;
	default:
		break;
	}
	return error;
}

/* Undo a membership, if the interface is still there, and free it. */
static void
pk_mreq_drop(struct linux_packet *pk, struct pk_mreq *pm, bool undo)
{
	struct ifnet *ifp;
	struct psref psref;
	int bound;

	LIST_REMOVE(pm, pm_entry);
	pk->pk_nmreqs--;
	if (undo) {
		bound = curlwp_bind();
		ifp = if_get_byindex(pm->pm_ifindex, &psref);
		if (ifp != NULL) {
			(void)pk_mreq_apply(ifp, pm, false);
			if_put(ifp, &psref);
		}
		curlwp_bindx(bound);
	}
	kmem_free(pm, sizeof(*pm));
}

static int
pk_membership(struct linux_packet *pk, const struct linux_packet_mreq *mr,
    bool add)
{
	struct pk_mreq *pm, *n;
	struct ifnet *ifp;
	struct psref psref;
	int bound, error;

	KASSERT(mutex_owned(&pk_cfg_lock));

	pm = kmem_zalloc(sizeof(*pm), KM_SLEEP);
	pm->pm_ifindex = mr->mr_ifindex;
	pm->pm_type = mr->mr_type;
	pm->pm_alen = MIN(mr->mr_alen, sizeof(pm->pm_addr));
	memcpy(pm->pm_addr, mr->mr_address, pm->pm_alen);

	if (!add) {
		LIST_FOREACH(n, &pk->pk_mreqs, pm_entry) {
			if (n->pm_ifindex == pm->pm_ifindex &&
			    n->pm_type == pm->pm_type &&
			    n->pm_alen == pm->pm_alen &&
			    memcmp(n->pm_addr, pm->pm_addr,
			    sizeof(n->pm_addr)) == 0) {
				pk_mreq_drop(pk, n, true);
				break;
			}
		}
		kmem_free(pm, sizeof(*pm));
		return 0;
	}

	bound = curlwp_bind();
	ifp = mr->mr_ifindex > 0 ? if_get_byindex(mr->mr_ifindex, &psref) :
	    NULL;
	if (ifp == NULL) {
		error = ENODEV;
	} else if ((mr->mr_type == LINUX_PACKET_MR_MULTICAST ||
	    mr->mr_type == LINUX_PACKET_MR_UNICAST) &&
	    mr->mr_alen != ifp->if_addrlen) {
		error = EINVAL;
	} else if (pk->pk_nmreqs >= PK_MAXMREQS) {
		error = ENOBUFS;
	} else {
		error = pk_mreq_apply(ifp, pm, true);
	}
	if (ifp != NULL)
		if_put(ifp, &psref);
	curlwp_bindx(bound);

	if (error != 0) {
		kmem_free(pm, sizeof(*pm));
		return error;
	}
	LIST_INSERT_HEAD(&pk->pk_mreqs, pm, pm_entry);
	pk->pk_nmreqs++;
	return 0;
}

/* ------------------------------------------------------------------------ */
/* The filter.  With pk_cfg_lock held. */

static uint32_t
pk_cop_protocol(const bpf_ctx_t *bc, bpf_args_t *args, uint32_t A)
{

	return ((const struct pk_filteraux *)args->arg)->protocol;
}

static uint32_t
pk_cop_pkttype(const bpf_ctx_t *bc, bpf_args_t *args, uint32_t A)
{

	return ((const struct pk_filteraux *)args->arg)->pkttype;
}

static uint32_t
pk_cop_ifindex(const bpf_ctx_t *bc, bpf_args_t *args, uint32_t A)
{

	return ((const struct pk_filteraux *)args->arg)->ifindex;
}

static const bpf_copfunc_t pk_copfuncs[] = {
	pk_cop_protocol,
	pk_cop_pkttype,
	pk_cop_ifindex,
};

/*
 * Linux's classic filters are ours, but for the loads at negative offsets
 * that ask for things beside the packet: those become coprocessor calls.
 */
static int
pk_filter_translate(struct bpf_insn *insns, u_int len)
{
	struct bpf_insn *p;

	for (p = insns; p < insns + len; p++) {
		if (BPF_CLASS(p->code) == BPF_MISC &&
		    BPF_MISCOP(p->code) != BPF_TAX &&
		    BPF_MISCOP(p->code) != BPF_TXA)
			return EINVAL;
		if ((BPF_CLASS(p->code) != BPF_LD &&
		    BPF_CLASS(p->code) != BPF_LDX) ||
		    (BPF_MODE(p->code) != BPF_ABS &&
		    BPF_MODE(p->code) != BPF_MSH) ||
		    (int32_t)p->k >= 0)
			continue;
		if (BPF_CLASS(p->code) != BPF_LD ||
		    BPF_MODE(p->code) != BPF_ABS)
			return EINVAL;
		switch (p->k - LINUX_SKF_AD_OFF) {
		case LINUX_SKF_AD_PROTOCOL:
			p->code = BPF_MISC | BPF_COP;
			p->k = 0;
			break;
		case LINUX_SKF_AD_PKTTYPE:
			p->code = BPF_MISC | BPF_COP;
			p->k = 1;
			break;
		case LINUX_SKF_AD_IFINDEX:
			p->code = BPF_MISC | BPF_COP;
			p->k = 2;
			break;
		case LINUX_SKF_AD_ALU_XOR_X:
			p->code = BPF_ALU | BPF_XOR | BPF_X;
			p->k = 0;
			break;
		default:
			return EINVAL;
		}
	}
	return 0;
}

static void
pk_filter_install(struct linux_packet *pk, struct bpf_insn *insns, u_int len)
{
	struct bpf_insn *old;
	u_int oldlen;

	mutex_spin_enter(&pk->pk_lock);
	old = pk->pk_filter;
	oldlen = pk->pk_flen;
	pk->pk_filter = insns;
	pk->pk_flen = len;
	mutex_spin_exit(&pk->pk_lock);
	if (old != NULL)
		kmem_free(old, oldlen * sizeof(*old));
}

/* Read a filter program in.  Without pk_cfg_lock. */
static int
pk_filter_read(const void *optval, int optlen, bool c32,
    struct bpf_insn **insnsp, u_int *lenp)
{
	struct {
		uint16_t len;
		const struct bpf_insn *filter;
	} prog;
	struct {
		uint16_t len;
		uint16_t pad;
		uint32_t filter;
	} prog32;
	struct bpf_insn *insns;
	size_t size;
	int error;

	if (c32) {
		if (optlen != sizeof(prog32))
			return EINVAL;
		error = copyin(optval, &prog32, sizeof(prog32));
		prog.len = prog32.len;
		prog.filter = (const void *)(uintptr_t)prog32.filter;
	} else {
		if (optlen != sizeof(prog))
			return EINVAL;
		error = copyin(optval, &prog, sizeof(prog));
	}
	if (error != 0)
		return error;
	if (prog.len == 0 || prog.len > BPF_MAXINSNS)
		return EINVAL;

	size = prog.len * sizeof(*insns);
	insns = kmem_alloc(size, KM_SLEEP);
	error = copyin(prog.filter, insns, size);
	if (error == 0)
		error = pk_filter_translate(insns, prog.len);
	if (error == 0 && !bpf_validate_ext(pk_bpfctx, insns, prog.len))
		error = EINVAL;
	if (error != 0) {
		kmem_free(insns, size);
		return error;
	}
	*insnsp = insns;
	*lenp = prog.len;
	return 0;
}

/* ------------------------------------------------------------------------ */
/* Making and removing rings.  With pk_cfg_lock held. */

static void
pk_ring_free(struct pk_ring *r)
{

	uvm_unmap(kernel_map, r->r_kva, r->r_kva + r->r_size);
	uao_detach(r->r_uobj);
	KASSERT(pk_ring_bytes >= r->r_size);
	pk_ring_bytes -= r->r_size;
	kmem_free(r, sizeof(*r));
}

/*
 * Zeroed memory, wired in the kernel, that a program can map too.  All
 * rings together get no more than a quarter of the memory.
 */
static uint64_t
pk_ring_limit(void)
{

	return (uint64_t)physmem / 4 * PAGE_SIZE;
}

static int
pk_ring_alloc(struct pk_ring *r)
{
	struct uvm_object *uobj;
	vaddr_t va;
	int error;

	if (pk_ring_bytes + (uint64_t)r->r_size > pk_ring_limit())
		return ENOMEM;

	uobj = uao_create(r->r_size, 0);
	rw_enter(uobj->vmobjlock, RW_WRITER);
	uao_set_bound(uobj, r->r_size);
	rw_exit(uobj->vmobjlock);

	/* One reference is ours and one is the kernel mapping's. */
	uao_reference(uobj);
	va = vm_map_min(kernel_map);
	error = uvm_map(kernel_map, &va, r->r_size, uobj, 0, 0,
	    UVM_MAPFLAG(UVM_PROT_RW, UVM_PROT_RW, UVM_INH_NONE,
	    UVM_ADV_RANDOM, 0));
	if (error != 0) {
		uao_detach(uobj);
		uao_detach(uobj);
		return ENOMEM;
	}
	error = uvm_map_pageable(kernel_map, va, va + r->r_size, false, 0);
	if (error != 0) {
		uvm_unmap(kernel_map, va, va + r->r_size);
		uao_detach(uobj);
		return ENOMEM;
	}
	r->r_uobj = uobj;
	r->r_kva = va;
	pk_ring_bytes += r->r_size;
	return 0;
}

/* Take the ring from the tap and free it. */
static void
pk_ring_remove(struct linux_packet *pk)
{
	struct pk_ring *r;

	mutex_spin_enter(&pk->pk_lock);
	r = pk->pk_ring;
	pk->pk_ring = NULL;
	mutex_spin_exit(&pk->pk_lock);
	if (r != NULL) {
		callout_halt(&pk->pk_retire, NULL);
		pk_ring_free(r);
	}
}

static int
pk_ring_set(struct linux_packet *pk, const struct linux_tpacket_req3 *reqp,
    int optlen)
{
	struct linux_tpacket_req3 req = *reqp;
	const struct linux_tpacket_req *q = &req.tp_req;
	const u_int ver = pk->pk_version;
	const size_t reqlen = ver == LINUX_TPACKET_V3 ?
	    sizeof(req) : sizeof(req.tp_req);
	struct pk_ring *r;
	uint64_t first, min, fpb, size;
	int error;

	if (optlen < (int)reqlen)
		return EINVAL;
	/* The older versions have only the first part. */
	memset((char *)&req + reqlen, 0, sizeof(req) - reqlen);

	/* A ring that the program has mapped stays. */
	if (pk->pk_ring != NULL &&
	    atomic_load_relaxed(&pk->pk_ring->r_uobj->uo_refs) > 2)
		return EBUSY;
	if (q->tp_block_nr == 0) {
		if (q->tp_frame_nr != 0)
			return EINVAL;
		pk_ring_remove(pk);
		return 0;
	}
	if (pk->pk_ring != NULL)
		return EBUSY;

	if ((int)q->tp_block_size <= 0 ||
	    (q->tp_block_size & PAGE_MASK) != 0)
		return EINVAL;
	min = (uint64_t)pk_hdrlen(ver) + pk->pk_reserve;
	first = sizeof(struct linux_tpacket_block_desc) +
	    roundup2((uint64_t)req.tp_sizeof_priv, 8);
	if (ver == LINUX_TPACKET_V3 && first + min > q->tp_block_size)
		return EINVAL;
	if (q->tp_frame_size < min ||
	    (q->tp_frame_size % LINUX_TPACKET_ALIGNMENT) != 0)
		return EINVAL;
	fpb = q->tp_block_size / q->tp_frame_size;
	if (fpb == 0 || fpb * q->tp_block_nr != q->tp_frame_nr)
		return EINVAL;

	/* Too big for the limit may also be too big for a size_t. */
	size = (uint64_t)q->tp_block_size * q->tp_block_nr;
	if (size > pk_ring_limit() || size > SIZE_MAX / 2)
		return ENOMEM;

	r = kmem_zalloc(sizeof(*r), KM_SLEEP);
	r->r_size = size;
	r->r_version = ver;
	r->r_block_size = q->tp_block_size;
	r->r_block_nr = q->tp_block_nr;
	r->r_frame_size = q->tp_frame_size;
	r->r_frame_nr = q->tp_frame_nr;
	r->r_fpb = fpb;
	if (ver == LINUX_TPACKET_V3) {
		r->r_first = first;
		r->r_tov = MAX(1, mstohz(MIN(req.tp_retire_blk_tov != 0 ?
		    req.tp_retire_blk_tov : PK_RETIRE_MS, 60000)));
	}
	error = pk_ring_alloc(r);
	if (error != 0) {
		kmem_free(r, sizeof(*r));
		return error;
	}
	mutex_spin_enter(&pk->pk_lock);
	pk->pk_ring = r;
	mutex_spin_exit(&pk->pk_lock);
	return 0;
}

static int
pk_mmap(struct socket *so, off_t *offp, size_t size, int prot, int *flagsp,
    int *advicep, struct uvm_object **uobjp, int *maxprotp)
{
	struct linux_packet *pk = so->so_pcb;
	struct pk_ring *r;
	int error = 0;

	mutex_enter(&pk_cfg_lock);
	r = pk->pk_ring;
	if (r == NULL || *offp != 0 || size != r->r_size) {
		error = EINVAL;
	} else {
		uao_reference(r->r_uobj);
		*uobjp = r->r_uobj;
		*maxprotp = VM_PROT_READ | VM_PROT_WRITE;
		*advicep = UVM_ADV_RANDOM;
	}
	mutex_exit(&pk_cfg_lock);
	return error;
}

/* ------------------------------------------------------------------------ */
/* Socket options. */

static int
pk_getint(const void *optval, int optlen, int *valp)
{

	if (optlen < (int)sizeof(*valp))
		return EINVAL;
	return copyin(optval, valp, sizeof(*valp));
}

/* What an option carries, read in before pk_cfg_lock is taken. */
struct pk_optarg {
	int				val;
	struct linux_packet_mreq	mr;
	struct linux_tpacket_req3	req;
	struct bpf_insn			*insns;
	u_int				len;
};

/*
 * Copy an option in.  The memory is the program's and may be as slow as it
 * likes to arrive: nothing is held here.
 */
static int
pk_readopt(int level, int name, const void *optval, int optlen, bool c32,
    struct pk_optarg *a)
{
	int error;

	memset(a, 0, sizeof(*a));
	if (level == LINUX_SOL_SOCKET) {
		switch (name) {
		case LINUX_SO_ATTACH_FILTER:
			return pk_filter_read(optval, optlen, c32, &a->insns,
			    &a->len);
		case LINUX_SO_DETACH_FILTER:
			return 0;
		case LINUX_SO_LOCK_FILTER:
		case LINUX_SO_TIMESTAMPNS:
		case LINUX_SO_TIMESTAMPNS_NEW:
		case LINUX_SO_TIMESTAMP_NEW:
			return pk_getint(optval, optlen, &a->val);
		}
		/* A short or bad argument comes before an unknown name. */
		if ((error = pk_getint(optval, optlen, &a->val)) != 0)
			return error;
		return ENOPROTOOPT;
	}

	switch (name) {
	case LINUX_PACKET_ADD_MEMBERSHIP:
	case LINUX_PACKET_DROP_MEMBERSHIP:
		if (optlen < (int)sizeof(a->mr))
			return EINVAL;
		if ((error = copyin(optval, &a->mr, sizeof(a->mr))) != 0)
			return error;
		if ((size_t)optlen < offsetof(struct linux_packet_mreq,
		    mr_address) + a->mr.mr_alen)
			return EINVAL;
		return 0;
	case LINUX_PACKET_RX_RING:
		/* How much counts depends on the version: see there. */
		return copyin(optval, &a->req,
		    MIN((size_t)optlen, sizeof(a->req)));
	case LINUX_PACKET_VERSION:
	case LINUX_PACKET_RESERVE:
	case LINUX_PACKET_AUXDATA:
	case LINUX_PACKET_ORIGDEV:
	case LINUX_PACKET_IGNORE_OUTGOING:
		return pk_getint(optval, optlen, &a->val);
	default:
		return ENOPROTOOPT;
	}
}

static int
pk_setopt(struct linux_packet *pk, int level, int name, int optlen,
    struct pk_optarg *a)
{
	struct bpf_insn *old;
	const int val = a->val;

	KASSERT(mutex_owned(&pk_cfg_lock));

	if (level == LINUX_SOL_SOCKET) {
		switch (name) {
		case LINUX_SO_ATTACH_FILTER:
			if (pk->pk_filter_locked)
				return EPERM;
			pk_filter_install(pk, a->insns, a->len);
			a->insns = NULL;	/* the socket's now */
			return 0;
		case LINUX_SO_DETACH_FILTER:
			if (pk->pk_filter_locked)
				return EPERM;
			old = pk->pk_filter;
			if (old == NULL)
				return ENOENT;
			pk_filter_install(pk, NULL, 0);
			return 0;
		}
		switch (name) {
		case LINUX_SO_LOCK_FILTER:
			if (pk->pk_filter_locked && val == 0)
				return EPERM;
			pk->pk_filter_locked = val != 0;
			return 0;
		case LINUX_SO_TIMESTAMPNS:
		case LINUX_SO_TIMESTAMPNS_NEW:
		case LINUX_SO_TIMESTAMP_NEW:
			mutex_spin_enter(&pk->pk_lock);
			if (val != 0)
				pk->pk_tsopt = name;
			else if (pk->pk_tsopt == name)
				pk->pk_tsopt = 0;
			mutex_spin_exit(&pk->pk_lock);
			return 0;
		}
		return ENOPROTOOPT;
	}

	switch (name) {
	case LINUX_PACKET_ADD_MEMBERSHIP:
	case LINUX_PACKET_DROP_MEMBERSHIP:
		return pk_membership(pk, &a->mr,
		    name == LINUX_PACKET_ADD_MEMBERSHIP);
	case LINUX_PACKET_RX_RING:
		return pk_ring_set(pk, &a->req, optlen);
	case LINUX_PACKET_VERSION:
	case LINUX_PACKET_RESERVE:
	case LINUX_PACKET_AUXDATA:
	case LINUX_PACKET_ORIGDEV:
	case LINUX_PACKET_IGNORE_OUTGOING:
		break;
	default:
		return ENOPROTOOPT;
	}

	switch (name) {
	case LINUX_PACKET_VERSION:
		if (val < LINUX_TPACKET_V1 || val > LINUX_TPACKET_V3)
			return EINVAL;
		break;
	case LINUX_PACKET_RESERVE:
		/* A frame with that much room must still be possible. */
		if (val < 0 || val > INT_MAX / 2)
			return EINVAL;
		break;
	}
	if ((name == LINUX_PACKET_VERSION || name == LINUX_PACKET_RESERVE) &&
	    pk->pk_ring != NULL)
		return EBUSY;

	mutex_spin_enter(&pk->pk_lock);
	switch (name) {
	case LINUX_PACKET_VERSION:
		pk->pk_version = val;
		break;
	case LINUX_PACKET_RESERVE:
		pk->pk_reserve = val;
		break;
	case LINUX_PACKET_AUXDATA:
		pk->pk_auxdata = val != 0;
		break;
	case LINUX_PACKET_IGNORE_OUTGOING:
		pk->pk_ignore_outgoing = val != 0;
		break;
	}
	mutex_spin_exit(&pk->pk_lock);
	return 0;
}

/* The socket of a descriptor, if it is a packet socket. */
static int
pk_getsock(int fd, struct socket **sop)
{
	int error;

	if ((error = fd_getsock(fd, sop)) != 0)
		return error;
	if (!linux_packet_so_p(*sop)) {
		fd_putfile(fd);
		return ENOPROTOOPT;
	}
	return 0;
}

int
linux_packet_setsockopt(struct lwp *l, int fd, int level, int name,
    const void *optval, int optlen)
{
	const bool c32 = (l->l_proc->p_flag & PK_32) != 0;
	struct pk_optarg a;
	struct socket *so;
	int error;

	if ((error = pk_getsock(fd, &so)) != 0)
		return error;
	if (optlen < 0) {
		error = EINVAL;
	} else if ((error = pk_readopt(level, name, optval, optlen, c32,
	    &a)) == 0) {
		mutex_enter(&pk_cfg_lock);
		error = pk_setopt(so->so_pcb, level, name, optlen, &a);
		mutex_exit(&pk_cfg_lock);
		if (a.insns != NULL)
			kmem_free(a.insns, a.len * sizeof(*a.insns));
	}
	fd_putfile(fd);
	return error;
}

int
linux_packet_getsockopt(struct lwp *l, int fd, int level, int name,
    void *optval, int *optlen)
{
	struct linux_packet *pk;
	struct linux_tpacket_stats stats;
	struct socket *so;
	const void *p;
	int error, len, val;
	size_t size = sizeof(val);

	if ((error = pk_getsock(fd, &so)) != 0)
		return error;
	pk = so->so_pcb;
	if ((error = copyin(optlen, &len, sizeof(len))) != 0)
		goto out;
	if (len < 0) {
		error = EINVAL;
		goto out;
	}
	p = &val;
	if (level == LINUX_SOL_SOCKET) {
		switch (name) {
		case LINUX_SO_PROTOCOL:
			val = pk->pk_sockproto;
			break;
		case LINUX_SO_LOCK_FILTER:
			val = pk->pk_filter_locked;
			break;
		default:
			error = ENOPROTOOPT;
			goto out;
		}
	} else switch (name) {
	case LINUX_PACKET_STATISTICS:
		mutex_spin_enter(&pk->pk_lock);
		stats.tp_packets = pk->pk_packets;
		stats.tp_drops = pk->pk_drops;
		stats.tp_freeze_q_cnt = pk->pk_freezes;
		size = pk->pk_version == LINUX_TPACKET_V3 ? sizeof(stats) :
		    offsetof(struct linux_tpacket_stats, tp_freeze_q_cnt);
		pk->pk_packets = pk->pk_drops = pk->pk_freezes = 0;
		mutex_spin_exit(&pk->pk_lock);
		p = &stats;
		break;
	case LINUX_PACKET_VERSION:
		val = pk->pk_version;
		break;
	case LINUX_PACKET_RESERVE:
		val = pk->pk_reserve;
		break;
	case LINUX_PACKET_AUXDATA:
		val = pk->pk_auxdata;
		break;
	case LINUX_PACKET_HDRLEN:
		/* The version asked about comes in, its header's length out. */
		if (len < (int)sizeof(val)) {
			error = EINVAL;
			goto out;
		}
		if ((error = copyin(optval, &val, sizeof(val))) != 0)
			goto out;
		switch (val) {
		case LINUX_TPACKET_V1:
			val = sizeof(struct linux_tpacket_hdr);
			break;
		case LINUX_TPACKET_V2:
			val = sizeof(struct linux_tpacket2_hdr);
			break;
		case LINUX_TPACKET_V3:
			val = sizeof(struct linux_tpacket3_hdr);
			break;
		default:
			error = EINVAL;
			goto out;
		}
		break;
	default:
		error = ENOPROTOOPT;
		goto out;
	}
	len = MIN((size_t)len, size);
	error = copyout(p, optval, len);
	if (error == 0)
		error = copyout(&len, optlen, sizeof(len));
out:
	fd_putfile(fd);
	return error;
}

/* ------------------------------------------------------------------------ */
/* Receiving. */

/*
 * recvmsg(2): what the generic code receives, with the control message
 * that says how long the packet is taken off again: with MSG_TRUNC that
 * length is returned, however little was copied.
 */
int
linux_packet_recvmsg_so(struct lwp *l, int s, struct socket *so,
    struct msghdr *mp, struct mbuf **from, struct mbuf **control,
    register_t *retval)
{
	const bool trunc = (mp->msg_flags & MSG_TRUNC) != 0;
	struct mbuf *ctl = NULL, **link, *m;
	struct cmsghdr *cmsg;
	uint32_t len = 0;
	int error;

	mp->msg_flags &= ~MSG_TRUNC;
	error = do_sys_recvmsg_so(l, s, so, mp, from, &ctl, retval);
	if (error != 0)
		return error;
	for (link = &ctl; (m = *link) != NULL;) {
		cmsg = mtod(m, struct cmsghdr *);
		if (cmsg->cmsg_level == LINUX_SOL_PACKET &&
		    cmsg->cmsg_type == LINUX_PK_CMSG_LEN) {
			memcpy(&len, CMSG_DATA(cmsg), sizeof(len));
			*link = m->m_next;
			m_free(m);
		} else {
			link = &m->m_next;
		}
	}
	if (trunc && (mp->msg_flags & MSG_TRUNC) != 0 && len != 0)
		*retval = len;
	if (control != NULL)
		*control = ctl;
	else
		m_freem(ctl);
	return 0;
}

/* ------------------------------------------------------------------------ */
/* The protocol. */

static int
pk_attach(struct socket *so, int proto)
{
	struct linux_packet *pk;
	int error;

	KASSERT(so->so_pcb == NULL);
	KASSERT(so->so_lock == NULL);

	so->so_lock = mutex_obj_alloc(MUTEX_DEFAULT, IPL_NONE);
	solock(so);
	error = soreserve(so, PK_SNDSPACE,
	    MIN(PK_RCVSPACE, sb_max_reservable()));
	if (error != 0)
		return error;

	pk = kmem_zalloc(sizeof(*pk), KM_SLEEP);
	pk->pk_so = so;
	pk->pk_cooked = so->so_type == SOCK_DGRAM;
	pk->pk_sockproto = proto;
	pk->pk_qtail = &pk->pk_qhead;
	pk->pk_version = LINUX_TPACKET_V1;
	LIST_INIT(&pk->pk_mreqs);
	mutex_init(&pk->pk_lock, MUTEX_DEFAULT, IPL_NET);
	cv_init(&pk->pk_cv, "lpacket");
	callout_init(&pk->pk_retire, CALLOUT_MPSAFE);
	callout_setfunc(&pk->pk_retire, pk_retire_block, pk);
	pk->pk_client = bpf_client_create(pk_tap, pk);
	if (pk->pk_client == NULL) {
		/* A kernel without bpf has no packet sockets. */
		error = EAFNOSUPPORT;
		goto fail;
	}
	so->so_pcb = pk;
	/* There is nothing to connect; a destination goes with send. */
	soisconnected(so);
	sounlock(so);

	mutex_enter(&pk_cfg_lock);
	mutex_spin_enter(&pk_spin);
	LIST_INSERT_HEAD(&pk_sockets, pk, pk_entry);
	mutex_spin_exit(&pk_spin);
	/* With a protocol it captures from the start, everywhere. */
	(void)pk_bind(pk, 0, (uint16_t)proto);
	mutex_exit(&pk_cfg_lock);

	solock(so);
	return 0;

fail:
	callout_destroy(&pk->pk_retire);
	cv_destroy(&pk->pk_cv);
	mutex_destroy(&pk->pk_lock);
	kmem_free(pk, sizeof(*pk));
	return error;
}

static void
pk_detach(struct socket *so)
{
	struct linux_packet *pk = so->so_pcb;
	struct pk_mreq *pm;
	struct mbuf *q, *next;

	KASSERT(solocked(so));
	sounlock(so);

	mutex_enter(&pk_cfg_lock);
	/* Nothing more comes from the taps. */
	bpf_client_destroy(pk->pk_client);
	while ((pm = LIST_FIRST(&pk->pk_mreqs)) != NULL)
		pk_mreq_drop(pk, pm, true);
	pk_ring_remove(pk);
	mutex_spin_enter(&pk_spin);
	LIST_REMOVE(pk, pk_entry);
	if (pk->pk_onpending)
		TAILQ_REMOVE(&pk_pending, pk, pk_pendq);
	mutex_spin_exit(&pk_spin);
	pk_filter_install(pk, NULL, 0);
	mutex_exit(&pk_cfg_lock);

	solock(so);
	pk->pk_dead = true;
	while (atomic_load_relaxed(&pk->pk_busy) != 0)
		cv_wait(&pk->pk_cv, so->so_lock);
	so->so_pcb = NULL;

	for (q = pk->pk_qhead; q != NULL; q = next) {
		next = q->m_nextpkt;
		m_freem(q);
	}
	callout_destroy(&pk->pk_retire);
	cv_destroy(&pk->pk_cv);
	mutex_destroy(&pk->pk_lock);
	kmem_free(pk, sizeof(*pk));
}

static int
pk_pr_bind(struct socket *so, struct sockaddr *nam, struct lwp *l)
{
	const struct pk_sockaddr *spk = (const struct pk_sockaddr *)nam;
	int error, ifindex;
	uint16_t protocol;

	KASSERT(solocked(so));

	if (nam->sa_family != AF_LINUX_PACKET || nam->sa_len < sizeof(*spk))
		return EINVAL;
	ifindex = spk->spk_ifindex;
	protocol = spk->spk_protocol;

	sounlock(so);
	mutex_enter(&pk_cfg_lock);
	error = pk_bind(so->so_pcb, ifindex, protocol);
	mutex_exit(&pk_cfg_lock);
	solock(so);
	return error;
}

static int
pk_sockaddr(struct socket *so, struct sockaddr *nam)
{
	struct linux_packet *pk = so->so_pcb;
	struct pk_sockaddr *spk = (struct pk_sockaddr *)nam;
	const struct sockaddr_dl *sdl;
	struct ifnet *ifp;
	struct psref psref;
	int bound;

	KASSERT(solocked(so));

	memset(spk, 0, sizeof(*spk));
	spk->spk_family = AF_LINUX_PACKET;
	mutex_spin_enter(&pk->pk_lock);
	spk->spk_protocol = pk->pk_protocol;
	spk->spk_ifindex = pk->pk_ifindex;
	mutex_spin_exit(&pk->pk_lock);

	if (spk->spk_ifindex > 0) {
		bound = curlwp_bind();
		ifp = if_get_byindex(spk->spk_ifindex, &psref);
		if (ifp != NULL) {
			spk->spk_hatype = linux_iftype(ifp);
			sdl = ifp->if_sadl;
			if ((ifp->if_flags & IFF_LOOPBACK) != 0) {
				spk->spk_halen = ETHER_ADDR_LEN;
			} else if (sdl != NULL) {
				spk->spk_halen = MIN(sdl->sdl_alen,
				    sizeof(spk->spk_addr));
				memcpy(spk->spk_addr, CLLADDR(sdl),
				    spk->spk_halen);
			}
			if_put(ifp, &psref);
		}
		curlwp_bindx(bound);
	}
	spk->spk_len = offsetof(struct pk_sockaddr, spk_addr) +
	    spk->spk_halen;
	return 0;
}

/*
 * Make a frame of what is to be sent and hand it to bpf.  dst is NULL
 * without an address.  Frees m.
 */
static int
pk_output(struct linux_packet *pk, struct ifnet *ifp, struct mbuf *m,
    const struct pk_sockaddr *dst, uint16_t protocol)
{
	const bool loop = (ifp->if_flags & IFF_LOOPBACK) != 0;
	struct ether_header eh;
	const struct sockaddr_dl *sdl;
	struct m_tag *mtag;
	u_int dlt, len = m->m_pkthdr.len, maxlen = ifp->if_mtu;
	sa_family_t af = AF_UNSPEC;
	uint16_t proto;
	bool ether;
	int error;

	error = bpf_if_dlt(ifp, &dlt);
	if (error != 0)
		goto bad;
	/* Loopback takes Ethernet frames, as Linux's does. */
	ether = dlt == DLT_EN10MB || (dlt == DLT_NULL && loop);

	if (ether && !pk->pk_cooked) {
		/* The program made the header. */
		if (len < sizeof(eh)) {
			error = EINVAL;
			goto bad;
		}
		m_copydata(m, 0, sizeof(eh), &eh);
		protocol = eh.ether_type;
		maxlen += sizeof(eh);
		if (protocol == htons(ETHERTYPE_VLAN))
			maxlen += ETHER_VLAN_ENCAP_LEN;
		if (len > maxlen) {
			error = EMSGSIZE;
			goto bad;
		}
		if (loop)
			m_adj(m, sizeof(eh));
	} else {
		if (len > maxlen) {
			error = EMSGSIZE;
			goto bad;
		}
		if (ether) {
			if (!loop && dst == NULL &&
			    (ifp->if_flags & IFF_NOARP) == 0) {
				error = EINVAL;
				goto bad;
			}
			if (!loop && dst != NULL &&
			    dst->spk_halen < ifp->if_addrlen) {
				error = EINVAL;
				goto bad;
			}
			memset(&eh, 0, sizeof(eh));
			if (dst != NULL && dst->spk_halen >= ETHER_ADDR_LEN)
				memcpy(eh.ether_dhost, dst->spk_addr,
				    ETHER_ADDR_LEN);
			sdl = ifp->if_sadl;
			if (!loop && sdl != NULL)
				memcpy(eh.ether_shost, CLLADDR(sdl),
				    ETHER_ADDR_LEN);
			proto = ntohs(protocol);
			eh.ether_type = proto == LINUX_ETH_P_802_2 ||
			    proto == LINUX_ETH_P_802_3 ? htons(len) : protocol;
			if (!loop) {
				M_PREPEND(m, sizeof(eh), M_WAIT);
				if (m == NULL)
					return ENOBUFS;
				memcpy(mtod(m, void *), &eh, sizeof(eh));
			}
		}
	}

	if (ether && loop) {
		/*
		 * There is no room for the header on our loopback: it goes
		 * along for those who listen.
		 */
		mtag = m_tag_get(PACKET_TAG_LINUX_LINK, sizeof(eh), M_WAITOK);
		memcpy(mtag + 1, &eh, sizeof(eh));
		m_tag_prepend(m, mtag);
		protocol = eh.ether_type;
	}

	if (dlt != DLT_EN10MB) {
		/* No link header: only the family says what this is. */
		if (protocol == htons(ETHERTYPE_IP))
			af = AF_INET;
		else if (protocol == htons(ETHERTYPE_IPV6))
			af = AF_INET6;
		else if (!loop) {
			proto = pk_ip_protocol(m, 0, m->m_pkthdr.len);
			af = proto == htons(ETHERTYPE_IP) ? AF_INET :
			    proto == htons(ETHERTYPE_IPV6) ? AF_INET6 :
			    AF_UNSPEC;
		}
	}
	return bpf_client_output(pk->pk_client, ifp, m, af);
bad:
	m_freem(m);
	return error;
}

static int
pk_send(struct socket *so, struct mbuf *m, struct sockaddr *nam,
    struct mbuf *control, struct lwp *l)
{
	struct linux_packet *pk = so->so_pcb;
	struct pk_sockaddr spk;
	const bool named = nam != NULL;
	struct ifnet *ifp;
	struct psref psref;
	uint16_t protocol;
	int bound, error, ifindex;

	KASSERT(solocked(so));

	if (control != NULL) {
		m_freem(control);
		error = EINVAL;
		goto bad;
	}
	mutex_spin_enter(&pk->pk_lock);
	ifindex = pk->pk_ifindex;
	protocol = pk->pk_protocol;
	mutex_spin_exit(&pk->pk_lock);
	if (named) {
		/* The family may be left out when sending, as on Linux. */
		if ((nam->sa_family != AF_LINUX_PACKET &&
		    nam->sa_family != AF_UNSPEC) ||
		    nam->sa_len < sizeof(spk)) {
			error = EINVAL;
			goto bad;
		}
		memcpy(&spk, nam, sizeof(spk));
		ifindex = spk.spk_ifindex;
		protocol = spk.spk_protocol;
	}

	/* The socket's lock is not needed to send. */
	sounlock(so);
	bound = curlwp_bind();
	ifp = ifindex > 0 ? if_get_byindex(ifindex, &psref) : NULL;
	if (ifp == NULL) {
		error = ENXIO;
		m_freem(m);
	} else {
		if ((ifp->if_flags & IFF_UP) == 0) {
			error = ENETDOWN;
			m_freem(m);
		} else {
			error = pk_output(pk, ifp, m, named ? &spk : NULL,
			    protocol);
		}
		if_put(ifp, &psref);
	}
	curlwp_bindx(bound);
	solock(so);
	return error;
bad:
	m_freem(m);
	return error;
}

static int
pk_poll(struct socket *so, int events)
{
	struct linux_packet *pk = so->so_pcb;
	int revents = 0;
	bool ring;

	solock(so);
	mutex_spin_enter(&pk->pk_lock);
	ring = pk->pk_ring != NULL;
	if (ring && pk_ring_readable(pk->pk_ring))
		revents |= events & (POLLIN | POLLRDNORM);
	mutex_spin_exit(&pk->pk_lock);
	if (!ring) {
		sounlock(so);
		return sopoll(so, events);
	}

	if (soreadable(so))
		revents |= events & (POLLIN | POLLRDNORM);
	revents |= events & (POLLOUT | POLLWRNORM);
	if (so->so_error != 0)
		revents |= POLLERR;
	if (revents == 0) {
		selrecord(curlwp, &so->so_rcv.sb_sel);
		so->so_rcv.sb_flags |= SB_NOTIFY;
	}
	sounlock(so);
	return revents;
}

static void
filt_pkdetach(struct knote *kn)
{
	struct socket *so = ((file_t *)kn->kn_obj)->f_socket;
	struct sockbuf *sb = kn->kn_filter == EVFILT_READ ?
	    &so->so_rcv : &so->so_snd;

	solock(so);
	if (selremove_knote(&sb->sb_sel, kn))
		sb->sb_flags &= ~SB_KNOTE;
	sounlock(so);
}

static int
filt_pkread(struct knote *kn, long hint)
{
	struct socket *so = ((file_t *)kn->kn_obj)->f_socket;
	struct linux_packet *pk;
	int rv;

	if (hint != NOTE_SUBMIT)
		solock(so);
	pk = so->so_pcb;
	kn->kn_data = so->so_rcv.sb_cc;
	rv = soreadable(so);
	if (pk != NULL) {
		mutex_spin_enter(&pk->pk_lock);
		if (pk->pk_ring != NULL && pk_ring_readable(pk->pk_ring)) {
			kn->kn_data = 1;
			rv = 1;
		}
		mutex_spin_exit(&pk->pk_lock);
	}
	if (hint != NOTE_SUBMIT)
		sounlock(so);
	return rv;
}

static int
filt_pkwrite(struct knote *kn, long hint)
{
	struct socket *so = ((file_t *)kn->kn_obj)->f_socket;

	kn->kn_data = so->so_snd.sb_hiwat;
	return 1;
}

static const struct filterops pkread_filtops = {
	.f_flags = FILTEROP_ISFD | FILTEROP_MPSAFE,
	.f_attach = NULL,
	.f_detach = filt_pkdetach,
	.f_event = filt_pkread,
};

static const struct filterops pkwrite_filtops = {
	.f_flags = FILTEROP_ISFD | FILTEROP_MPSAFE,
	.f_attach = NULL,
	.f_detach = filt_pkdetach,
	.f_event = filt_pkwrite,
};

static int
pk_kqfilter(struct socket *so, struct knote *kn)
{
	struct sockbuf *sb;

	switch (kn->kn_filter) {
	case EVFILT_READ:
		kn->kn_fop = &pkread_filtops;
		sb = &so->so_rcv;
		break;
	case EVFILT_WRITE:
		kn->kn_fop = &pkwrite_filtops;
		sb = &so->so_snd;
		break;
	default:
		return EINVAL;
	}
	solock(so);
	selrecord_knote(&sb->sb_sel, kn);
	sb->sb_flags |= SB_KNOTE;
	sounlock(so);
	return 0;
}

static int
pk_disconnect(struct socket *so)
{

	/* On close(2): nothing is waited for. */
	soisdisconnected(so);
	return 0;
}

static int
pk_accept(struct socket *so, struct sockaddr *nam)
{

	return EOPNOTSUPP;
}

static int
pk_connect(struct socket *so, struct sockaddr *nam, struct lwp *l)
{

	/*
	 * soconnect() disconnects a datagram socket before it asks the
	 * protocol: put the socket back as it was.
	 */
	so->so_state &= ~(SS_CANTSENDMORE | SS_CANTRCVMORE |
	    SS_ISDISCONNECTED);
	soisconnected(so);
	return EOPNOTSUPP;
}

static int
pk_connect2(struct socket *so, struct socket *so2)
{

	return EOPNOTSUPP;
}

static int
pk_listen(struct socket *so, struct lwp *l)
{

	return EOPNOTSUPP;
}

static int
pk_shutdown(struct socket *so)
{

	return EOPNOTSUPP;
}

static int
pk_abort(struct socket *so)
{

	return 0;
}

static int
pk_ioctl(struct socket *so, u_long cmd, void *nam, struct ifnet *ifp)
{

	return EOPNOTSUPP;
}

static int
pk_stat(struct socket *so, struct stat *ub)
{

	return 0;
}

static int
pk_peeraddr(struct socket *so, struct sockaddr *nam)
{

	return EOPNOTSUPP;
}

static int
pk_rcvd(struct socket *so, int flags, struct lwp *l)
{

	return EOPNOTSUPP;
}

static int
pk_recvoob(struct socket *so, struct mbuf *m, int flags)
{

	return EOPNOTSUPP;
}

static int
pk_sendoob(struct socket *so, struct mbuf *m, struct mbuf *control)
{

	m_freem(m);
	m_freem(control);
	return EOPNOTSUPP;
}

static int
pk_purgeif(struct socket *so, struct ifnet *ifp)
{

	return EOPNOTSUPP;
}

static const struct pr_usrreqs pk_usrreqs = {
	.pr_attach	= pk_attach,
	.pr_detach	= pk_detach,
	.pr_accept	= pk_accept,
	.pr_bind	= pk_pr_bind,
	.pr_listen	= pk_listen,
	.pr_connect	= pk_connect,
	.pr_connect2	= pk_connect2,
	.pr_disconnect	= pk_disconnect,
	.pr_shutdown	= pk_shutdown,
	.pr_abort	= pk_abort,
	.pr_ioctl	= pk_ioctl,
	.pr_stat	= pk_stat,
	.pr_peeraddr	= pk_peeraddr,
	.pr_sockaddr	= pk_sockaddr,
	.pr_rcvd	= pk_rcvd,
	.pr_recvoob	= pk_recvoob,
	.pr_send	= pk_send,
	.pr_sendoob	= pk_sendoob,
	.pr_purgeif	= pk_purgeif,
	.pr_mmap	= pk_mmap,
	.pr_poll	= pk_poll,
	.pr_kqfilter	= pk_kqfilter,
};

#define	PK_PROTOSW(type)						\
	{								\
		.prc_protosw = {					\
			.pr_type = (type),				\
			.pr_domain = &packet_domain,			\
			.pr_flags = PR_ATOMIC | PR_ADDR | PR_COUNTED,	\
			.pr_usrreqs = &pk_usrreqs,			\
		},							\
	}

static struct protosw_counted pk_protosw[] = {
	PK_PROTOSW(SOCK_RAW),
	PK_PROTOSW(SOCK_DGRAM),
};

bool
linux_packet_so_p(const struct socket *so)
{

	return so->so_proto->pr_domain == &packet_domain;
}

bool
linux_packet_fd_p(int fd)
{
	struct socket *so;

	if (pk_getsock(fd, &so) != 0)
		return false;
	fd_putfile(fd);
	return true;
}

int
linux_packet_socket(struct lwp *l, int type, int protocol, register_t *retval)
{
	const int base = type & ~SOCK_FLAGS_MASK;
	const struct protosw *prp;
	file_t *fp;
	int error, fd;

	if (base != SOCK_RAW && base != SOCK_DGRAM)
		return ESOCKTNOSUPPORT;
	prp = &pk_protosw[base == SOCK_RAW ? 0 : 1].prc_protosw;

	/* The privilege of raw capture. */
	error = kauth_authorize_network(l->l_cred, KAUTH_NETWORK_SOCKET,
	    KAUTH_REQ_NETWORK_SOCKET_RAWSOCK, KAUTH_ARG(AF_LINUX_PACKET),
	    KAUTH_ARG(base), KAUTH_ARG(protocol));
	if (error != 0)
		return error;

	error = fsocreate_proto(AF_LINUX_PACKET, prp, NULL, type, protocol,
	    &fd, &fp);
	if (error != 0)
		return error;
	fd_affix(l->l_proc, fp, fd);
	*retval = fd;
	return 0;
}

/* ------------------------------------------------------------------------ */
/* Interfaces that go down or away. */

static void
pk_if_down(const struct ifnet *ifp)
{
	struct linux_packet *pk;

	/* The interface's lock may be held: only pk_spin may be taken. */
	mutex_spin_enter(&pk_spin);
	LIST_FOREACH(pk, &pk_sockets, pk_entry) {
		if (atomic_load_relaxed(&pk->pk_ifindex) == ifp->if_index &&
		    atomic_load_relaxed(&pk->pk_protocol) != 0) {
			pk->pk_downed = true;
			pk_enqueue_locked(pk);
		}
	}
	mutex_spin_exit(&pk_spin);
}

static void
pk_if_detach(const struct ifnet *ifp)
{
	struct linux_packet *pk;
	struct pk_mreq *pm, *next;

	mutex_enter(&pk_cfg_lock);
	LIST_FOREACH(pk, &pk_sockets, pk_entry) {
		for (pm = LIST_FIRST(&pk->pk_mreqs); pm != NULL; pm = next) {
			next = LIST_NEXT(pm, pm_entry);
			if (pm->pm_ifindex == ifp->if_index)
				pk_mreq_drop(pk, pm, false);
		}
		if (pk->pk_ifindex != ifp->if_index)
			continue;
		bpf_client_unbind(pk->pk_client);
		mutex_spin_enter(&pk->pk_lock);
		pk->pk_ifindex = -1;
		mutex_spin_exit(&pk->pk_lock);
	}
	mutex_exit(&pk_cfg_lock);
}

static void
pk_ifhook(void *arg, u_long cmd, void *arg2)
{
	const struct ifnet *ifp = arg2;

	switch (cmd) {
	case PFIL_IFNET_DOWN:
		pk_if_down(ifp);
		break;
	case PFIL_IFNET_DETACH:
		pk_if_detach(ifp);
		break;
	}
}

/* ------------------------------------------------------------------------ */
/* For the module. */

int
linux_packet_init(void)
{
	int error;

	mutex_init(&pk_cfg_lock, MUTEX_DEFAULT, IPL_NONE);
	mutex_init(&pk_spin, MUTEX_DEFAULT, IPL_NET);
	pk_sih = softint_establish(SOFTINT_NET | SOFTINT_MPSAFE, pk_softint,
	    NULL);
	pk_bpfctx = bpf_create();
	bpf_set_cop(pk_bpfctx, pk_copfuncs, __arraycount(pk_copfuncs));
	/* Without it bindings would outlive their interfaces. */
	error = pfil_add_ihook(pk_ifhook, NULL, PFIL_IFNET, if_pfil);
	if (error != 0) {
		softint_disestablish(pk_sih);
		bpf_destroy(pk_bpfctx);
		mutex_destroy(&pk_spin);
		mutex_destroy(&pk_cfg_lock);
	}
	return error;
}

int
linux_packet_fini(void)
{
	size_t i;

	for (i = 0; i < __arraycount(pk_protosw); i++) {
		if (atomic_load_acquire(&pk_protosw[i].prc_nsockets) != 0)
			return EBUSY;
	}
	(void)pfil_remove_ihook(pk_ifhook, NULL, PFIL_IFNET, if_pfil);
	softint_disestablish(pk_sih);
	bpf_destroy(pk_bpfctx);
	KASSERT(LIST_EMPTY(&pk_sockets));
	KASSERT(TAILQ_EMPTY(&pk_pending));
	KASSERT(pk_ring_bytes == 0);
	mutex_destroy(&pk_spin);
	mutex_destroy(&pk_cfg_lock);
	return 0;
}
