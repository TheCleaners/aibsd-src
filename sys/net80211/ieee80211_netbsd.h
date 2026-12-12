/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2003-2008 Sam Leffler, Errno Consulting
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
 * The operating-system layer of the 802.11 stack: what FreeBSD's
 * ieee80211_freebsd.h provides there, NetBSD's kernel provides here.
 * Drivers see this header through <net80211/ieee80211_var.h>, so it uses
 * NetBSD interfaces only; the FreeBSD kernel interfaces the stack's own
 * files call are in compat/ieee80211_compat.h, which only those files
 * include.
 *
 * Context: the stack runs in thread or soft interrupt context, never in
 * a hard interrupt handler (as on FreeBSD, where drivers call it from
 * interrupt threads).  Its locks are adaptive mutexes at IPL_SOFTNET.
 */

#ifndef _NET80211_IEEE80211_NETBSD_H_
#define _NET80211_IEEE80211_NETBSD_H_

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/callout.h>
#include <sys/condvar.h>
#include <sys/cdefs.h>
#include <sys/mbuf.h>
#include <sys/mutex.h>
#include <sys/percpu.h>
#include <sys/queue.h>
#include <sys/recmutex.h>

#include <net/if.h>

struct ieee80211com;
struct ieee80211vap;
struct ieee80211_node;
struct ifqueue;

/* FreeBSD's name for a network interface handle. */
typedef struct ifnet *if_t;

/*
 * FreeBSD's headers use caddr_t, which NetBSD's kernel leaves out.  It
 * is void * here, so that ieee80211_ioctl() has if_ioctl's type.
 */
#ifndef caddr_t
#define	caddr_t		void *
#endif

/*
 * Privilege checks for ioctls (kauth(9)).
 */
int ieee80211_priv_check_vap_getkey(u_long, struct ieee80211vap *,
    struct ifnet *);
int ieee80211_priv_check_vap_manage(u_long, struct ieee80211vap *,
    struct ifnet *);
int ieee80211_priv_check_vap_setmac(u_long, struct ieee80211vap *,
    struct ifnet *);
int ieee80211_priv_check_create_vap(u_long, struct ieee80211vap *,
    struct ifnet *);

/*
 * Deferred work is taskqueue(9): struct task, struct timeout_task.
 */
#include <sys/taskqueue.h>

/*
 * Statistics counters: FreeBSD's counter(9), on percpu(9).
 */
typedef percpu_t *counter_u64_t;

counter_u64_t	counter_u64_alloc(int);
void		counter_u64_free(counter_u64_t);
void		counter_u64_add(counter_u64_t, int64_t);
uint64_t	counter_u64_fetch(counter_u64_t);
void		counter_u64_zero(counter_u64_t);

/*
 * Packet queues: FreeBSD's mbufq.
 */
struct mbufq {
	struct mbuf		*mq_head;	/* linked by m_nextpkt */
	struct mbuf		*mq_tail;
	int			mq_len;
	int			mq_maxlen;
};

void		mbufq_init(struct mbufq *, int);
struct mbuf	*mbufq_flush(struct mbufq *);
void		mbufq_drain(struct mbufq *);
struct mbuf	*mbufq_first(const struct mbufq *);
struct mbuf	*mbufq_last(const struct mbufq *);
bool		mbufq_full(const struct mbufq *);
int		mbufq_len(const struct mbufq *);
bool		mbufq_empty(const struct mbufq *);
int		mbufq_enqueue(struct mbufq *, struct mbuf *);
struct mbuf	*mbufq_dequeue(struct mbufq *);
void		mbufq_prepend(struct mbufq *, struct mbuf *);
void		mbufq_concat(struct mbufq *, struct mbufq *);

/*
 * Common state locking definitions.
 */
typedef struct ieee80211_rlock {
	recmutex_t	rl_rm;
	const char	*rl_func;	/* where it was entered first */
	int		rl_line;
} ieee80211_rlock_t;

enum { IEEE80211_RLOCK_COM, IEEE80211_RLOCK_NODE };

void	ieee80211_rlock_recursed(const struct ieee80211_rlock *, int,
	    const char *, int);
void	ieee80211_rlock_print(void);

static __inline void
ieee80211_rlock_enter(struct ieee80211_rlock *rl, int kind, const char *func,
    int line)
{

	recmutex_enter(&rl->rl_rm);
#ifdef DIAGNOSTIC
	if (__predict_false(recmutex_recursed(&rl->rl_rm))) {
		ieee80211_rlock_recursed(rl, kind, func, line);
		return;
	}
#endif
	rl->rl_func = func;
	rl->rl_line = line;
}

typedef ieee80211_rlock_t ieee80211_com_lock_t;
#define	IEEE80211_LOCK_INIT(_ic, _name) \
	recmutex_init(IEEE80211_LOCK_OBJ(_ic), IPL_SOFTNET)
#define	IEEE80211_LOCK_OBJ(_ic)		(&(_ic)->ic_comlock.rl_rm)
/*
 * Callouts were tied to the lock (software beacon miss, DFS) and
 * stopped under it without a callout_halt(); callout_lock_barrier()
 * waits for the soft interrupts that still have the lock to take.
 */
#define	IEEE80211_LOCK_DESTROY(_ic) do {				\
	callout_lock_barrier(IEEE80211_LOCK_OBJ(_ic));			\
	recmutex_destroy(IEEE80211_LOCK_OBJ(_ic));			\
} while (0)
#define	IEEE80211_LOCK(_ic)						\
	ieee80211_rlock_enter(&(_ic)->ic_comlock, IEEE80211_RLOCK_COM,	\
	    __func__, __LINE__)
#define	IEEE80211_UNLOCK(_ic)		recmutex_exit(IEEE80211_LOCK_OBJ(_ic))
#define	IEEE80211_LOCK_ASSERT(_ic) \
	KASSERT(recmutex_owned(IEEE80211_LOCK_OBJ(_ic)))
#define	IEEE80211_UNLOCK_ASSERT(_ic) \
	KASSERT(!recmutex_owned(IEEE80211_LOCK_OBJ(_ic)))
#define	IEEE80211_IS_LOCKED(_ic) \
	recmutex_owned(IEEE80211_LOCK_OBJ(_ic))

/*
 * Transmit lock: serialises sequence number allocation and transmit
 * through the driver, unless the hardware assigns sequence numbers.
 */
typedef kmutex_t ieee80211_tx_lock_t;
#define	IEEE80211_TX_LOCK_INIT(_ic, _name) \
	mutex_init(&(_ic)->ic_txlock, MUTEX_DEFAULT, IPL_SOFTNET)
#define	IEEE80211_TX_LOCK_OBJ(_ic)	(&(_ic)->ic_txlock)
#define	IEEE80211_TX_LOCK_DESTROY(_ic)	mutex_destroy(IEEE80211_TX_LOCK_OBJ(_ic))
#define	IEEE80211_TX_LOCK(_ic) do {					\
	if (!IEEE80211_CONF_SEQNO_OFFLOAD(_ic))				\
		mutex_enter(IEEE80211_TX_LOCK_OBJ(_ic));		\
} while (0)
#define	IEEE80211_TX_UNLOCK(_ic) do {					\
	if (!IEEE80211_CONF_SEQNO_OFFLOAD(_ic))				\
		mutex_exit(IEEE80211_TX_LOCK_OBJ(_ic));			\
} while (0)
#define	IEEE80211_TX_LOCK_ASSERT(_ic) do {				\
	if (!IEEE80211_CONF_SEQNO_OFFLOAD(_ic))				\
		KASSERT(mutex_owned(IEEE80211_TX_LOCK_OBJ(_ic)));	\
} while (0)
#define	IEEE80211_TX_UNLOCK_ASSERT(_ic) do {				\
	if (!IEEE80211_CONF_SEQNO_OFFLOAD(_ic))				\
		KASSERT(!mutex_owned(IEEE80211_TX_LOCK_OBJ(_ic)));	\
} while (0)

/*
 * Stageq / ni_tx_superg lock
 */
typedef kmutex_t ieee80211_ff_lock_t;
#define	IEEE80211_FF_LOCK_INIT(_ic, _name) \
	mutex_init(&(_ic)->ic_fflock, MUTEX_DEFAULT, IPL_SOFTNET)
#define	IEEE80211_FF_LOCK_OBJ(_ic)	(&(_ic)->ic_fflock)
#define	IEEE80211_FF_LOCK_DESTROY(_ic)	mutex_destroy(IEEE80211_FF_LOCK_OBJ(_ic))
#define	IEEE80211_FF_LOCK(_ic)		mutex_enter(IEEE80211_FF_LOCK_OBJ(_ic))
#define	IEEE80211_FF_UNLOCK(_ic)	mutex_exit(IEEE80211_FF_LOCK_OBJ(_ic))
#define	IEEE80211_FF_LOCK_ASSERT(_ic) \
	KASSERT(mutex_owned(IEEE80211_FF_LOCK_OBJ(_ic)))

/*
 * Node locking definitions.
 */
typedef ieee80211_rlock_t ieee80211_node_lock_t;
#define	IEEE80211_NODE_LOCK_INIT(_nt, _name) \
	recmutex_init(IEEE80211_NODE_LOCK_OBJ(_nt), IPL_SOFTNET)
#define	IEEE80211_NODE_LOCK_OBJ(_nt)	(&(_nt)->nt_nodelock.rl_rm)
#define	IEEE80211_NODE_LOCK_DESTROY(_nt) \
	recmutex_destroy(IEEE80211_NODE_LOCK_OBJ(_nt))
#define	IEEE80211_NODE_LOCK(_nt)					\
	ieee80211_rlock_enter(&(_nt)->nt_nodelock,			\
	    IEEE80211_RLOCK_NODE, __func__, __LINE__)
#define	IEEE80211_NODE_IS_LOCKED(_nt) \
	recmutex_owned(IEEE80211_NODE_LOCK_OBJ(_nt))
#define	IEEE80211_NODE_UNLOCK(_nt) \
	recmutex_exit(IEEE80211_NODE_LOCK_OBJ(_nt))
#define	IEEE80211_NODE_LOCK_ASSERT(_nt) \
	KASSERT(recmutex_owned(IEEE80211_NODE_LOCK_OBJ(_nt)))

/*
 * Power-save queue definitions.
 */
typedef kmutex_t ieee80211_psq_lock_t;
#define	IEEE80211_PSQ_INIT(_psq, _name) \
	mutex_init(&(_psq)->psq_lock, MUTEX_DEFAULT, IPL_SOFTNET)
#define	IEEE80211_PSQ_DESTROY(_psq)	mutex_destroy(&(_psq)->psq_lock)
#define	IEEE80211_PSQ_LOCK(_psq)	mutex_enter(&(_psq)->psq_lock)
#define	IEEE80211_PSQ_UNLOCK(_psq)	mutex_exit(&(_psq)->psq_lock)

#ifndef IF_PREPEND_LIST
#define	_IF_PREPEND_LIST(ifq, mhead, mtail, mcount) do {		\
	(mtail)->m_nextpkt = (ifq)->ifq_head;				\
	if ((ifq)->ifq_tail == NULL)					\
		(ifq)->ifq_tail = (mtail);				\
	(ifq)->ifq_head = (mhead);					\
	(ifq)->ifq_len += (mcount);					\
} while (0)
#define	IF_PREPEND_LIST(ifq, mhead, mtail, mcount) do {			\
	IFQ_LOCK(ifq);							\
	_IF_PREPEND_LIST(ifq, mhead, mtail, mcount);			\
	IFQ_UNLOCK(ifq);						\
} while (0)
#endif /* IF_PREPEND_LIST */

/*
 * Age queue definitions.
 */
typedef kmutex_t ieee80211_ageq_lock_t;
#define	IEEE80211_AGEQ_INIT(_aq, _name) \
	mutex_init(&(_aq)->aq_lock, MUTEX_DEFAULT, IPL_SOFTNET)
#define	IEEE80211_AGEQ_DESTROY(_aq)	mutex_destroy(&(_aq)->aq_lock)
#define	IEEE80211_AGEQ_LOCK(_aq)	mutex_enter(&(_aq)->aq_lock)
#define	IEEE80211_AGEQ_UNLOCK(_aq)	mutex_exit(&(_aq)->aq_lock)

/*
 * 802.1x MAC ACL database locking definitions.
 */
typedef kmutex_t acl_lock_t;
#define	ACL_LOCK_INIT(_as, _name) \
	mutex_init(&(_as)->as_lock, MUTEX_DEFAULT, IPL_SOFTNET)
#define	ACL_LOCK_DESTROY(_as)		mutex_destroy(&(_as)->as_lock)
#define	ACL_LOCK(_as)			mutex_enter(&(_as)->as_lock)
#define	ACL_UNLOCK(_as)			mutex_exit(&(_as)->as_lock)
#define	ACL_LOCK_ASSERT(_as)		KASSERT(mutex_owned(&(_as)->as_lock))

/*
 * Scan table definitions.
 */
typedef kmutex_t ieee80211_scan_table_lock_t;
#define	IEEE80211_SCAN_TABLE_LOCK_INIT(_st, _name) \
	mutex_init(&(_st)->st_lock, MUTEX_DEFAULT, IPL_SOFTNET)
#define	IEEE80211_SCAN_TABLE_LOCK_DESTROY(_st)	mutex_destroy(&(_st)->st_lock)
#define	IEEE80211_SCAN_TABLE_LOCK(_st)		mutex_enter(&(_st)->st_lock)
#define	IEEE80211_SCAN_TABLE_UNLOCK(_st)	mutex_exit(&(_st)->st_lock)

typedef kmutex_t ieee80211_scan_iter_lock_t;
#define	IEEE80211_SCAN_ITER_LOCK_INIT(_st, _name) \
	mutex_init(&(_st)->st_scanlock, MUTEX_DEFAULT, IPL_SOFTNET)
#define	IEEE80211_SCAN_ITER_LOCK_DESTROY(_st)	mutex_destroy(&(_st)->st_scanlock)
#define	IEEE80211_SCAN_ITER_LOCK(_st)		mutex_enter(&(_st)->st_scanlock)
#define	IEEE80211_SCAN_ITER_UNLOCK(_st)		mutex_exit(&(_st)->st_scanlock)

/*
 * Mesh node/routing definitions.
 */
typedef kmutex_t ieee80211_rte_lock_t;
#define	MESH_RT_ENTRY_LOCK_INIT(_rt, _name) \
	mutex_init(&(_rt)->rt_lock, MUTEX_DEFAULT, IPL_SOFTNET)
#define	MESH_RT_ENTRY_LOCK_DESTROY(_rt)	mutex_destroy(&(_rt)->rt_lock)
#define	MESH_RT_ENTRY_LOCK(rt)		mutex_enter(&(rt)->rt_lock)
#define	MESH_RT_ENTRY_LOCK_ASSERT(rt)	KASSERT(mutex_owned(&(rt)->rt_lock))
#define	MESH_RT_ENTRY_UNLOCK(rt)	mutex_exit(&(rt)->rt_lock)

typedef kmutex_t ieee80211_rt_lock_t;
#define	MESH_RT_LOCK(ms)		mutex_enter(&(ms)->ms_rt_lock)
#define	MESH_RT_LOCK_ASSERT(ms)		KASSERT(mutex_owned(&(ms)->ms_rt_lock))
#define	MESH_RT_UNLOCK(ms)		mutex_exit(&(ms)->ms_rt_lock)
#define	MESH_RT_LOCK_INIT(ms, name) \
	mutex_init(&(ms)->ms_rt_lock, MUTEX_DEFAULT, IPL_SOFTNET)
#define	MESH_RT_LOCK_DESTROY(ms)	mutex_destroy(&(ms)->ms_rt_lock)

/*
 * Node reference counting definitions.
 *
 * ieee80211_node_initref	initialize the reference count to 1
 * ieee80211_node_incref	add a reference
 * ieee80211_node_decref	remove a reference
 * ieee80211_node_dectestref	remove a reference and return 1 if this
 *				is the last reference, otherwise 0
 * ieee80211_node_refcnt	reference count for printing (only)
 */
int	ieee80211_com_vincref(struct ieee80211vap *);
void	ieee80211_com_vdecref(struct ieee80211vap *);
void	ieee80211_com_vdetach(struct ieee80211vap *);

#define	ieee80211_node_initref(_ni) \
	do { ((_ni)->ni_refcnt = 1); } while (0)
#define	ieee80211_node_incref(_ni) \
	atomic_inc_uint(&(_ni)->ni_refcnt)
#define	ieee80211_node_decref(_ni) \
	atomic_dec_uint(&(_ni)->ni_refcnt)
int	ieee80211_node_dectestref(struct ieee80211_node *ni);
#define	ieee80211_node_refcnt(_ni)	(_ni)->ni_refcnt

void	ieee80211_drain_ifq(struct ifqueue *);
void	ieee80211_flush_ifq(struct ifqueue *, struct ieee80211vap *);

void	ieee80211_vap_destroy(struct ieee80211vap *);
const char *	ieee80211_get_vap_ifname(struct ieee80211vap *);

#define	IFNET_IS_UP_RUNNING(_ifp) \
	(((_ifp)->if_flags & (IFF_UP | IFF_RUNNING)) == (IFF_UP | IFF_RUNNING))

#define	msecs_to_ticks(ms)	mstohz(ms)
#define	ticks_to_msecs(t)	hztoms(t)
#define	ticks_to_secs(t)	((t) / hz)

#define	ieee80211_time_after(a,b)	((int)(b) - (int)(a) < 0)
#define	ieee80211_time_before(a,b)	ieee80211_time_after(b,a)
#define	ieee80211_time_after_eq(a,b)	((int)(a) - (int)(b) >= 0)
#define	ieee80211_time_before_eq(a,b)	ieee80211_time_after_eq(b,a)

struct mbuf *ieee80211_getmgtframe(uint8_t **frm, int headroom, int pktlen);

/*
 * 802.11-specific mbuf flags, on the link-layer flags M_LINK0..11.
 * Transmit and receive use some of the same bits.
 */
#define	M_ENCAP		M_LINK0		/* 802.11 encap done */
#define	M_EAPOL		M_LINK2		/* PAE/EAPOL frame */
#define	M_PWR_SAV	M_LINK3		/* bypass PS handling */
#define	M_MORE_DATA	M_LINK4		/* more data frames to follow */
#define	M_FF		M_LINK5		/* fast frame / A-MSDU */
#define	M_TXCB		M_LINK6		/* do tx complete callback */
#define	M_AMPDU_MPDU	M_LINK7		/* ok for A-MPDU aggregation */
#define	M_FRAG		M_LINK8		/* frame fragmentation */
#define	M_FIRSTFRAG	M_LINK9		/* first frame fragment */
#define	M_LASTFRAG	M_LINK10	/* last frame fragment */

#define	M_80211_TX \
	(M_ENCAP|M_EAPOL|M_PWR_SAV|M_MORE_DATA|M_FF|M_TXCB| \
	 M_AMPDU_MPDU|M_FRAG|M_FIRSTFRAG|M_LASTFRAG)

/* rx path usage */
#define	M_AMPDU		M_LINK0		/* A-MPDU subframe */
#define	M_WEP		M_LINK1		/* WEP done by hardware */
#define	M_80211_RX	(M_AMPDU|M_WEP|M_AMPDU_MPDU)

#define	IEEE80211_MBUF_TX_FLAG_BITS \
	M_FLAG_BITS \
	"\15M_ENCAP\17M_EAPOL\20M_PWR_SAV\21M_MORE_DATA\22M_FF\23M_TXCB" \
	"\24M_AMPDU_MPDU\25M_FRAG\26M_FIRSTFRAG\27M_LASTFRAG"

#define	IEEE80211_MBUF_RX_FLAG_BITS \
	M_FLAG_BITS \
	"\15M_AMPDU\16M_WEP\24M_AMPDU_MPDU"

/*
 * Store WME access control bits in the vlan tag.
 * This is safe since it's done after the packet is classified
 * (where we use any previous tag) and because it's passed
 * directly in to the driver and there's no chance someone
 * else will clobber them on us.
 */
#define	M_WME_SETAC(m, ac) \
	((m)->m_pkthdr.ether_vtag = (ac))
#define	M_WME_GETAC(m)	((m)->m_pkthdr.ether_vtag)

/*
 * Mbufs on the power save queue are tagged with an age and
 * timed out.  We reuse the hardware checksum field in the
 * mbuf packet header to store this data.
 */
#define	M_AGE_SET(m,v)		(m->m_pkthdr.csum_data = v)
#define	M_AGE_GET(m)		(m->m_pkthdr.csum_data)
#define	M_AGE_SUB(m,adj)	(m->m_pkthdr.csum_data -= adj)

/*
 * Store the sequence number.
 */
#define	M_SEQNO_SET(m, seqno) \
	((m)->m_pkthdr.segsz = ((seqno) % IEEE80211_SEQ_RANGE))
#define	M_SEQNO_GET(m)	(((m)->m_pkthdr.segsz) % IEEE80211_SEQ_RANGE)

#define	MTAG_ABI_NET80211	1132948340	/* net80211 ABI */

struct ieee80211_cb {
	void	(*func)(struct ieee80211_node *, void *, int status);
	void	*arg;
};
#define	NET80211_TAG_CALLBACK	0	/* xmit complete callback */
int	ieee80211_add_callback(struct mbuf *m,
		void (*func)(struct ieee80211_node *, void *, int), void *arg);
void	ieee80211_process_callback(struct ieee80211_node *, struct mbuf *, int);

#define	NET80211_TAG_XMIT_PARAMS	1
/* See below; this is after the bpf_params definition */

#define	NET80211_TAG_RECV_PARAMS	2

#define	NET80211_TAG_TOA_PARAMS		3

int	ieee80211_parent_xmitpkt(struct ieee80211com *, struct mbuf *);
int	ieee80211_vap_xmitpkt(struct ieee80211vap *, struct mbuf *);

void	net80211_get_random_bytes(void *, size_t);

void	ieee80211_sysctl_attach(struct ieee80211com *);
void	ieee80211_sysctl_detach(struct ieee80211com *);
void	ieee80211_sysctl_vattach(struct ieee80211vap *);
void	ieee80211_sysctl_vdetach(struct ieee80211vap *);

/* FreeBSD sysctl trees hang off these; see compat/ieee80211_compat.h. */
struct sysctl_ctx_list;
struct sysctl_oid;

void	ieee80211_load_module(const char *);

/*
 * Pluggable parts of the stack (ciphers, authenticators, ACL policies,
 * scanners, rate control algorithms) register themselves when the stack
 * starts: each of these macros puts a registration function in the
 * ieee80211_modules link set.  FreeBSD builds them as loadable modules;
 * here they are part of the stack.
 */
struct ieee80211_module {
	const char	*im_name;
	void		(*im_event)(int);	/* MOD_LOAD or MOD_UNLOAD */
};
#define	_IEEE80211_MODULE_ADD(_sym, _name, _event)			\
static const struct ieee80211_module _sym = {				\
	.im_name = (_name),						\
	.im_event = (_event),						\
};									\
__link_set_add_rodata(ieee80211_modules, _sym)

#define	_IEEE80211_POLICY_MODULE(policy, name, version)			\
/* FreeBSD's module event reads the reference count, nrefs. */		\
static const int *const ieee80211_module_##policy##_##name##_refs	\
    __unused = &nrefs

#define	IEEE80211_CRYPTO_MODULE_ADD(name)				\
static void								\
name##_modevent(int type)						\
{									\
	if (type == MODULE_CMD_INIT)					\
		ieee80211_crypto_register(&name);			\
	else								\
		ieee80211_crypto_unregister(&name);			\
}									\
_IEEE80211_MODULE_ADD(name##_module, "wlan_" #name, name##_modevent)

#define	IEEE80211_CRYPTO_MODULE(name, version)				\
	_IEEE80211_POLICY_MODULE(crypto, name, version);		\
	IEEE80211_CRYPTO_MODULE_ADD(name)

#define	IEEE80211_SCANNER_MODULE(name, version)				\
	_IEEE80211_POLICY_MODULE(scanner, name, version)

#define	IEEE80211_SCANNER_ALG(name, alg, v)				\
static void								\
name##_modevent(int type)						\
{									\
	if (type == MODULE_CMD_INIT)					\
		ieee80211_scanner_register(alg, &v);			\
	else								\
		ieee80211_scanner_unregister(alg, &v);			\
}									\
_IEEE80211_MODULE_ADD(name##_module, "wlan_scan_" #name, name##_modevent)

#define	IEEE80211_ACL_MODULE(name, alg, version)			\
_IEEE80211_POLICY_MODULE(acl, name, version);				\
static void								\
alg##_modevent(int type)						\
{									\
	if (type == MODULE_CMD_INIT)					\
		ieee80211_aclator_register(&alg);			\
	else								\
		ieee80211_aclator_unregister(&alg);			\
}									\
_IEEE80211_MODULE_ADD(alg##_module, "wlan_" #name, alg##_modevent)

#define	IEEE80211_AUTH_MODULE(name, version)				\
	_IEEE80211_POLICY_MODULE(auth, name, version)

#define	IEEE80211_AUTH_ALG(name, alg, v)				\
static void								\
name##_modevent(int type)						\
{									\
	if (type == MODULE_CMD_INIT)					\
		ieee80211_authenticator_register(alg, &v);		\
	else								\
		ieee80211_authenticator_unregister(alg);		\
}									\
_IEEE80211_MODULE_ADD(name##_module, "wlan_auth_" #name, name##_modevent)

#define	IEEE80211_RATECTL_MODULE(alg, version)				\
	_IEEE80211_POLICY_MODULE(ratectl, alg, version)

#define	IEEE80211_RATECTL_ALG(name, alg, v)				\
static void								\
alg##_modevent(int type)						\
{									\
	if (type == MODULE_CMD_INIT)					\
		ieee80211_ratectl_register(alg, &v);			\
	else								\
		ieee80211_ratectl_unregister(alg);			\
}									\
_IEEE80211_MODULE_ADD(alg##_module, "wlan_ratectl_" #name, alg##_modevent)

/*
 * Structure prototype for the ioctl handlers that extend the
 * get/set request ioctls; each sits in a link set.
 */
struct ieee80211req;
typedef int ieee80211_ioctl_getfunc(struct ieee80211vap *,
    struct ieee80211req *);
#define	IEEE80211_IOCTL_GET(_name, _get)				\
static ieee80211_ioctl_getfunc * const ieee80211_ioctl_get_##_name =	\
    (_get);								\
__link_set_add_rodata(ieee80211_ioctl_getset, ieee80211_ioctl_get_##_name)

typedef int ieee80211_ioctl_setfunc(struct ieee80211vap *,
    struct ieee80211req *);
#define	IEEE80211_IOCTL_SET(_name, _set)				\
static ieee80211_ioctl_setfunc * const ieee80211_ioctl_set_##_name =	\
    (_set);								\
__link_set_add_rodata(ieee80211_ioctl_setset, ieee80211_ioctl_set_##_name)

/* FreeBSD's debugnet hooks; the network console here is netcons(4). */
#define	DEBUGNET80211_DEFINE(driver)
#define	DEBUGNET80211_SET(ic, driver)

void ieee80211_vap_sync_mac_address(struct ieee80211vap *);
void ieee80211_vap_copy_mac_address(struct ieee80211vap *);
void ieee80211_vap_deliver_data(struct ieee80211vap *, struct mbuf *);
/*
 * The sizes of the structures that depend on the stack's options, for
 * code built apart from the kernel to compare with its own.
 */
struct ieee80211_abi {
	size_t	ia_com;
	size_t	ia_vap;
	size_t	ia_node;
};
extern const struct ieee80211_abi ieee80211_abi;

/* The write function of the radiotap tap (bpf_set_write). */
int ieee80211_radiotap_write(struct ifnet *, struct mbuf *, void *);
bool ieee80211_vap_ifp_check_is_monitor(struct ieee80211vap *);
bool ieee80211_vap_ifp_check_is_simplex(struct ieee80211vap *);
bool ieee80211_vap_ifp_check_is_running(struct ieee80211vap *);
void ieee80211_vap_ifp_set_running_state(struct ieee80211vap *, bool);
const uint8_t * ieee80211_vap_get_broadcast_address(struct ieee80211vap *);

void	net80211_printf(const char *fmt, ...) __printflike(1, 2);
void	net80211_vap_printf(const struct ieee80211vap *, const char *fmt, ...)
	    __printflike(2, 3);
void	net80211_ic_printf(const struct ieee80211com *, const char *fmt, ...)
	    __printflike(2, 3);

/*
 * Attach the stack; called once before the first device attaches.
 */
void	ieee80211_init0(void);

#endif /* _KERNEL */

/* XXX this stuff belongs elsewhere */
/*
 * Message formats for messages from the net80211 layer to user
 * applications via the routing socket.  These messages are appended
 * to an if_announcemsghdr structure.
 */
struct ieee80211_join_event {
	uint8_t		iev_addr[6];
};

struct ieee80211_leave_event {
	uint8_t		iev_addr[6];
};

struct ieee80211_replay_event {
	uint8_t		iev_src[6];	/* src MAC */
	uint8_t		iev_dst[6];	/* dst MAC */
	uint8_t		iev_cipher;	/* cipher type */
	uint8_t		iev_keyix;	/* key id/index */
	uint64_t	iev_keyrsc;	/* RSC from key */
	uint64_t	iev_rsc;	/* RSC from frame */
};

struct ieee80211_michael_event {
	uint8_t		iev_src[6];	/* src MAC */
	uint8_t		iev_dst[6];	/* dst MAC */
	uint8_t		iev_cipher;	/* cipher type */
	uint8_t		iev_keyix;	/* key id/index */
};

struct ieee80211_wds_event {
	uint8_t		iev_addr[6];
};

struct ieee80211_csa_event {
	uint32_t	iev_flags;	/* channel flags */
	uint16_t	iev_freq;	/* setting in Mhz */
	uint8_t		iev_ieee;	/* IEEE channel number */
	uint8_t		iev_mode;	/* CSA mode */
	uint8_t		iev_count;	/* CSA count */
};

struct ieee80211_cac_event {
	uint32_t	iev_flags;	/* channel flags */
	uint16_t	iev_freq;	/* setting in Mhz */
	uint8_t		iev_ieee;	/* IEEE channel number */
	/* XXX timestamp? */
	uint8_t		iev_type;	/* IEEE80211_NOTIFY_CAC_* */
};

struct ieee80211_radar_event {
	uint32_t	iev_flags;	/* channel flags */
	uint16_t	iev_freq;	/* setting in Mhz */
	uint8_t		iev_ieee;	/* IEEE channel number */
	/* XXX timestamp? */
};

struct ieee80211_auth_event {
	uint8_t		iev_addr[6];
};

struct ieee80211_deauth_event {
	uint8_t		iev_addr[6];
};

struct ieee80211_country_event {
	uint8_t		iev_addr[6];
	uint8_t		iev_cc[2];	/* ISO country code */
};

struct ieee80211_radio_event {
	uint8_t		iev_state;	/* 1 on, 0 off */
};

#define	RTM_IEEE80211_ASSOC	100	/* station associate (bss mode) */
#define	RTM_IEEE80211_REASSOC	101	/* station re-associate (bss mode) */
#define	RTM_IEEE80211_DISASSOC	102	/* station disassociate (bss mode) */
#define	RTM_IEEE80211_JOIN	103	/* station join (ap mode) */
#define	RTM_IEEE80211_LEAVE	104	/* station leave (ap mode) */
#define	RTM_IEEE80211_SCAN	105	/* scan complete, results available */
#define	RTM_IEEE80211_REPLAY	106	/* sequence counter replay detected */
#define	RTM_IEEE80211_MICHAEL	107	/* Michael MIC failure detected */
#define	RTM_IEEE80211_REJOIN	108	/* station re-associate (ap mode) */
#define	RTM_IEEE80211_WDS	109	/* WDS discovery (ap mode) */
#define	RTM_IEEE80211_CSA	110	/* Channel Switch Announcement event */
#define	RTM_IEEE80211_RADAR	111	/* radar event */
#define	RTM_IEEE80211_CAC	112	/* Channel Availability Check event */
#define	RTM_IEEE80211_DEAUTH	113	/* station deauthenticate */
#define	RTM_IEEE80211_AUTH	114	/* station authenticate (ap mode) */
#define	RTM_IEEE80211_COUNTRY	115	/* discovered country code (sta mode) */
#define	RTM_IEEE80211_RADIO	116	/* RF kill switch state change */

/*
 * Structure prepended to raw packets sent through the bpf
 * interface when set to DLT_IEEE802_11_RADIO.  This allows
 * user applications to specify pretty much everything in
 * an Atheros tx descriptor.  XXX need to generalize.
 *
 * XXX cannot be more than 14 bytes as it is copied to a sockaddr's
 * XXX sa_data area.
 */
struct ieee80211_bpf_params {
	uint8_t		ibp_vers;	/* version */
#define	IEEE80211_BPF_VERSION	0
	uint8_t		ibp_len;	/* header length in bytes */
	uint8_t		ibp_flags;
#define	IEEE80211_BPF_SHORTPRE	0x01	/* tx with short preamble */
#define	IEEE80211_BPF_NOACK	0x02	/* tx with no ack */
#define	IEEE80211_BPF_CRYPTO	0x04	/* tx with h/w encryption */
#define	IEEE80211_BPF_FCS	0x10	/* frame incldues FCS */
#define	IEEE80211_BPF_DATAPAD	0x20	/* frame includes data padding */
#define	IEEE80211_BPF_RTS	0x40	/* tx with RTS/CTS */
#define	IEEE80211_BPF_CTS	0x80	/* tx with CTS only */
	uint8_t		ibp_pri;	/* WME/WMM AC+tx antenna */
	uint8_t		ibp_try0;	/* series 1 try count */
	uint8_t		ibp_rate0;	/* series 1 IEEE tx rate */
	uint8_t		ibp_power;	/* tx power (device units) */
	uint8_t		ibp_ctsrate;	/* IEEE tx rate for CTS */
	uint8_t		ibp_try1;	/* series 2 try count */
	uint8_t		ibp_rate1;	/* series 2 IEEE tx rate */
	uint8_t		ibp_try2;	/* series 3 try count */
	uint8_t		ibp_rate2;	/* series 3 IEEE tx rate */
	uint8_t		ibp_try3;	/* series 4 try count */
	uint8_t		ibp_rate3;	/* series 4 IEEE tx rate */
};

#ifdef _KERNEL
struct ieee80211_tx_params {
	struct ieee80211_bpf_params params;
};
int	ieee80211_add_xmit_params(struct mbuf *m,
	    const struct ieee80211_bpf_params *);
int	ieee80211_get_xmit_params(struct mbuf *m,
	    struct ieee80211_bpf_params *);

struct ieee80211_rx_params;
struct ieee80211_rx_stats;

int	ieee80211_add_rx_params(struct mbuf *m,
	    const struct ieee80211_rx_stats *rxs);
int	ieee80211_get_rx_params(struct mbuf *m,
	    struct ieee80211_rx_stats *rxs);
const struct ieee80211_rx_stats * ieee80211_get_rx_params_ptr(struct mbuf *m);

struct ieee80211_toa_params {
	int request_id;
};
int	ieee80211_add_toa_params(struct mbuf *m,
	    const struct ieee80211_toa_params *p);
int	ieee80211_get_toa_params(struct mbuf *m,
	    struct ieee80211_toa_params *p);

#define	IEEE80211_F_SURVEY_TIME		0x00000001
#define	IEEE80211_F_SURVEY_TIME_BUSY	0x00000002
#define	IEEE80211_F_SURVEY_NOISE_DBM	0x00000004
#define	IEEE80211_F_SURVEY_TSC		0x00000008
struct ieee80211_channel_survey {
	uint32_t s_flags;
	uint32_t s_time;
	uint32_t s_time_busy;
	int32_t s_noise;
	uint64_t s_tsc;
};

/*
 * Memory allocation: malloc(9).  The malloc type is not used; it is
 * kept so the FreeBSD sources stay as they are.
 */
#include <sys/malloc.h>
#define	IEEE80211_MALLOC	malloc
#define	IEEE80211_FREE		free

/* XXX TODO: get rid of WAITOK, fix all the users of it? */
#define	IEEE80211_M_NOWAIT	M_NOWAIT
#define	IEEE80211_M_WAITOK	M_WAITOK
#define	IEEE80211_M_ZERO	M_ZERO

#endif /* _KERNEL */

#endif /* _NET80211_IEEE80211_NETBSD_H_ */
