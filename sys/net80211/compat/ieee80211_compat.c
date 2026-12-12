/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 1982, 1986, 1988, 1991, 1993
 *	The Regents of the University of California.  All rights reserved.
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
 * FreeBSD kernel interfaces for the 802.11 stack, on NetBSD's: sleeps
 * on an address, statistics counters, mbuf queues and helpers, sysctl
 * declarations, boot-time initialisation and printf's %D.  See
 * ieee80211_compat.h.  m_append() is FreeBSD's.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <net80211/ieee80211_var.h>

/* ---------------------------------------------------------------- */
/* Sleeping on an address with a recursive mutex                    */
/* ---------------------------------------------------------------- */

/*
 * FreeBSD's mtx_sleep(chan, mtx, pri, ...) for a mutex that is a
 * recmutex(9); wakeup(chan) is wakeup(9).
 */
u_int ieee80211_compat_rm_sleeps;	/* how often; tests look at it */

int
ieee80211_compat_rm_sleep(void *chan, recmutex_t *rm, int pri,
    const char *wmesg, int timo)
{

	ieee80211_compat_rm_sleeps++;
	return recmutex_sleep(rm, chan, (pri & PCATCH) != 0, wmesg, timo);
}

/* ---------------------------------------------------------------- */
/* Callouts                                                         */
/* ---------------------------------------------------------------- */

/*
 * FreeBSD's callout_drain(): stop the callout and wait for its
 * function.  A caller that holds the lock the callout is tied to
 * cannot wait: the function needs that lock.  For it callout_stop() is
 * exact, no call follows, and what is still on its way to the lock is
 * waited for when the lock is destroyed (callout_lock_barrier()).
 */
void
ieee80211_compat_callout_drain(callout_t *c)
{

	if (callout_lock_held(c))
		(void)callout_stop(c);
	else
		(void)callout_halt(c, NULL);
}

void
ieee80211_compat_mtx_sysinit(void *arg)
{

	mutex_init(arg, MUTEX_DEFAULT, IPL_SOFTNET);
}

/* ---------------------------------------------------------------- */
/* Statistics counters on percpu(9)                                 */
/* ---------------------------------------------------------------- */

counter_u64_t
counter_u64_alloc(int flags)
{

	/* percpu_alloc() sleeps and zeroes. */
	return percpu_alloc(sizeof(uint64_t));
}

void
counter_u64_free(counter_u64_t c)
{

	if (c != NULL)
		percpu_free(c, sizeof(uint64_t));
}

void
counter_u64_add(counter_u64_t c, int64_t v)
{
	uint64_t *p = percpu_getref(c);

	*p += v;
	percpu_putref(c);
}

static void
counter_u64_sum(void *p, void *arg, struct cpu_info *ci)
{

	*(uint64_t *)arg += *(uint64_t *)p;
}

uint64_t
counter_u64_fetch(counter_u64_t c)
{
	uint64_t sum = 0;

	percpu_foreach(c, counter_u64_sum, &sum);
	return sum;
}

static void
counter_u64_clear(void *p, void *arg, struct cpu_info *ci)
{

	*(uint64_t *)p = 0;
}

void
counter_u64_zero(counter_u64_t c)
{

	percpu_foreach_xcall(c, 0, counter_u64_clear, NULL);
}

/* ---------------------------------------------------------------- */
/* Packet queues                                                    */
/* ---------------------------------------------------------------- */

void
mbufq_init(struct mbufq *mq, int maxlen)
{

	mq->mq_head = mq->mq_tail = NULL;
	mq->mq_len = 0;
	mq->mq_maxlen = maxlen;
}

struct mbuf *
mbufq_flush(struct mbufq *mq)
{
	struct mbuf *m = mq->mq_head;

	mq->mq_head = mq->mq_tail = NULL;
	mq->mq_len = 0;
	return m;
}

void
mbufq_drain(struct mbufq *mq)
{
	struct mbuf *m, *n;

	n = mbufq_flush(mq);
	while ((m = n) != NULL) {
		n = m->m_nextpkt;
		m->m_nextpkt = NULL;
		m_freem(m);
	}
}

struct mbuf *
mbufq_first(const struct mbufq *mq)
{

	return mq->mq_head;
}

struct mbuf *
mbufq_last(const struct mbufq *mq)
{

	return mq->mq_tail;
}

bool
mbufq_full(const struct mbufq *mq)
{

	return mq->mq_maxlen > 0 && mq->mq_len >= mq->mq_maxlen;
}

int
mbufq_len(const struct mbufq *mq)
{

	return mq->mq_len;
}

bool
mbufq_empty(const struct mbufq *mq)
{

	return mq->mq_len == 0;
}

int
mbufq_enqueue(struct mbufq *mq, struct mbuf *m)
{

	if (mbufq_full(mq))
		return ENOBUFS;
	m->m_nextpkt = NULL;
	if (mq->mq_tail != NULL)
		mq->mq_tail->m_nextpkt = m;
	else
		mq->mq_head = m;
	mq->mq_tail = m;
	mq->mq_len++;
	return 0;
}

struct mbuf *
mbufq_dequeue(struct mbufq *mq)
{
	struct mbuf *m;

	m = mq->mq_head;
	if (m != NULL) {
		mq->mq_head = m->m_nextpkt;
		if (mq->mq_head == NULL)
			mq->mq_tail = NULL;
		m->m_nextpkt = NULL;
		mq->mq_len--;
	}
	return m;
}

void
mbufq_prepend(struct mbufq *mq, struct mbuf *m)
{

	m->m_nextpkt = mq->mq_head;
	mq->mq_head = m;
	if (mq->mq_tail == NULL)
		mq->mq_tail = m;
	mq->mq_len++;
}

void
mbufq_concat(struct mbufq *mq_dst, struct mbufq *mq_src)
{

	if (mq_src->mq_head == NULL)
		return;
	if (mq_dst->mq_tail != NULL)
		mq_dst->mq_tail->m_nextpkt = mq_src->mq_head;
	else
		mq_dst->mq_head = mq_src->mq_head;
	mq_dst->mq_tail = mq_src->mq_tail;
	mq_dst->mq_len += mq_src->mq_len;
	mq_src->mq_head = mq_src->mq_tail = NULL;
	mq_src->mq_len = 0;
}

/* ---------------------------------------------------------------- */
/* Interfaces                                                       */
/* ---------------------------------------------------------------- */

static const int ifcounter_stat[IFCOUNTERS] = {
	[IFCOUNTER_IPACKETS] = if_ipackets,
	[IFCOUNTER_IERRORS] = if_ierrors,
	[IFCOUNTER_OPACKETS] = if_opackets,
	[IFCOUNTER_OERRORS] = if_oerrors,
	[IFCOUNTER_COLLISIONS] = if_collisions,
	[IFCOUNTER_IBYTES] = if_ibytes,
	[IFCOUNTER_OBYTES] = if_obytes,
	[IFCOUNTER_IMCASTS] = if_imcasts,
	[IFCOUNTER_OMCASTS] = if_omcasts,
	[IFCOUNTER_IQDROPS] = if_iqdrops,
	[IFCOUNTER_OQDROPS] = -1,		/* NetBSD: on the send queue */
	[IFCOUNTER_NOPROTO] = if_noproto,
};

void
if_inc_counter(struct ifnet *ifp, ift_counter cnt, int64_t v)
{

	KASSERT(cnt < IFCOUNTERS);
	if (ifcounter_stat[cnt] < 0)
		return;
	if (v >= 0)
		if_statadd(ifp, ifcounter_stat[cnt], v);
	else
		if_statsub(ifp, ifcounter_stat[cnt], -v);
}

uint64_t
if_get_counter_default(struct ifnet *ifp, ift_counter cnt)
{
	struct if_data ifi;

	KASSERT(cnt < IFCOUNTERS);
	if_stats_to_if_data(ifp, &ifi, false);
	switch (cnt) {
	case IFCOUNTER_IPACKETS:	return ifi.ifi_ipackets;
	case IFCOUNTER_IERRORS:		return ifi.ifi_ierrors;
	case IFCOUNTER_OPACKETS:	return ifi.ifi_opackets;
	case IFCOUNTER_OERRORS:		return ifi.ifi_oerrors;
	case IFCOUNTER_COLLISIONS:	return ifi.ifi_collisions;
	case IFCOUNTER_IBYTES:		return ifi.ifi_ibytes;
	case IFCOUNTER_OBYTES:		return ifi.ifi_obytes;
	case IFCOUNTER_IMCASTS:		return ifi.ifi_imcasts;
	case IFCOUNTER_OMCASTS:		return ifi.ifi_omcasts;
	case IFCOUNTER_IQDROPS:		return ifi.ifi_iqdrops;
	case IFCOUNTER_NOPROTO:		return ifi.ifi_noproto;
	default:			return 0;
	}
}

uint64_t
if_getcounter(struct ifnet *ifp, ift_counter cnt)
{

	return if_get_counter_default(ifp, cnt);
}

void
max_linkhdr_grow(int len)
{

	if (max_linkhdr < len) {
		max_linkhdr = len;
		max_hdr = max_linkhdr + max_protohdr;
		max_datalen = MHLEN - max_hdr;
	}
}

/* ---------------------------------------------------------------- */
/* Mbufs                                                            */
/* ---------------------------------------------------------------- */

/*
 * Copy data from a buffer back into the indicated mbuf chain,
 * starting "off" bytes from the beginning, extending the mbuf
 * chain if necessary.  (FreeBSD's.)
 */
int
m_append(struct mbuf *m0, int len, const void *data)
{
	const char *cp = data;
	struct mbuf *m, *n;
	int remainder, space;

	for (m = m0; m->m_next != NULL; m = m->m_next)
		;
	remainder = len;
	space = M_TRAILINGSPACE(m);
	if (space > 0) {
		/*
		 * Copy into available space.
		 */
		if (space > remainder)
			space = remainder;
		memcpy(mtod(m, char *) + m->m_len, cp, space);
		m->m_len += space;
		cp += space, remainder -= space;
	}
	while (remainder > 0) {
		/*
		 * Allocate a new mbuf; could check space
		 * and allocate a cluster instead.
		 */
		n = m_get(M_DONTWAIT, m->m_type);
		if (n == NULL)
			break;
		n->m_len = uimin(MLEN, remainder);
		memcpy(mtod(n, void *), cp, n->m_len);
		cp += n->m_len, remainder -= n->m_len;
		m->m_next = n;
		m = n;
	}
	if (m0->m_flags & M_PKTHDR)
		m0->m_pkthdr.len += len - remainder;
	return (remainder == 0);
}

/*
 * Make the whole chain writable, copying shared storage; on failure
 * the chain is freed (as FreeBSD's m_unshare does).
 */
struct mbuf *
m_unshare(struct mbuf *m, int how)
{
	int len = m_length(m);

	if (m_makewritable(&m, 0, len, how) != 0) {
		m_freem(m);
		return NULL;
	}
	return m;
}

/* ---------------------------------------------------------------- */
/* Sysctl                                                           */
/* ---------------------------------------------------------------- */

/* FreeBSD's root of the static tree the stack hangs its nodes off. */
struct sysctl_oid sysctl__net = {
	.oid_children = { &sysctl__net },
	.oid_name = "net",
	.oid_kind = CTLTYPE_NODE,
};

static struct sysctllog *ieee80211_compat_sysctllog;

__link_set_decl(ieee80211_sysctl_set, struct sysctl_oid);

static int
ieee80211_compat_sysctl_trampoline(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct sysctl_oid *oidp = rnode->sysctl_data;
	struct sysctl_req req = {
		.name = name, .namelen = namelen,
		.oldp = oldp, .oldlenp = oldlenp,
		.newp = newp, .newlen = newlen,
		.oname = oname, .l = l, .rnode = &node,
		.newptr = newp,
	};
	int error;

	error = (*oidp->oid_handler)(oidp, oidp->oid_arg1, oidp->oid_arg2,
	    &req);
	if (error == 0 && req.oused) {
		size_t need = req.olen;

		if (oldp != NULL) {
			size_t n = uimin(*oldlenp, need);

			error = sysctl_copyout(l, req.obuf, oldp, n);
			if (error == 0 && n < need)
				error = ENOMEM;
		}
		*oldlenp = need;
	}
	if (req.obuf != NULL)
		kmem_free(req.obuf, req.ocap);
	return error;
}

int
ieee80211_compat_sysctl_out(struct sysctl_req *req, const void *p, size_t l)
{

	if (req->olen + l > req->ocap) {
		size_t ncap = MAX(req->ocap * 2, req->olen + l + 64);
		char *nbuf = kmem_alloc(ncap, KM_SLEEP);

		if (req->obuf != NULL) {
			memcpy(nbuf, req->obuf, req->olen);
			kmem_free(req->obuf, req->ocap);
		}
		req->obuf = nbuf;
		req->ocap = ncap;
	}
	memcpy(req->obuf + req->olen, p, l);
	req->olen += l;
	req->oused = true;
	return 0;
}

static int
sbuf_sysctl_drain(void *arg, const char *data, int len)
{
	struct sysctl_req *req = arg;

	ieee80211_compat_sysctl_out(req, data, len);
	return len;
}

struct sbuf *
sbuf_new_for_sysctl(struct sbuf *s, char *buf, int length,
    struct sysctl_req *req)
{

	s = sbuf_new(s, buf, length, SBUF_FIXEDLEN | SBUF_INCLUDENUL);
	if (s != NULL)
		sbuf_set_drain(s, sbuf_sysctl_drain, req);
	return s;
}

int
sysctl_handle_int(SYSCTL_HANDLER_ARGS)
{
	struct sysctlnode node = *req->rnode;
	int v = arg1 != NULL ? *(int *)arg1 : (int)arg2;
	int error;

	node.sysctl_data = &v;
	node.sysctl_size = sizeof(v);
	error = sysctl_lookup(req->name, req->namelen, req->oldp,
	    req->oldlenp, req->newp, req->newlen, req->oname, req->l, &node);
	if (error || req->newp == NULL)
		return error;
	if (arg1 != NULL)
		*(int *)arg1 = v;
	return 0;
}

int
sysctl_handle_string(SYSCTL_HANDLER_ARGS)
{
	const char *s = arg1;

	if (req->newp != NULL)
		return EPERM;
	return SYSCTL_OUT_STR(req, s);
}

static int
ieee80211_compat_sysctl_create(struct sysctllog **log, struct sysctl_oid *oid)
{
	const struct sysctlnode *parent = oid->oid_parent->sol_oid->oid_node;
	int kind = oid->oid_kind;
	int type = kind & CTLTYPE_TYPEMASK;
	int flags = 0;
	void *data = oid->oid_arg1;
	size_t size = 0;
	sysctlfn func = NULL;
	u_quad_t qv = 0;

	if (kind & CTLFLAG_WR)
		flags |= CTLFLAG_READWRITE;
	if (type == CTLTYPE_UINT) {
		type = CTLTYPE_INT;
		flags |= CTLFLAG_UNSIGNED;
	}
	if (oid->oid_handler != NULL && type != CTLTYPE_NODE) {
		/* The handler decides; the node only carries the oid. */
		func = ieee80211_compat_sysctl_trampoline;
		data = oid;
		if (type == 0)
			type = (oid->oid_fmt != NULL && oid->oid_fmt[0] == 'A') ?
			    CTLTYPE_STRING : CTLTYPE_INT;
		/* sysctl(9) checks the size of an int node. */
		size = type == CTLTYPE_INT ? sizeof(int) : sizeof(*oid);
	} else if (type == CTLTYPE_INT && data == NULL) {
		flags |= CTLFLAG_IMMEDIATE;
		qv = oid->oid_arg2;
	} else if (type == CTLTYPE_NODE)
		data = NULL;
	/* (sysctl_createv): the macro checks a literal type; this one varies. */
	return (sysctl_createv)(log, 0, &parent, &oid->oid_node, flags, type,
	    oid->oid_name, oid->oid_descr, func, qv, data, size,
	    CTL_CREATE, CTL_EOL);
}

/*
 * Create the static nodes: parents before children, whatever order the
 * link set has them in.
 */
static void
ieee80211_compat_sysctl_init(void)
{
	struct sysctl_oid * const *oidp;
	bool progress;
	int error;

	error = sysctl_createv(&ieee80211_compat_sysctllog, 0, NULL,
	    &sysctl__net.oid_node, CTLFLAG_PERMANENT, CTLTYPE_NODE, "net",
	    NULL, NULL, 0, NULL, 0, CTL_NET, CTL_EOL);
	if (error) {
		printf("net80211: sysctl net: error %d\n", error);
		return;
	}
	do {
		progress = false;
		__link_set_foreach(oidp, ieee80211_sysctl_set) {
			struct sysctl_oid *oid = *oidp;

			if (oid->oid_node != NULL ||
			    (oid->oid_kind & CTLFLAG_COMPAT_FAILED) ||
			    oid->oid_parent->sol_oid->oid_node == NULL)
				continue;
			error = ieee80211_compat_sysctl_create(
			    &ieee80211_compat_sysctllog, oid);
			if (error) {
				printf("net80211: sysctl %s: error %d\n",
				    oid->oid_name, error);
				oid->oid_kind |= CTLFLAG_COMPAT_FAILED;
				continue;
			}
			progress = true;
		}
	} while (progress);
}

int
sysctl_ctx_init(struct sysctl_ctx_list *ctx)
{

	ctx->ctx_log = NULL;
	LIST_INIT(&ctx->ctx_oids);
	return 0;
}

int
sysctl_ctx_free(struct sysctl_ctx_list *ctx)
{
	struct sysctl_oid *oid;

	sysctl_teardown(&ctx->ctx_log);
	while ((oid = LIST_FIRST(&ctx->ctx_oids)) != NULL) {
		LIST_REMOVE(oid, oid_ctx);
		kmem_free(oid, sizeof(*oid));
	}
	return 0;
}

struct sysctl_oid *
ieee80211_compat_sysctl_add(struct sysctl_ctx_list *ctx,
    struct sysctl_oid_list *parent, const char *name, int kind, void *arg1,
    intmax_t arg2, ieee80211_compat_sysctl_handler_t *handler,
    const char *fmt, const char *descr)
{
	struct sysctl_oid *oid;
	int error;

	if (parent == NULL || parent->sol_oid->oid_node == NULL)
		return NULL;
	oid = kmem_zalloc(sizeof(*oid), KM_SLEEP);
	oid->oid_children.sol_oid = oid;
	oid->oid_parent = parent;
	oid->oid_name = name;
	oid->oid_kind = kind;
	oid->oid_arg1 = arg1;
	oid->oid_arg2 = arg2;
	oid->oid_handler = handler;
	oid->oid_fmt = fmt;
	oid->oid_descr = descr;
	error = ieee80211_compat_sysctl_create(&ctx->ctx_log, oid);
	if (error) {
		kmem_free(oid, sizeof(*oid));
		return NULL;
	}
	LIST_INSERT_HEAD(&ctx->ctx_oids, oid, oid_ctx);
	return oid;
}

/* ---------------------------------------------------------------- */
/* Formatted output with FreeBSD's %D                               */
/* ---------------------------------------------------------------- */

struct fmtbuf {
	char	*fb_buf;
	size_t	fb_size;
	size_t	fb_len;		/* would-be length */
};

static void
fmtbuf_put(struct fmtbuf *fb, const char *s, size_t n)
{

	if (fb->fb_len < fb->fb_size) {
		size_t room = fb->fb_size - fb->fb_len;

		memcpy(fb->fb_buf + fb->fb_len, s, uimin(n, room));
	}
	fb->fb_len += n;
}

/*
 * Format one conversion SPEC (from '%' to the conversion character),
 * taking its arguments from AP.
 */
static void
fmt_one(struct fmtbuf *fb, const char *spec, size_t speclen, va_list *ap)
{
	char fmt[32], out[128];
	char conv = spec[speclen - 1];
	int stars[2], nstars = 0, lmod = 0, n;
	size_t i;

	if (speclen >= sizeof(fmt)) {
		fmtbuf_put(fb, spec, speclen);
		return;
	}
	memcpy(fmt, spec, speclen);
	fmt[speclen] = '\0';
	for (i = 1; i < speclen - 1; i++) {
		if (spec[i] == '*' && nstars < 2)
			stars[nstars++] = va_arg(*ap, int);
		else if (spec[i] == 'l')
			lmod++;
		else if (spec[i] == 'j' || spec[i] == 'z' || spec[i] == 't' ||
		    spec[i] == 'q')
			lmod = 2;
	}

	if (conv == 'D') {
		/* width bytes of the pointer, separated by the string */
		const u_char *p = va_arg(*ap, const u_char *);
		const char *sep = va_arg(*ap, const char *);
		int width = 16;

		if (nstars > 0)
			width = stars[0];
		else {
			const char *w = spec + 1;

			while (*w == '-' || *w == '+' || *w == ' ' ||
			    *w == '#' || *w == '0')
				w++;
			if (*w >= '1' && *w <= '9') {
				width = 0;
				while (*w >= '0' && *w <= '9')
					width = width * 10 + (*w++ - '0');
			}
		}
		for (n = 0; n < width; n++) {
			if (n > 0 && sep != NULL)
				fmtbuf_put(fb, sep, strlen(sep));
			snprintf(out, sizeof(out), "%02x", p[n]);
			fmtbuf_put(fb, out, 2);
		}
		return;
	}

#define	FMT1(arg)							\
	(nstars == 0 ? snprintf(out, sizeof(out), fmt, arg) :		\
	 nstars == 1 ? snprintf(out, sizeof(out), fmt, stars[0], arg) :	\
	 snprintf(out, sizeof(out), fmt, stars[0], stars[1], arg))

	switch (conv) {
	case 'd': case 'i': case 'u': case 'o': case 'x': case 'X':
	case 'c':
		if (lmod >= 2)
			n = FMT1(va_arg(*ap, long long));
		else if (lmod == 1)
			n = FMT1(va_arg(*ap, long));
		else
			n = FMT1(va_arg(*ap, int));
		break;
	case 'p':
		n = FMT1(va_arg(*ap, void *));
		break;
	case 's': {
		/* strings may be longer than out[] */
		const char *s = va_arg(*ap, const char *);

		if (nstars == 0 && speclen == 2) {
			if (s == NULL)
				s = "(null)";
			fmtbuf_put(fb, s, strlen(s));
			return;
		}
		n = FMT1(s);
		break;
	}
	case 'b': {
		/* NetBSD and FreeBSD %b: value, then the bit names */
		int v = va_arg(*ap, int);
		const char *bits = va_arg(*ap, const char *);

		n = snprintb(out, sizeof(out), bits, v);
		break;
	}
	case '%':
		fmtbuf_put(fb, "%", 1);
		return;
	default:
		fmtbuf_put(fb, spec, speclen);
		return;
	}
#undef FMT1
	if (n > 0)
		fmtbuf_put(fb, out, uimin((size_t)n, sizeof(out) - 1));
}

/*
 * Whether FMT has a conversion NetBSD's printf does not know: %D, or
 * %b (FreeBSD's bit names; NetBSD has snprintb() instead).
 */
static bool
fmt_needs_compat(const char *fmt)
{
	const char *p = fmt;

	while ((p = strchr(p, '%')) != NULL) {
		p++;
		while (*p != '\0' && strchr("-+ #0123456789.*hljztq", *p))
			p++;
		if (*p == 'D' || *p == 'b')
			return true;
		if (*p == '\0')
			break;
		p++;
	}
	return false;
}

/* Undo ieee80211_compat.h's mappings for the formatter itself. */
#undef vsnprintf
#undef snprintf
#undef vprintf
#undef printf

int
ieee80211_compat_vsnprintf(char *buf, size_t size, const char *fmt,
    va_list ap0)
{
	struct fmtbuf fb = { .fb_buf = buf, .fb_size = size };
	const char *p, *spec;
	va_list ap;

	if (!fmt_needs_compat(fmt))	/* NetBSD's will do */
		return vsnprintf(buf, size, fmt, ap0);

	va_copy(ap, ap0);
	for (p = fmt; *p != '\0'; ) {
		if (*p != '%') {
			const char *q = strchr(p, '%');
			size_t n = q != NULL ? (size_t)(q - p) : strlen(p);

			fmtbuf_put(&fb, p, n);
			p += n;
			continue;
		}
		spec = p++;
		while (*p != '\0' && strchr("-+ #0123456789.*hljztq", *p))
			p++;
		if (*p == '\0') {
			fmtbuf_put(&fb, spec, p - spec);
			break;
		}
		p++;
		fmt_one(&fb, spec, p - spec, &ap);
	}
	va_end(ap);
	if (size > 0)
		buf[uimin(fb.fb_len, size - 1)] = '\0';
	return (int)fb.fb_len;
}

int
ieee80211_compat_snprintf(char *buf, size_t size, const char *fmt, ...)
{
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = ieee80211_compat_vsnprintf(buf, size, fmt, ap);
	va_end(ap);
	return n;
}

void
ieee80211_compat_vprintf(const char *fmt, va_list ap)
{
	char buf[256];

	if (!fmt_needs_compat(fmt)) {
		vprintf(fmt, ap);
		return;
	}
	ieee80211_compat_vsnprintf(buf, sizeof(buf), fmt, ap);
	printf("%s", buf);
}

void
ieee80211_compat_printf(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	ieee80211_compat_vprintf(fmt, ap);
	va_end(ap);
}

#undef	sbuf_printf

int
ieee80211_compat_sbuf_printf(struct sbuf *sb, const char *fmt, ...)
{
	char buf[256];
	va_list ap;
	int n;

	va_start(ap, fmt);
	if (!fmt_needs_compat(fmt)) {
		n = sbuf_vprintf(sb, fmt, ap);
		va_end(ap);
		return n;
	}
	ieee80211_compat_vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	return sbuf_cat(sb, buf);
}

/* ---------------------------------------------------------------- */
/* Start-up                                                         */
/* ---------------------------------------------------------------- */

__link_set_decl(ieee80211_sysinit, struct ieee80211_sysinit);
__link_set_decl(ieee80211_modules, struct ieee80211_module);

/*
 * Run the SYSINITs in (subsystem, order) order, register the stack's
 * parts and create its sysctl nodes.  Called once, before the first
 * device attaches.
 */
void
ieee80211_compat_init(void)
{
	struct ieee80211_sysinit * const *sip;
	const struct ieee80211_sysinit *si, *next, *last;
	struct ieee80211_module * const *mp;


	/* Selection by (subsystem, order); link sets are small. */
	last = NULL;
	for (;;) {
		next = NULL;
		__link_set_foreach(sip, ieee80211_sysinit) {
			si = *sip;
			if (last != NULL &&
			    (si->si_subsystem < last->si_subsystem ||
			    (si->si_subsystem == last->si_subsystem &&
			     (si->si_order < last->si_order ||
			      (si->si_order == last->si_order && si <= last)))))
				continue;
			if (next == NULL ||
			    si->si_subsystem < next->si_subsystem ||
			    (si->si_subsystem == next->si_subsystem &&
			     (si->si_order < next->si_order ||
			      (si->si_order == next->si_order && si < next))))
				next = si;
		}
		if (next == NULL)
			break;
		(*next->si_func)(next->si_arg);
		last = next;
	}

	__link_set_foreach(mp, ieee80211_modules)
		(*(*mp)->im_event)(MODULE_CMD_INIT);

	ieee80211_compat_sysctl_init();
}
