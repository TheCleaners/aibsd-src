/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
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
 * FreeBSD kernel interfaces for the 802.11 stack's own files.
 *
 * The stack's sources come from FreeBSD and stay close to it, so a
 * FreeBSD update is a copy rather than a merge.  config(1) puts this
 * header in front of every file of the stack (CPPFLAGS.wlan in
 * files.net80211) and adds compat/ to the include path for the FreeBSD
 * headers NetBSD lacks.  Drivers never see it: what they share with the
 * stack is in ieee80211_netbsd.h.
 *
 * NetBSD headers come first, so that the FreeBSD names defined below
 * do not reach them.
 */

#ifndef _NET80211_COMPAT_IEEE80211_COMPAT_H_
#define _NET80211_COMPAT_IEEE80211_COMPAT_H_

/* also put in front of assembler files, such as a module's trampolines */
#ifndef __ASSEMBLER__

#ifdef _KERNEL_OPT
#include "opt_inet.h"
#include "opt_inet6.h"
#include "opt_wlan.h"
#endif

#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/callout.h>
#include <sys/condvar.h>
#include <sys/cprng.h>
#include <sys/endian.h>
#include <sys/errno.h>
#include <sys/kauth.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/malloc.h>
#include <sys/mbuf.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/queue.h>
#include <sys/recmutex.h>
#include <sys/rwlock.h>
#include <sys/sbuf.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <sys/sysctl.h>
#include <sys/syslog.h>
#include <sys/taskqueue.h>
#include <sys/stdarg.h>
#include <sys/time.h>

#include <net/bpf.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_ether.h>
#include <net/if_llc.h>
#include <net/if_media.h>
#include <net/if_types.h>
#include <net/route.h>

#include <netinet/in.h>
#include <netinet/if_inarp.h>

#include <lib/libkern/libkern.h>

/*
 * FreeBSD's <netinet/if_ether.h> is ARP and Ethernet for the kernel;
 * NetBSD's refuses kernel use.  What the stack needs from it comes
 * from <net/if_ether.h> and <netinet/if_inarp.h>.
 */
#define	_NETINET_IF_ETHER_H_

/*
 * The stack's printf-like functions are not format-checked here (see
 * the %D formatter below); this must precede its headers.
 */
#undef	__printflike
#define	__printflike(a, b)

#include <net80211/ieee80211_netbsd.h>

/*
 * Source markers and assertions.
 */
#define	__FBSDID(s)		struct __hack

/*
 * KASSERT: FreeBSD's takes the message as a parenthesised printf
 * argument list; NetBSD's takes the expression alone.  Both forms are
 * accepted, so NetBSD inline functions keep working.
 */
#define	__IEEE80211_COMPAT_UNPAREN(...)	__VA_ARGS__
#define	__IEEE80211_COMPAT_KASSERTMSG(e, ...)	KASSERTMSG(e, __VA_ARGS__)
#define	__IEEE80211_COMPAT_KASSERT2(e, msg)				\
	__IEEE80211_COMPAT_KASSERTMSG(e, __IEEE80211_COMPAT_UNPAREN msg)
#define	__IEEE80211_COMPAT_KASSERT1(e)	KASSERTMSG(e, "%s", #e)
#define	__IEEE80211_COMPAT_KASSERTSEL(_1, _2, NAME, ...)	NAME
#undef KASSERT
#define	KASSERT(...)							\
	__IEEE80211_COMPAT_KASSERTSEL(__VA_ARGS__,			\
	    __IEEE80211_COMPAT_KASSERT2, __IEEE80211_COMPAT_KASSERT1,	\
	    _unused)(__VA_ARGS__)
#define	MPASS(e)		KASSERTMSG(e, "%s", #e)

#define	ticks			getticks()
#define	nitems(x)		__arraycount(x)
#define	EDOOFUS			EINVAL

/*
 * Mutexes: FreeBSD's struct mtx is a kmutex here, an adaptive mutex at
 * IPL_SOFTNET.  A lock that FreeBSD creates with MTX_RECURSE and that
 * is entered again by its holder is declared as a recmutex_t instead
 * (the com lock and the node table lock in ieee80211_netbsd.h); the
 * mtx_*() calls take either.
 */
#define	mtx			kmutex
#define	MTX_DEF			0
#define	MTX_RECURSE		0x00000004
#define	MA_OWNED		1
#define	MA_NOTOWNED		0

static __inline void
ieee80211_compat_mtx_init(kmutex_t *m, int opts)
{

	KASSERTMSG((opts & MTX_RECURSE) == 0,
	    "a recursive lock is declared as a recmutex_t");
	mutex_init(m, MUTEX_DEFAULT, IPL_SOFTNET);
}

static __inline void
ieee80211_compat_rm_init(recmutex_t *rm, int opts)
{

	recmutex_init(rm, IPL_SOFTNET);
}

static __inline int
ieee80211_compat_mtx_sleep(void *chan, kmutex_t *m, int pri,
    const char *wmesg, int timo)
{

	return mtsleep(chan, pri, wmesg, timo, m);
}

/* Sleep on an address with a recursive mutex, which must be entered once. */
int	ieee80211_compat_rm_sleep(void *, recmutex_t *, int, const char *,
	    int);
extern u_int ieee80211_compat_rm_sleeps;

#define	IEEE80211_COMPAT_LOCKFN(m, kfn, rfn)				\
	_Generic((m), kmutex_t *: kfn, recmutex_t *: rfn)
#define	mtx_init(m, name, type, opts)					\
	IEEE80211_COMPAT_LOCKFN(m, ieee80211_compat_mtx_init,		\
	    ieee80211_compat_rm_init)((m), (opts))
#define	mtx_destroy(m)							\
	IEEE80211_COMPAT_LOCKFN(m, mutex_destroy, recmutex_destroy)(m)
#define	mtx_lock(m)							\
	IEEE80211_COMPAT_LOCKFN(m, mutex_enter, recmutex_enter)(m)
#define	mtx_unlock(m)							\
	IEEE80211_COMPAT_LOCKFN(m, mutex_exit, recmutex_exit)(m)
#define	mtx_owned(m)							\
	IEEE80211_COMPAT_LOCKFN(m, mutex_owned, recmutex_owned)(m)
#define	mtx_assert(m, what)						\
	KASSERTMSG(((what) == MA_OWNED) == mtx_owned(m),		\
	    "mutex %p %sowned", (m), mtx_owned(m) ? "" : "not ")
#define	mtx_sleep(chan, m, pri, wmesg, timo)				\
	IEEE80211_COMPAT_LOCKFN(m, ieee80211_compat_mtx_sleep,		\
	    ieee80211_compat_rm_sleep)((chan), (m), (pri), (wmesg), (timo))

/*
 * Boot-time initialisation: SYSINIT entries sit in a link set that
 * ieee80211_init0() runs, ordered by subsystem and order.
 */
enum sysinit_sub_id {
	SI_SUB_DUMMY = 0,
	SI_SUB_LOCK = 0x1b00000,
	SI_SUB_DRIVERS = 0x3100000,
	SI_SUB_PSEUDO = 0x7000000,
};
enum sysinit_elem_order {
	SI_ORDER_FIRST = 0,
	SI_ORDER_SECOND = 1,
	SI_ORDER_THIRD = 2,
	SI_ORDER_MIDDLE = 0x1000000,
	SI_ORDER_ANY = 0xfffffff,
};
struct ieee80211_sysinit {
	unsigned	si_subsystem;
	unsigned	si_order;
	void		(*si_func)(const void *);
	const void	*si_arg;
};
#define	SYSINIT(uniq, sub, order, func, arg)				\
static const struct ieee80211_sysinit uniq##_sys_init = {		\
	.si_subsystem = (sub),						\
	.si_order = (order),						\
	.si_func = (void (*)(const void *))(func),			\
	.si_arg = (arg),						\
};									\
__link_set_add_rodata(ieee80211_sysinit, uniq##_sys_init)
#define	SYSUNINIT(uniq, sub, order, func, arg)				\
	struct __hack

void	ieee80211_compat_mtx_sysinit(void *);

/* Runs the SYSINITs, registers the stack's parts, creates sysctl nodes. */
void	ieee80211_compat_init(void);
#define	MTX_SYSINIT(name, m, desc, opts)				\
	SYSINIT(name##_mtx_sysinit, SI_SUB_LOCK, SI_ORDER_MIDDLE,	\
	    ieee80211_compat_mtx_sysinit, (m))

/*
 * Callouts.  FreeBSD's callout_init(c, 0) asks for Giant; the stack's
 * functions take their own locks.  A callout tied to a lock takes the
 * kind of lock it is given.  callout_drain() is asked for by holders
 * of the callout's lock too (ieee80211_dfs_reset() under the com lock),
 * which FreeBSD forbids and callout_halt() refuses; see
 * ieee80211_compat_callout_drain().
 */
#define	callout_init(c, mpsafe)	(callout_init)((c), CALLOUT_MPSAFE)
#define	callout_init_mtx(c, m, flags)					\
	IEEE80211_COMPAT_LOCKFN(m, (callout_init_mtx),			\
	    callout_init_recmutex)((c), (m), (flags))
#define	callout_reset(c, t, fn, arg) \
	(callout_reset)((c), MAX((t), 1), (fn), (arg))
#define	callout_schedule(c, t)	(callout_schedule)((c), MAX((t), 1))
void	ieee80211_compat_callout_drain(callout_t *);
#define	callout_drain(c)	ieee80211_compat_callout_drain(c)

/*
 * Task queues are taskqueue(9).  The threads get the priority of the
 * network soft interrupt.
 */
#define	PI_NET			PRI_SOFTNET
#define	PI_SOFT			PRI_SOFTNET
/* FreeBSD's network-epoch task: a plain task here. */
#define	NET_TASK_INIT(t, p, f, c)	TASK_INIT((t), (p), (f), (c))

/*
 * Network interfaces.
 */
#define	if_drv_flags		if_flags
#define	IFF_DRV_RUNNING		IFF_RUNNING
#define	IFF_DRV_OACTIVE		IFF_OACTIVE
#define	IFF_PPROMISC		IFF_PROMISC

typedef enum {
	IFCOUNTER_IPACKETS = 0,
	IFCOUNTER_IERRORS,
	IFCOUNTER_OPACKETS,
	IFCOUNTER_OERRORS,
	IFCOUNTER_COLLISIONS,
	IFCOUNTER_IBYTES,
	IFCOUNTER_OBYTES,
	IFCOUNTER_IMCASTS,
	IFCOUNTER_OMCASTS,
	IFCOUNTER_IQDROPS,
	IFCOUNTER_OQDROPS,
	IFCOUNTER_NOPROTO,
	IFCOUNTERS
} ift_counter;

void	if_inc_counter(struct ifnet *, ift_counter, int64_t);

static __inline void *
if_getsoftc(struct ifnet *ifp)
{
	return ifp->if_softc;
}

static __inline int
if_getflags(struct ifnet *ifp)
{
	return ifp->if_flags;
}

static __inline int
if_getdrvflags(struct ifnet *ifp)
{
	return ifp->if_flags;
}

static __inline int
if_getmtu(struct ifnet *ifp)
{
	return ifp->if_mtu;
}

#define	IF_LLADDR(ifp)		CLLADDR((ifp)->if_sadl)

/* No virtual network stacks. */
#define	CURVNET_SET(x)		do { } while (0)
#define	CURVNET_SET_QUIET(x)	do { } while (0)
#define	CURVNET_RESTORE()	do { } while (0)

/* The network epoch: the stack's callers hold what NetBSD needs. */
struct epoch_tracker {
	int	et_unused;
};
#define	NET_EPOCH_ENTER(et)	((void)(et))
#define	NET_EPOCH_EXIT(et)	((void)(et))
#define	NET_EPOCH_ASSERT()	do { } while (0)

/*
 * Mbufs.
 */
#define	m_dup(m, how)		m_dup((m), 0, M_COPYALL, (how))
#define	m_catpkt(m, n)		m_cat((m), (n))
#define	M_ASSERTPKTHDR(m)	KASSERT(((m)->m_flags & M_PKTHDR) != 0)
#define	mtodo(m, o)		((void *)(mtod((m), char *) + (o)))

int	m_append(struct mbuf *, int, const void *);
struct mbuf *m_unshare(struct mbuf *, int);

/*
 * FreeBSD's m_pullup() hands back a chain whose first mbuf already has
 * the bytes; NetBSD's moves them to a new mbuf when the first one is a
 * cluster, which would take the 802.11 header off every received frame.
 */
static __inline struct mbuf *
ieee80211_compat_m_pullup(struct mbuf *m, int len)
{

	if (__predict_true(m->m_len >= len))
		return m;
	return m_pullup(m, len);
}
#define	m_pullup(m, len)	ieee80211_compat_m_pullup((m), (len))

static __inline void
m_clrprotoflags(struct mbuf *m)
{
	while (m != NULL) {
		m->m_flags &= ~(M_LINK0|M_LINK1|M_LINK2|M_LINK3|M_LINK4|
		    M_LINK5|M_LINK6|M_LINK7|M_LINK8|M_LINK9|M_LINK10|M_LINK11);
		m = m->m_next;
	}
}

/*
 * Statistics counters (counter_u64_t is in ieee80211_netbsd.h).
 */
#define	counter_enter()		do { } while (0)
#define	counter_exit()		do { } while (0)

/*
 * Random numbers.
 */
#define	arc4random()		cprng_fast32()
#define	arc4random_buf(p, n)	cprng_fast((p), (n))

/*
 * Kernel modules: the stack and its parts are linked in.
 */
#define	MODULE_VERSION(name, version)	struct __hack
#define	MODULE_DEPEND(name, dep, a, b, c) struct __hack
#define	MOD_LOAD		MODULE_CMD_INIT
#define	MOD_QUIESCE		MODULE_CMD_STAT
/* module_t: NetBSD's <sys/module.h> has one. */
typedef struct moduledata {
	const char	*name;
	int		(*evhand)(module_t, int, void *);
	void		*priv;
} moduledata_t;
/* FreeBSD's loadable-module declaration: kept, not loaded here. */
#define	DECLARE_MODULE(name, data, sub, order)				\
	static const moduledata_t *const name##_module_data __unused = &(data)

/* malloc(9) has no types here; FreeBSD's declarations stay as markers. */
#undef	MALLOC_DEFINE
#define	MALLOC_DEFINE(type, shortdesc, longdesc)			\
	const int type##_malloc_type __unused = 0
#define	MOD_UNLOAD		MODULE_CMD_FINI

/*
 * Linker sets: FreeBSD's SET_* on NetBSD's __link_set_*.
 */
#define	SET_DECLARE(set, ptype)		__link_set_decl(set, ptype)
#define	SET_FOREACH(pvar, set)		__link_set_foreach(pvar, set)
#define	TEXT_SET(set, sym)		__link_set_add_text(set, sym)
#define	DATA_SET(set, sym)		__link_set_add_data(set, sym)

/* Each set is declared where it is iterated (a declaration references it). */

/*
 * Miscellaneous libkern.
 */
#define	__offsetof(type, field)	offsetof(type, field)
#define	ovbcopy(src, dst, len)	memmove((dst), (src), (len))
#define	atomic_subtract_int(p, v) atomic_add_int((p), -(v))
#define	__assert_unreachable()	panic("%s:%d: unreachable", __func__, __LINE__)

static __inline u_int
min(u_int a, u_int b)
{
	return a < b ? a : b;
}

static __inline u_int
max(u_int a, u_int b)
{
	return a > b ? a : b;
}

/*
 * Formatted output.  FreeBSD's kernel printf has %D (a hex dump: the
 * argument is a byte pointer and a separator string, the width the
 * number of bytes); NetBSD's reads %D as a long decimal.  The stack's
 * files print through a formatter that knows both, and FreeBSD's
 * prototypes do not get format checking here, since GCC does not know
 * %D.
 */
int	ieee80211_compat_vsnprintf(char *, size_t, const char *, va_list);
int	ieee80211_compat_snprintf(char *, size_t, const char *, ...);
void	ieee80211_compat_vprintf(const char *, va_list);
void	ieee80211_compat_printf(const char *, ...);
#define	vsnprintf(b, s, f, a)	ieee80211_compat_vsnprintf((b), (s), (f), (a))
#define	snprintf(b, s, ...)	ieee80211_compat_snprintf((b), (s), __VA_ARGS__)
#define	vprintf(f, a)		ieee80211_compat_vprintf((f), (a))
#define	printf(...)		ieee80211_compat_printf(__VA_ARGS__)
int	ieee80211_compat_sbuf_printf(struct sbuf *, const char *, ...);
#define	sbuf_printf(s, ...)	ieee80211_compat_sbuf_printf((s), __VA_ARGS__)

/*
 * The 802.11 stack keeps a node reference in the packet header of a
 * frame it transmits, where FreeBSD has the receive interface pointer.
 * NetBSD's packet header has the context pointer M_SETCTX uses there
 * (in a union with the receive interface index, which
 * ieee80211_vap_deliver_data sets on frames it passes up).
 */
#define	rcvif			_rcvif.ctx
#define	m_rcvif(m)		m_get_rcvif_NOMPSAFE(m)
#define	CSUM_SND_TAG		0

#define	ETHER_IS_BROADCAST(addr)					\
	(((addr)[0] & (addr)[1] & (addr)[2] &				\
	  (addr)[3] & (addr)[4] & (addr)[5]) == 0xff)

/* Make room for an 802.11 header in front of what IP hands down. */
void	max_linkhdr_grow(int);

/*
 * Interfaces, continued.
 */
static __inline void
if_setflags(struct ifnet *ifp, int flags)
{
	ifp->if_flags = flags;
}

static __inline void
if_ref(struct ifnet *ifp)
{
}

static __inline void
if_rele(struct ifnet *ifp)
{
}

uint64_t	if_getcounter(struct ifnet *, ift_counter);
uint64_t	if_get_counter_default(struct ifnet *, ift_counter);

#define	ifr_data_get_ptr(ifr)	((ifr)->ifr_data)
#define	BPF_MTAP(ifp, m)	bpf_mtap((ifp), (m), BPF_D_OUT)


/*
 * Sysctl: FreeBSD's static and dynamic sysctl declarations, created
 * in NetBSD's sysctl tree.  Static nodes sit in a link set that
 * ieee80211_init0() creates; handlers keep FreeBSD's signature and are
 * called through a trampoline that gives them a struct sysctl_req.
 */
#define	OID_AUTO		(-1)
#define	CTLTYPE_UINT		0x0e		/* NetBSD: INT, unsigned */
#define	CTLTYPE_TYPEMASK	0x0f
#define	CTLFLAG_RD		0x80000000
#define	CTLFLAG_WR		0x40000000
#define	CTLFLAG_RW		(CTLFLAG_RD|CTLFLAG_WR)
#define	CTLFLAG_MPSAFE		0x00040000
#define	CTLFLAG_NEEDGIANT	0x00000000
#define	CTLFLAG_STATS		0x00002000
#define	CTLFLAG_COMPAT_FAILED	0x10000000	/* creation failed */
#define	CTLFLAG_RDTUN		CTLFLAG_RD
#define	CTLFLAG_RWTUN		CTLFLAG_RW

struct sysctl_req;
struct sysctl_oid;
#define	SYSCTL_HANDLER_ARGS	struct sysctl_oid *oidp, void *arg1,	\
	intmax_t arg2, struct sysctl_req *req
typedef int ieee80211_compat_sysctl_handler_t(SYSCTL_HANDLER_ARGS);

struct sysctl_oid_list {
	struct sysctl_oid	*sol_oid;	/* the node they belong to */
};

struct sysctl_oid {
	struct sysctl_oid_list	oid_children;
	struct sysctl_oid_list	*oid_parent;
	const char		*oid_name;
	int			oid_kind;
	void			*oid_arg1;
	intmax_t		oid_arg2;
	ieee80211_compat_sysctl_handler_t *oid_handler;
	const char		*oid_fmt;
	const char		*oid_descr;
	/* NetBSD */
	const struct sysctlnode	*oid_node;
	LIST_ENTRY(sysctl_oid)	oid_ctx;	/* dynamic: on its context */
};

struct sysctl_ctx_list {
	struct sysctllog	*ctx_log;
	LIST_HEAD(, sysctl_oid)	ctx_oids;
};

struct sysctl_req {
	/* NetBSD's handler arguments */
	const int		*name;
	u_int			namelen;
	void			*oldp;
	size_t			*oldlenp;
	const void		*newp;
	size_t			newlen;
	const int		*oname;
	struct lwp		*l;
	const struct sysctlnode	*rnode;
	/* FreeBSD's view */
	const void		*newptr;
	/* output written with SYSCTL_OUT or an sbuf */
	char			*obuf;
	size_t			olen, ocap;
	bool			oused;
};

#define	SYSCTL_DECL(name)	extern struct sysctl_oid sysctl_##name
#define	SYSCTL_CHILDREN(oid)	(&(oid)->oid_children)
#define	SYSCTL_STATIC_CHILDREN(name) (&sysctl_##name.oid_children)

#define	_IEEE80211_SYSCTL_OID(parent, name, kind, a1, a2, handler, fmt, descr) \
struct sysctl_oid sysctl_##parent##_##name = {				\
	.oid_children = { &sysctl_##parent##_##name },			\
	.oid_parent = &sysctl_##parent.oid_children,			\
	.oid_name = #name,						\
	.oid_kind = (kind),						\
	.oid_arg1 = (a1),						\
	.oid_arg2 = (a2),						\
	.oid_handler = (handler),					\
	.oid_fmt = (fmt),						\
	.oid_descr = (descr),						\
};									\
__link_set_add_data(ieee80211_sysctl_set, sysctl_##parent##_##name)

#define	SYSCTL_NODE(parent, nbr, name, access, handler, descr)		\
	_IEEE80211_SYSCTL_OID(parent, name, CTLTYPE_NODE | (access),	\
	    NULL, 0, handler, "N", descr)
#define	SYSCTL_INT(parent, nbr, name, access, ptr, val, descr)		\
	_IEEE80211_SYSCTL_OID(parent, name, CTLTYPE_INT | (access),	\
	    ptr, val, NULL, "I", descr)
#define	SYSCTL_UINT(parent, nbr, name, access, ptr, val, descr)		\
	_IEEE80211_SYSCTL_OID(parent, name, CTLTYPE_UINT | (access),	\
	    ptr, val, NULL, "IU", descr)
#define	SYSCTL_PROC(parent, nbr, name, access, ptr, arg, handler, fmt, descr) \
	_IEEE80211_SYSCTL_OID(parent, name, (access), ptr, arg,		\
	    handler, fmt, descr)

struct sysctl_oid *ieee80211_compat_sysctl_add(struct sysctl_ctx_list *,
	    struct sysctl_oid_list *, const char *, int, void *, intmax_t,
	    ieee80211_compat_sysctl_handler_t *, const char *, const char *);
#define	SYSCTL_ADD_NODE(ctx, parent, nbr, name, access, handler, descr)	\
	ieee80211_compat_sysctl_add((ctx), (parent), (name),		\
	    CTLTYPE_NODE | (access), NULL, 0, (handler), "N", (descr))
#define	SYSCTL_ADD_INT(ctx, parent, nbr, name, access, ptr, val, descr)	\
	ieee80211_compat_sysctl_add((ctx), (parent), (name),		\
	    CTLTYPE_INT | (access), (ptr), (val), NULL, "I", (descr))
#define	SYSCTL_ADD_UINT(ctx, parent, nbr, name, access, ptr, val, descr) \
	ieee80211_compat_sysctl_add((ctx), (parent), (name),		\
	    CTLTYPE_UINT | (access), (ptr), (val), NULL, "IU", (descr))
#define	SYSCTL_ADD_PROC(ctx, parent, nbr, name, access, ptr, arg, handler, fmt, descr) \
	ieee80211_compat_sysctl_add((ctx), (parent), (name), (access),	\
	    (ptr), (arg), (handler), (fmt), (descr))

int	sysctl_ctx_init(struct sysctl_ctx_list *);
int	sysctl_ctx_free(struct sysctl_ctx_list *);
int	sysctl_handle_int(SYSCTL_HANDLER_ARGS);
int	sysctl_handle_string(SYSCTL_HANDLER_ARGS);
int	ieee80211_compat_sysctl_out(struct sysctl_req *, const void *, size_t);
#define	SYSCTL_OUT(req, p, l)	ieee80211_compat_sysctl_out((req), (p), (l))
#define	SYSCTL_OUT_STR(req, s)	SYSCTL_OUT((req), (s), strlen(s) + 1)
#define	sysctl_wire_old_buffer(req, len) 0
struct sbuf *sbuf_new_for_sysctl(struct sbuf *, char *, int,
	    struct sysctl_req *);

SYSCTL_DECL(_net);
SYSCTL_DECL(_net_wlan);
int	ieee80211_sysctl_msecs_ticks(SYSCTL_HANDLER_ARGS);

#endif /* !__ASSEMBLER__ */
#endif /* _NET80211_COMPAT_IEEE80211_COMPAT_H_ */
