/*-
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Netlink sockets for Linux programs: addresses (port numbers), the
 * framing of requests and replies, acknowledgements and dumps.  What the
 * requests mean is the business of a protocol family (linux_rtnetlink.c).
 *
 * The sockets are ordinary sockets of a protocol that no domain has
 * registered, so only the Linux socket() makes them; once made, they can
 * be passed on like any other, and the module stays loaded while one
 * exists.
 *
 * A request is answered before the send returns.  The replies of a dump
 * are built all at once, as a snapshot, and moved into the receive buffer
 * as the program makes room, so that no list in the kernel is held across
 * a system call.  There is one dump in progress per socket.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/domain.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/kauth.h>
#include <sys/kmem.h>
#include <sys/mbuf.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/protosw.h>
#include <sys/queue.h>
#include <sys/socket.h>
#include <sys/signalvar.h>
#include <sys/socketvar.h>
#include <sys/stat.h>
#include <sys/syscallargs.h>

#include <compat/linux/common/linux_types.h>
#include <compat/linux/common/linux_errno.h>
#include <compat/linux/common/linux_netlink.h>

/*
 * What the replies not yet read may take, on all sockets together and on
 * those of one user.
 */
#define	NL_MAXPENDING	(64UL * 1024 * 1024)
#define	NL_USERPENDING	(16UL * 1024 * 1024)

/* The smallest buffers: a chunk of a dump and an error must fit. */
#define	NL_MINSNDBUF	4608
#define	NL_MINRCVBUF	8192
/* Room left beside the chunks of a dump, for errors. */
#define	NL_RCVRESERVE	1024

#define	NL_SNDSPACE	(64 * 1024)
#define	NL_RCVSPACE	(128 * 1024)

/* The request was answered by a dump: no acknowledgement follows. */
#define	NL_NOACK	(-1)

struct nl_user {
	LIST_ENTRY(nl_user)	nu_entry;
	uid_t			nu_uid;
	u_int			nu_sockets;
	volatile unsigned long	nu_pending;
};

struct nl_chunk {
	SIMPLEQ_ENTRY(nl_chunk)	c_entry;
	struct nl_user		*c_user;	/* who it counts against */
	size_t			c_len;
	uint8_t			c_data[LINUX_NL_CHUNK];
};

SIMPLEQ_HEAD(nl_chunkq, nl_chunk);

struct nl_writer {
	struct nl_chunkq	w_chunks;
	struct nl_user		*w_user;
	uint32_t		w_seq;
	uint32_t		w_port;
	uint16_t		w_flags;
	int			w_error;
	bool			w_new_datagram;	/* for the next message */
	size_t			w_len;		/* of the message being built */
	uint8_t			w_msg[LINUX_NL_MSGMAX] __aligned(4);
};

struct nl_pcb {
	LIST_ENTRY(nl_pcb)	np_entry;	/* while it has a port */
	struct nl_user		*np_user;	/* who opened it */
	uint32_t		np_port;	/* 0: none yet */
	const struct nl_family	*np_family;
	bool			np_cap_ack;
	bool			np_ext_ack;
	bool			np_strict;
	struct nl_chunkq	np_dump;	/* not yet received */
};

static LIST_HEAD(, nl_pcb) nl_ports = LIST_HEAD_INITIALIZER(nl_ports);
static LIST_HEAD(, nl_user) nl_users = LIST_HEAD_INITIALIZER(nl_users);
static kmutex_t nl_lock;			/* nl_ports, nl_users */
static volatile unsigned long nl_pending;

static const struct nl_family * const nl_families[] = {
	&linux_rtnetlink_family,
};

static void	nl_push(struct socket *);

/*
 * Chunks.
 */

static struct nl_user *
nl_user_get(uid_t uid)
{
	struct nl_user *nu, *new;

	new = kmem_zalloc(sizeof(*new), KM_SLEEP);
	new->nu_uid = uid;

	mutex_enter(&nl_lock);
	LIST_FOREACH(nu, &nl_users, nu_entry) {
		if (nu->nu_uid == uid)
			break;
	}
	if (nu == NULL) {
		nu = new;
		new = NULL;
		LIST_INSERT_HEAD(&nl_users, nu, nu_entry);
	}
	nu->nu_sockets++;
	mutex_exit(&nl_lock);

	if (new != NULL)
		kmem_free(new, sizeof(*new));
	return nu;
}

static void
nl_user_put(struct nl_user *nu)
{
	bool last;

	mutex_enter(&nl_lock);
	last = --nu->nu_sockets == 0;
	if (last)
		LIST_REMOVE(nu, nu_entry);
	mutex_exit(&nl_lock);

	if (last) {
		KASSERT(nu->nu_pending == 0);
		kmem_free(nu, sizeof(*nu));
	}
}

static struct nl_chunk *
nl_chunk_alloc(struct nl_user *nu)
{
	struct nl_chunk *c;

	if (atomic_add_long_nv(&nu->nu_pending, sizeof(*c)) > NL_USERPENDING) {
		atomic_add_long(&nu->nu_pending, -(long)sizeof(*c));
		return NULL;
	}
	if (atomic_add_long_nv(&nl_pending, sizeof(*c)) > NL_MAXPENDING) {
		atomic_add_long(&nl_pending, -(long)sizeof(*c));
		atomic_add_long(&nu->nu_pending, -(long)sizeof(*c));
		return NULL;
	}
	c = kmem_zalloc(sizeof(*c), KM_SLEEP);
	c->c_user = nu;
	return c;
}

static void
nl_chunk_free(struct nl_chunk *c)
{

	atomic_add_long(&c->c_user->nu_pending, -(long)sizeof(*c));
	kmem_free(c, sizeof(*c));
	atomic_add_long(&nl_pending, -(long)sizeof(*c));
}

static void
nl_chunkq_drain(struct nl_chunkq *q)
{
	struct nl_chunk *c;

	while ((c = SIMPLEQ_FIRST(q)) != NULL) {
		SIMPLEQ_REMOVE_HEAD(q, c_entry);
		nl_chunk_free(c);
	}
}

/*
 * Writing messages.
 */

static struct nl_writer *
nl_writer_alloc(const struct nl_request *nr, const struct nl_pcb *np,
    uint16_t flags)
{
	struct nl_writer *w;

	w = kmem_zalloc(sizeof(*w), KM_SLEEP);
	SIMPLEQ_INIT(&w->w_chunks);
	w->w_seq = nr->nr_hdr.nlmsg_seq;
	w->w_port = np->np_port;
	w->w_flags = flags;
	w->w_user = np->np_user;
	return w;
}

static void
nl_writer_free(struct nl_writer *w)
{

	nl_chunkq_drain(&w->w_chunks);
	kmem_free(w, sizeof(*w));
}

/*
 * Start a message of the given type, and return its header of hdrlen
 * bytes, zeroed, for the caller to fill.
 */
void *
linux_nl_msg_begin(struct nl_writer *w, uint16_t type, size_t hdrlen)
{
	struct linux_nlmsghdr *h = (void *)w->w_msg;

	w->w_len = LINUX_NL_HDRLEN + LINUX_NL_ALIGN(hdrlen);
	KASSERT(w->w_len <= sizeof(w->w_msg));
	memset(w->w_msg, 0, w->w_len);
	h->nlmsg_type = type;
	h->nlmsg_flags = w->w_flags;
	h->nlmsg_seq = w->w_seq;
	h->nlmsg_pid = w->w_port;
	return w->w_msg + LINUX_NL_HDRLEN;
}

void
linux_nl_msg_end(struct nl_writer *w)
{
	struct linux_nlmsghdr *h = (void *)w->w_msg;
	struct nl_chunk *c;

	if (w->w_error != 0)
		return;
	h->nlmsg_len = w->w_len;
	c = SIMPLEQ_EMPTY(&w->w_chunks) ? NULL :
	    SIMPLEQ_LAST(&w->w_chunks, nl_chunk, c_entry);
	if (c == NULL || w->w_new_datagram ||
	    c->c_len + w->w_len > sizeof(c->c_data)) {
		w->w_new_datagram = false;
		c = nl_chunk_alloc(w->w_user);
		if (c == NULL) {
			w->w_error = ENOBUFS;
			return;
		}
		SIMPLEQ_INSERT_TAIL(&w->w_chunks, c, c_entry);
	}
	memcpy(c->c_data + c->c_len, w->w_msg, w->w_len);
	c->c_len += LINUX_NL_ALIGN(w->w_len);
}

/*
 * Add an attribute to the message, and return where its value went.  With
 * no data the value is zeroed.
 */
void *
linux_nl_attr(struct nl_writer *w, uint16_t type, const void *data, size_t len)
{
	struct linux_nlattr *nla = (void *)(w->w_msg + w->w_len);
	const size_t need = LINUX_NL_ALIGN(LINUX_NLA_HDRLEN + len);

	if (w->w_len + need > sizeof(w->w_msg)) {
		w->w_error = EMSGSIZE;
		return NULL;
	}
	memset(nla, 0, need);
	nla->nla_len = LINUX_NLA_HDRLEN + len;
	nla->nla_type = type;
	if (data != NULL)
		memcpy(nla + 1, data, len);
	w->w_len += need;
	return nla + 1;
}

void
linux_nl_attr_u8(struct nl_writer *w, uint16_t type, uint8_t v)
{

	linux_nl_attr(w, type, &v, sizeof(v));
}

void
linux_nl_attr_u32(struct nl_writer *w, uint16_t type, uint32_t v)
{

	linux_nl_attr(w, type, &v, sizeof(v));
}

void
linux_nl_attr_str(struct nl_writer *w, uint16_t type, const char *s)
{

	linux_nl_attr(w, type, s, strlen(s) + 1);
}

/* An attribute made of attributes: add them, then end it. */
size_t
linux_nl_nest_begin(struct nl_writer *w, uint16_t type)
{
	const size_t off = w->w_len;

	linux_nl_attr(w, type, NULL, 0);
	return off;
}

void
linux_nl_nest_end(struct nl_writer *w, size_t off)
{
	struct linux_nlattr *nla = (void *)(w->w_msg + off);

	if (w->w_error == 0)
		nla->nla_len = w->w_len - off;
}

/* The messages from here on are what was left after filtering. */
void
linux_nl_filtered(struct nl_writer *w)
{

	w->w_flags |= LINUX_NLM_F_DUMP_FILTERED;
}

/*
 * Reading requests.
 */

int
linux_nl_parse(const struct nl_request *nr, size_t hdrlen,
    const struct linux_nlattr **tb, size_t ntb)
{
	const struct linux_nlattr *nla;
	size_t off, type;

	memset(tb, 0, ntb * sizeof(*tb));
	for (off = LINUX_NL_ALIGN(hdrlen);
	    off + LINUX_NLA_HDRLEN <= nr->nr_datalen;
	    off += LINUX_NL_ALIGN(nla->nla_len)) {
		nla = (const void *)(nr->nr_data + off);
		if (nla->nla_len < LINUX_NLA_HDRLEN ||
		    nla->nla_len > nr->nr_datalen - off)
			return EINVAL;
		type = nla->nla_type & LINUX_NLA_TYPE_MASK;
		if (type < ntb)
			tb[type] = nla;
	}
	return 0;
}

const void *
linux_nla_data(const struct linux_nlattr *nla)
{

	return nla + 1;
}

size_t
linux_nla_len(const struct linux_nlattr *nla)
{

	return nla->nla_len - LINUX_NLA_HDRLEN;
}

uint32_t
linux_nla_u32(const struct linux_nlattr *nla)
{
	uint32_t v = 0;

	memcpy(&v, nla + 1, MIN(sizeof(v), linux_nla_len(nla)));
	return v;
}

/*
 * Delivery.
 */

static struct mbuf *
nl_mbuf(const void *data, size_t len)
{
	struct mbuf *top = NULL, *m, **mp = &top;
	size_t off = 0, n;

	while (off < len) {
		if (top == NULL)
			MGETHDR(m, M_DONTWAIT, MT_DATA);
		else
			MGET(m, M_DONTWAIT, MT_DATA);
		if (m == NULL)
			goto fail;
		*mp = m;
		mp = &m->m_next;
		if (len - off > (top == m ? MHLEN : MLEN)) {
			MCLGET(m, M_DONTWAIT);
			if ((m->m_flags & M_EXT) == 0)
				goto fail;
		}
		n = MIN(len - off, (size_t)M_TRAILINGSPACE(m));
		memcpy(mtod(m, void *), (const uint8_t *)data + off, n);
		m->m_len = n;
		off += n;
	}
	if (top != NULL)
		top->m_pkthdr.len = len;
	return top;
fail:
	m_freem(top);
	return NULL;
}

static void
nl_kernel_address(struct linux_sockaddr_lnl *snl, uint32_t port)
{

	memset(snl, 0, sizeof(*snl));
	snl->nl_len = sizeof(*snl);
	snl->nl_family = AF_LINUX_NETLINK;
	snl->nl_pid = port;
}

/* Put a datagram from the kernel into the receive buffer. */
static bool
nl_append(struct socket *so, const void *data, size_t len)
{
	struct linux_sockaddr_lnl from;
	struct mbuf *m;

	KASSERT(solocked(so));

	nl_kernel_address(&from, 0);
	m = nl_mbuf(data, len);
	if (m == NULL)
		return false;
	if (sbappendaddr(&so->so_rcv, (struct sockaddr *)&from, m, NULL) == 0) {
		m_freem(m);
		return false;
	}
	sorwakeup(so);
	return true;
}

/* A reply that finds no room is lost, and the program is told. */
static void
nl_overrun(struct socket *so)
{

	KASSERT(solocked(so));

	so->so_rerror = ENOBUFS;
	sorwakeup(so);
}

/* Move as much of the dump as there is room for into the receive buffer. */
static void
nl_push(struct socket *so)
{
	struct nl_pcb *np = so->so_pcb;
	struct nl_chunk *c;

	KASSERT(solocked(so));

	while ((c = SIMPLEQ_FIRST(&np->np_dump)) != NULL) {
		if (so->so_rcv.sb_cc != 0 && sbspace(&so->so_rcv) <
		    (long)(c->c_len + NL_RCVRESERVE))
			break;
		if (!nl_append(so, c->c_data, c->c_len)) {
			/*
			 * The next receive tries again, unless there will
			 * be none.
			 */
			if (so->so_rcv.sb_cc == 0) {
				nl_chunkq_drain(&np->np_dump);
				nl_overrun(so);
			}
			break;
		}
		SIMPLEQ_REMOVE_HEAD(&np->np_dump, c_entry);
		nl_chunk_free(c);
	}
}

/* Deliver the messages of a writer outside the order of a dump. */
static void
nl_deliver(struct socket *so, struct nl_writer *w)
{
	struct nl_chunk *c;

	solock(so);
	SIMPLEQ_FOREACH(c, &w->w_chunks, c_entry) {
		if (!nl_append(so, c->c_data, c->c_len)) {
			nl_overrun(so);
			break;
		}
	}
	sounlock(so);
}

static int32_t
nl_linux_errno(int error)
{

	if (error == 0)
		return 0;
	if (error < 0 || error > ELAST)
		error = EINVAL;
	return -abs(native_to_linux_errno[error]);
}

/* NLMSG_ERROR: an acknowledgement if error is zero. */
static void
nl_ack(struct socket *so, const struct nl_pcb *np, const uint8_t *req,
    const struct linux_nlmsghdr *rh, int error)
{
	struct linux_nlmsghdr *h;
	const bool capped = error == 0 || np->np_cap_ack ||
	    rh->nlmsg_len > LINUX_NL_MAXECHO;
	const size_t echo = capped ? LINUX_NL_HDRLEN : rh->nlmsg_len;
	const size_t len = LINUX_NL_HDRLEN + sizeof(int32_t) +
	    LINUX_NL_ALIGN(echo);
	const int32_t lerror = nl_linux_errno(error);
	uint8_t *buf;

	buf = kmem_zalloc(len, KM_SLEEP);
	h = (void *)buf;
	h->nlmsg_len = len;
	h->nlmsg_type = LINUX_NLMSG_ERROR;
	h->nlmsg_flags = capped ? LINUX_NLM_F_CAPPED : 0;
	h->nlmsg_seq = rh->nlmsg_seq;
	h->nlmsg_pid = np->np_port;
	memcpy(buf + LINUX_NL_HDRLEN, &lerror, sizeof(lerror));
	memcpy(buf + LINUX_NL_HDRLEN + sizeof(lerror), req, echo);

	solock(so);
	if (!nl_append(so, buf, len))
		nl_overrun(so);
	sounlock(so);
	kmem_free(buf, len);
}

/*
 * Requests.
 */

static const struct nl_handler *
nl_handler_find(const struct nl_family *nf, uint16_t type)
{
	size_t i;

	for (i = 0; i < nf->nf_nhandlers; i++) {
		if (nf->nf_handlers[i].nh_type == type)
			return &nf->nf_handlers[i];
	}
	return NULL;
}

static int
nl_dump(struct socket *so, struct nl_pcb *np, const struct nl_handler *nh,
    struct nl_request *nr)
{
	struct nl_writer *w;
	struct nl_chunk *c;
	int32_t lerror;
	int32_t *done;
	bool busy;
	int error;

	/* Only we add to the dump, and one sender at a time. */
	solock(so);
	busy = !SIMPLEQ_EMPTY(&np->np_dump);
	sounlock(so);
	if (busy)
		return EBUSY;

	w = nl_writer_alloc(nr, np, LINUX_NLM_F_MULTI);
	nr->nr_writer = w;
	error = (*nh->nh_dump)(nr);
	if (error == 0)
		error = w->w_error;

	/* The end of the dump carries what went wrong, if anything. */
	w->w_error = 0;
	lerror = nl_linux_errno(error);
	/*
	 * Programs look for DONE at the head of a datagram only, as Linux
	 * sends it apart from the objects of the older dumps.
	 */
	w->w_new_datagram = true;
	done = linux_nl_msg_begin(w, LINUX_NLMSG_DONE, sizeof(*done));
	*done = lerror;
	linux_nl_msg_end(w);

	solock(so);
	if (w->w_error != 0)
		nl_overrun(so);
	else {
		while ((c = SIMPLEQ_FIRST(&w->w_chunks)) != NULL) {
			SIMPLEQ_REMOVE_HEAD(&w->w_chunks, c_entry);
			SIMPLEQ_INSERT_TAIL(&np->np_dump, c, c_entry);
		}
		nl_push(so);
	}
	sounlock(so);
	nl_writer_free(w);
	return NL_NOACK;
}

static int
nl_request(struct socket *so, struct nl_pcb *np, struct nl_request *nr)
{
	const struct nl_family *nf = np->np_family;
	const uint16_t type = nr->nr_hdr.nlmsg_type;
	const struct nl_handler *nh;
	struct nl_writer *w;
	int error;

	if (type > nf->nf_maxtype)
		return EOPNOTSUPP;
	/* Without so much as a family there is nothing to do. */
	if (nr->nr_datalen == 0)
		return 0;
	nr->nr_family = nr->nr_data[0];

	/*
	 * Types come in fours: new, delete, get and set.  Only getting is
	 * possible here, and changing is not for everybody anyway: both
	 * whoever opened the socket and whoever sends must be privileged.
	 */
	if (((type - LINUX_NLMSG_MIN_TYPE) & 3) != 2) {
		if (kauth_authorize_generic(so->so_cred,
		    KAUTH_GENERIC_ISSUSER, NULL) != 0 ||
		    kauth_authorize_generic(nr->nr_lwp->l_cred,
		    KAUTH_GENERIC_ISSUSER, NULL) != 0)
			return EPERM;
		return EOPNOTSUPP;
	}

	nh = nl_handler_find(nf, type);
	if (nh == NULL)
		return EOPNOTSUPP;

	if ((nr->nr_hdr.nlmsg_flags & LINUX_NLM_F_DUMP) != 0) {
		if (nh->nh_dump == NULL)
			return EOPNOTSUPP;
		return nl_dump(so, np, nh, nr);
	}

	if (nh->nh_get == NULL)
		return EOPNOTSUPP;
	w = nl_writer_alloc(nr, np, 0);
	nr->nr_writer = w;
	error = (*nh->nh_get)(nr);
	if (error == 0)
		error = w->w_error;
	if (error == 0)
		nl_deliver(so, w);
	nl_writer_free(w);
	return error;
}

/* The messages of one datagram from a program, in turn. */
static void
nl_input(struct socket *so, struct nl_pcb *np, const uint8_t *buf, size_t len,
    struct lwp *l)
{
	struct nl_request nr;
	size_t off;
	int error;

	for (off = 0; off < len && len - off >= LINUX_NL_HDRLEN;
	    off += LINUX_NL_ALIGN((size_t)nr.nr_hdr.nlmsg_len)) {
		/* One datagram may ask for thousands of dumps. */
		if (off != 0) {
			preempt_point();
			if (sigispending(l, SIGKILL))
				break;
		}
		/* Nobody is left to read the answers. */
		if ((so->so_state & SS_CANTRCVMORE) != 0)
			break;
		memset(&nr, 0, sizeof(nr));
		memcpy(&nr.nr_hdr, buf + off, sizeof(nr.nr_hdr));
		if (nr.nr_hdr.nlmsg_len < LINUX_NL_HDRLEN ||
		    nr.nr_hdr.nlmsg_len > len - off)
			break;
		nr.nr_data = buf + off + LINUX_NL_HDRLEN;
		nr.nr_datalen = nr.nr_hdr.nlmsg_len - LINUX_NL_HDRLEN;
		nr.nr_strict = np->np_strict;
		nr.nr_lwp = l;

		/* Types below the first are netlink's own. */
		error = 0;
		if ((nr.nr_hdr.nlmsg_flags & LINUX_NLM_F_REQUEST) != 0 &&
		    nr.nr_hdr.nlmsg_type >= LINUX_NLMSG_MIN_TYPE)
			error = nl_request(so, np, &nr);

		if (error != NL_NOACK && (error != 0 ||
		    (nr.nr_hdr.nlmsg_flags & LINUX_NLM_F_ACK) != 0))
			nl_ack(so, np, buf + off, &nr.nr_hdr, error);
	}
}

/*
 * Ports.
 */

static struct nl_pcb *
nl_port_lookup(uint32_t port)
{
	struct nl_pcb *np;

	KASSERT(mutex_owned(&nl_lock));

	LIST_FOREACH(np, &nl_ports, np_entry) {
		if (np->np_port == port)
			break;
	}
	return np;
}

/*
 * Give the socket the port asked for, or with 0 a free one: the process
 * id if it is free, else one from the top of the range.
 */
static int
nl_port_bind(struct nl_pcb *np, uint32_t port, struct lwp *l)
{
	static uint32_t next = (uint32_t)-4096;
	int error = 0;

	mutex_enter(&nl_lock);
	if (port == 0) {
		port = l->l_proc->p_pid;
		while (port == 0 || nl_port_lookup(port) != NULL)
			port = next--;
	} else if (nl_port_lookup(port) != NULL)
		error = EADDRINUSE;
	if (error == 0) {
		np->np_port = port;
		LIST_INSERT_HEAD(&nl_ports, np, np_entry);
	}
	mutex_exit(&nl_lock);
	return error;
}

/* A destination or subscription a program names. */
static int
nl_check_peer(const struct sockaddr *nam)
{
	const struct linux_sockaddr_lnl *snl = (const void *)nam;

	if (nam->sa_len < sizeof(*snl))
		return EINVAL;
	/* The kernel is the only one to talk to. */
	if (snl->nl_pid != 0)
		return ECONNREFUSED;
	/*
	 * There are no notifications yet: refuse a subscription rather
	 * than leave the program waiting for them.
	 */
	if (snl->nl_groups != 0)
		return EOPNOTSUPP;
	return 0;
}

/*
 * The protocol.
 */

static int
nl_attach(struct socket *so, int proto)
{
	struct nl_pcb *np;
	size_t i;
	int error;

	KASSERT(so->so_pcb == NULL);
	KASSERT(so->so_lock == NULL);

	np = kmem_zalloc(sizeof(*np), KM_SLEEP);
	SIMPLEQ_INIT(&np->np_dump);
	for (i = 0; i < __arraycount(nl_families); i++) {
		if (nl_families[i]->nf_protocol == proto)
			np->np_family = nl_families[i];
	}

	/* so_cred is not set yet. */
	np->np_user = nl_user_get(kauth_cred_geteuid(curlwp->l_cred));

	so->so_lock = mutex_obj_alloc(MUTEX_DEFAULT, IPL_NONE);
	solock(so);

	if (np->np_family == NULL)
		error = EPROTONOSUPPORT;
	else
		error = soreserve(so, NL_SNDSPACE, NL_RCVSPACE);
	if (error != 0) {
		nl_user_put(np->np_user);
		kmem_free(np, sizeof(*np));
		return error;
	}
	so->so_pcb = np;
	/* The kernel is always there to be sent to. */
	soisconnected(so);
	return 0;
}

static void
nl_detach(struct socket *so)
{
	struct nl_pcb *np = so->so_pcb;

	KASSERT(solocked(so));

	if (np->np_port != 0) {
		mutex_enter(&nl_lock);
		LIST_REMOVE(np, np_entry);
		mutex_exit(&nl_lock);
	}
	nl_chunkq_drain(&np->np_dump);
	nl_user_put(np->np_user);
	so->so_pcb = NULL;
	kmem_free(np, sizeof(*np));
}

static int
nl_accept(struct socket *so, struct sockaddr *nam)
{

	return EOPNOTSUPP;
}

static int
nl_bind(struct socket *so, struct sockaddr *nam, struct lwp *l)
{
	const struct linux_sockaddr_lnl *snl = (const void *)nam;
	struct nl_pcb *np = so->so_pcb;

	KASSERT(solocked(so));

	if (nam->sa_len < sizeof(*snl))
		return EINVAL;
	if (snl->nl_groups != 0)
		return EOPNOTSUPP;
	if (np->np_port != 0)
		return snl->nl_pid == np->np_port ? 0 : EINVAL;
	return nl_port_bind(np, snl->nl_pid, l);
}

static int
nl_listen(struct socket *so, struct lwp *l)
{

	return EOPNOTSUPP;
}

static int
nl_connect(struct socket *so, struct sockaddr *nam, struct lwp *l)
{

	/* The kernel stays the peer, whatever is asked for. */
	soisconnected(so);
	return nl_check_peer(nam);
}

static int
nl_connect2(struct socket *so, struct socket *so2)
{

	return EOPNOTSUPP;
}

static int
nl_disconnect(struct socket *so)
{

	/* With SO_LINGER, soclose() waits for this. */
	so->so_state &= ~SS_ISCONNECTED;
	return 0;
}

static int
nl_shutdown(struct socket *so)
{

	socantsendmore(so);
	return 0;
}

static int
nl_abort(struct socket *so)
{

	return EOPNOTSUPP;
}

static int
nl_ioctl(struct socket *so, u_long cmd, void *data, struct ifnet *ifp)
{

	return EOPNOTSUPP;
}

static int
nl_stat(struct socket *so, struct stat *ub)
{

	ub->st_blksize = so->so_snd.sb_hiwat;
	return 0;
}

static int
nl_peeraddr(struct socket *so, struct sockaddr *nam)
{

	nl_kernel_address((void *)nam, 0);
	return 0;
}

static int
nl_sockaddr(struct socket *so, struct sockaddr *nam)
{
	const struct nl_pcb *np = so->so_pcb;

	nl_kernel_address((void *)nam, np->np_port);
	return 0;
}

static int
nl_rcvd(struct socket *so, int flags, struct lwp *l)
{

	nl_push(so);
	return 0;
}

static int
nl_recvoob(struct socket *so, struct mbuf *m, int flags)
{

	return EOPNOTSUPP;
}

static int
nl_send(struct socket *so, struct mbuf *m, struct sockaddr *nam,
    struct mbuf *control, struct lwp *l)
{
	struct nl_pcb *np = so->so_pcb;
	size_t len;
	uint8_t *buf;
	int error = 0;

	KASSERT(solocked(so));

	/* Credentials and the like say nothing the kernel does not know. */
	m_freem(control);

	len = m == NULL ? 0 : m_length(m);
	if (nam != NULL)
		error = nl_check_peer(nam);
	if (error == 0 && len == 0)
		error = ENODATA;
	if (error == 0 && len > so->so_snd.sb_hiwat)
		error = EMSGSIZE;
	if (error == 0 && np->np_port == 0)
		error = nl_port_bind(np, 0, l);
	if (error != 0) {
		m_freem(m);
		return error;
	}

	/*
	 * Answering sleeps and takes locks of the interfaces and routes,
	 * so the socket is not locked for it.  The lock on the send
	 * buffer keeps other senders out.
	 */
	sounlock(so);
	buf = kmem_alloc(len, KM_SLEEP);
	m_copydata(m, 0, len, buf);
	m_freem(m);
	nl_input(so, np, buf, len, l);
	kmem_free(buf, len);
	solock(so);
	return 0;
}

static int
nl_sendoob(struct socket *so, struct mbuf *m, struct mbuf *control)
{

	m_freem(m);
	m_freem(control);
	return EOPNOTSUPP;
}

static int
nl_purgeif(struct socket *so, struct ifnet *ifp)
{

	return EOPNOTSUPP;
}

static const struct pr_usrreqs nl_usrreqs = {
	.pr_attach	= nl_attach,
	.pr_detach	= nl_detach,
	.pr_accept	= nl_accept,
	.pr_bind	= nl_bind,
	.pr_listen	= nl_listen,
	.pr_connect	= nl_connect,
	.pr_connect2	= nl_connect2,
	.pr_disconnect	= nl_disconnect,
	.pr_shutdown	= nl_shutdown,
	.pr_abort	= nl_abort,
	.pr_ioctl	= nl_ioctl,
	.pr_stat	= nl_stat,
	.pr_peeraddr	= nl_peeraddr,
	.pr_sockaddr	= nl_sockaddr,
	.pr_rcvd	= nl_rcvd,
	.pr_recvoob	= nl_recvoob,
	.pr_send	= nl_send,
	.pr_sendoob	= nl_sendoob,
	.pr_purgeif	= nl_purgeif,
};

static struct domain nl_domain = {
	.dom_family	= AF_LINUX_NETLINK,
	.dom_name	= "linux_netlink",
};

#define	NL_PROTOSW(type)						\
	{								\
		.prc_protosw = {					\
			.pr_type = (type),				\
			.pr_domain = &nl_domain,			\
			.pr_protocol = LINUX_NETLINK_ROUTE,		\
			.pr_flags = PR_ATOMIC | PR_ADDR |		\
			    PR_WANTRCVD | PR_COUNTED,			\
			.pr_usrreqs = &nl_usrreqs,			\
		},							\
	}

static struct protosw_counted nl_protosw[] = {
	NL_PROTOSW(SOCK_RAW),
	NL_PROTOSW(SOCK_DGRAM),
};

/*
 * For the module.
 */

void
linux_netlink_init(void)
{

	mutex_init(&nl_lock, MUTEX_DEFAULT, IPL_NONE);
}

/*
 * Fails while a socket exists.  The caller has made sure that no Linux
 * program can make another.
 */
int
linux_netlink_fini(void)
{
	size_t i;

	for (i = 0; i < __arraycount(nl_protosw); i++) {
		if (atomic_load_acquire(&nl_protosw[i].prc_nsockets) != 0)
			return EBUSY;
	}
	KASSERT(LIST_EMPTY(&nl_ports));
	KASSERT(LIST_EMPTY(&nl_users));
	KASSERT(nl_pending == 0);
	mutex_destroy(&nl_lock);
	return 0;
}

/*
 * For the system calls.
 */

bool
linux_netlink_so_p(const struct socket *so)
{

	return so->so_proto->pr_domain == &nl_domain;
}

bool
linux_netlink_fd_p(int fd)
{
	struct socket *so;
	bool rv;

	if (fd_getsock(fd, &so) != 0)
		return false;
	rv = linux_netlink_so_p(so);
	fd_putfile(fd);
	return rv;
}

/* socket(AF_NETLINK, type, protocol); type has our flag bits. */
int
linux_netlink_socket(struct lwp *l, int type, int protocol, register_t *retval)
{
	const int base = type & ~SOCK_FLAGS_MASK;
	const struct protosw *prp;
	file_t *fp;
	size_t i;
	int error, fd;

	if (base != SOCK_RAW && base != SOCK_DGRAM)
		return ESOCKTNOSUPPORT;
	for (i = 0; i < __arraycount(nl_families); i++) {
		if (nl_families[i]->nf_protocol == protocol)
			break;
	}
	if (i == __arraycount(nl_families))
		return EPROTONOSUPPORT;
	prp = &nl_protosw[base == SOCK_RAW ? 0 : 1].prc_protosw;

	/* It takes the privileges a routing socket takes. */
	error = fsocreate_proto(PF_ROUTE, prp, NULL, type, protocol, &fd, &fp);
	if (error != 0)
		return error;
	fd_affix(l->l_proc, fp, fd);
	*retval = fd;
	return 0;
}

int
linux_netlink_setsockopt(struct lwp *l, int fd, int name, const void *uval,
    unsigned int len)
{
	struct socket *so;
	struct nl_pcb *np;
	int error, val;

	if (len < sizeof(val))
		return EINVAL;
	error = copyin(uval, &val, sizeof(val));
	if (error != 0)
		return error;
	if ((error = fd_getsock(fd, &so)) != 0)
		return error;
	/* Another thread may have put something else there by now. */
	if (!linux_netlink_so_p(so)) {
		fd_putfile(fd);
		return ENOPROTOOPT;
	}

	solock(so);
	np = so->so_pcb;
	switch (name) {
	case LINUX_NETLINK_ADD_MEMBERSHIP:
	case LINUX_NETLINK_DROP_MEMBERSHIP:
		error = EOPNOTSUPP;
		break;
	case LINUX_NETLINK_CAP_ACK:
		np->np_cap_ack = val != 0;
		break;
	case LINUX_NETLINK_EXT_ACK:
		/* There is nothing to add to our errors. */
		np->np_ext_ack = val != 0;
		break;
	case LINUX_NETLINK_GET_STRICT_CHK:
		np->np_strict = val != 0;
		break;
	default:
		error = ENOPROTOOPT;
		break;
	}
	sounlock(so);
	fd_putfile(fd);
	return error;
}

int
linux_netlink_getsockopt(struct lwp *l, int fd, int name, void *uval,
    int *ulen)
{
	struct socket *so;
	const struct nl_pcb *np;
	int error, val = 0, len;

	error = copyin(ulen, &len, sizeof(len));
	if (error != 0)
		return error;
	if (len < 0)
		return EINVAL;
	if ((error = fd_getsock(fd, &so)) != 0)
		return error;
	if (!linux_netlink_so_p(so)) {
		fd_putfile(fd);
		return ENOPROTOOPT;
	}

	solock(so);
	np = so->so_pcb;
	switch (name) {
	case LINUX_NETLINK_CAP_ACK:
		val = np->np_cap_ack;
		break;
	case LINUX_NETLINK_EXT_ACK:
		val = np->np_ext_ack;
		break;
	case LINUX_NETLINK_GET_STRICT_CHK:
		val = np->np_strict;
		break;
	default:
		error = ENOPROTOOPT;
		break;
	}
	sounlock(so);
	fd_putfile(fd);
	if (error != 0)
		return error;

	len = MIN(len, (int)sizeof(val));
	error = copyout(&val, uval, len);
	if (error == 0)
		error = copyout(&len, ulen, sizeof(len));
	return error;
}

/*
 * SO_SNDBUF and SO_RCVBUF: Linux takes any size and uses the nearest it
 * allows, and programs count on that.
 */
int
linux_netlink_setbuf(struct lwp *l, int fd, int name, const void *uval,
    unsigned int len)
{
	const u_quad_t max = (u_quad_t)sb_max * MCLBYTES / (MSIZE + MCLBYTES);
	struct socket *so;
	int error, val;

	if (len < sizeof(val))
		return EINVAL;
	error = copyin(uval, &val, sizeof(val));
	if (error != 0)
		return error;
	val = MAX(val, name == SO_SNDBUF ? NL_MINSNDBUF : NL_MINRCVBUF);
	val = MIN((u_quad_t)val, max);

	if ((error = fd_getsock(fd, &so)) != 0)
		return error;
	error = so_setsockopt(l, so, SOL_SOCKET, name, &val, sizeof(val));
	fd_putfile(fd);
	return error;
}

/*
 * recvmsg() with MSG_TRUNC returns the length of the datagram, however
 * little of it fits.  soreceive() does not say, so receive into a buffer
 * that any datagram of ours fits, and hand out what there is room for.
 */
static int
nl_recvtrunc(struct socket *so, struct msghdr *mp, struct mbuf **from,
    register_t *retval)
{
	struct iovec aiov[UIO_SMALLIOV], *iov = aiov, kiov;
	const int niov = mp->msg_iovlen;
	struct uio uio;
	size_t len, off, n;
	uint8_t *buf;
	const bool usriov = (mp->msg_flags & MSG_IOVUSRSPACE) != 0;
	int error, i, flags;

	if (usriov) {
		if ((unsigned int)niov > IOV_MAX)
			return EMSGSIZE;
		if ((unsigned int)niov > UIO_SMALLIOV)
			iov = kmem_alloc(niov * sizeof(*iov), KM_SLEEP);
		error = niov == 0 ? 0 :
		    copyin(mp->msg_iov, iov, niov * sizeof(*iov));
		if (error != 0)
			goto out;
	} else
		iov = mp->msg_iov;

	buf = kmem_alloc(LINUX_NL_MAXDGRAM, KM_SLEEP);
	kiov.iov_base = buf;
	kiov.iov_len = LINUX_NL_MAXDGRAM;
	memset(&uio, 0, sizeof(uio));
	uio.uio_iov = &kiov;
	uio.uio_iovcnt = 1;
	uio.uio_resid = LINUX_NL_MAXDGRAM;
	uio.uio_rw = UIO_READ;
	UIO_SETUP_SYSSPACE(&uio);

	flags = mp->msg_flags & MSG_USERFLAGS & ~MSG_TRUNC;
	error = (*so->so_receive)(so, from, &uio, NULL, NULL, &flags);
	len = LINUX_NL_MAXDGRAM - uio.uio_resid;

	for (i = 0, off = 0; error == 0 && i < niov && off < len; i++) {
		n = MIN(iov[i].iov_len, len - off);
		error = copyout(buf + off, iov[i].iov_base, n);
		off += n;
	}
	kmem_free(buf, LINUX_NL_MAXDGRAM);
	if (error == 0) {
		mp->msg_flags = flags | (off < len ? MSG_TRUNC : 0);
		*retval = len;
	} else {
		m_freem(*from);
		*from = NULL;
	}
out:
	if (usriov && iov != aiov)
		kmem_free(iov, niov * sizeof(*iov));
	return error;
}

/* do_sys_recvmsg_so(), and MSG_TRUNC for our sockets. */
int
linux_netlink_recvmsg_so(struct lwp *l, int s, struct socket *so,
    struct msghdr *mp, struct mbuf **from, struct mbuf **control,
    register_t *retval)
{
	int error;

	if (!linux_netlink_so_p(so))
		return do_sys_recvmsg_so(l, s, so, mp, from, control, retval);

	if ((mp->msg_flags & MSG_TRUNC) == 0) {
		error = do_sys_recvmsg_so(l, s, so, mp, from, control,
		    retval);
	} else {
		*from = NULL;
		if (control != NULL)
			*control = NULL;
		error = nl_recvtrunc(so, mp, from, retval);
	}
	/*
	 * A datagram that could not be copied out is gone, and nothing
	 * has said that there is room again: move the dump on.
	 */
	if (error != 0) {
		solock(so);
		nl_push(so);
		sounlock(so);
	}
	return error;
}

/* The same for a descriptor. */
int
linux_netlink_recvmsg(struct lwp *l, int s, struct msghdr *mp,
    struct mbuf **from, struct mbuf **control, register_t *retval)
{
	struct socket *so;
	int error;

	if ((error = fd_getsock(s, &so)) != 0)
		return error;
	error = linux_netlink_recvmsg_so(l, s, so, mp, from, control, retval);
	fd_putfile(s);
	return error;
}
