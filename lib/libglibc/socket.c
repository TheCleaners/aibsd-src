/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/* Sockets and names of hosts. */

#include "glibc.h"

#include <sys/param.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/un.h>

#include <netinet/in.h>
#include <netinet/tcp.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <compat/linux/common/linux_types.h>
#include <compat/linux/common/linux_socket.h>

/* Large enough for a path of Linux's. */
union addr {
	struct sockaddr		sa;
	struct sockaddr_un	un;
	struct sockaddr_storage	ss;
	uint16_t		lfamily;
	char			buf[256];
};

static int
to_family(int l)
{

	switch (l) {
	case LINUX_AF_UNSPEC:
		return AF_UNSPEC;
	case LINUX_AF_UNIX:
		return AF_LOCAL;
	case LINUX_AF_INET:
		return AF_INET;
	case LINUX_AF_INET6:
		return AF_INET6;
	default:
		return -1;
	}
}

static int
from_family(int f)
{

	switch (f) {
	case AF_LOCAL:
		return LINUX_AF_UNIX;
	case AF_INET:
		return LINUX_AF_INET;
	case AF_INET6:
		return LINUX_AF_INET6;
	default:
		return LINUX_AF_UNSPEC;
	}
}

/* Returns an error of ours. */
static int
to_addr(const void *l, socklen_t len, union addr *a, socklen_t *nlen)
{
	int f;

	if (len < sizeof(uint16_t) || len > sizeof(*a) - 1)
		return EINVAL;
	memset(a, 0, sizeof(*a));
	memcpy(a, l, len);
	if ((f = to_family(a->lfamily)) == -1)
		return EAFNOSUPPORT;
	if (f == AF_LOCAL) {
		/* All bytes count in the others, names that aren't files. */
		if (len > sizeof(uint16_t) && a->un.sun_path[0] != '\0') {
			len = (socklen_t)(offsetof(struct sockaddr_un,
			    sun_path) + strlen(a->un.sun_path));
			if (len > sizeof(a->un))
				return ENAMETOOLONG;
		}
	}
	a->sa.sa_len = (uint8_t)len;
	a->sa.sa_family = (sa_family_t)f;
	*nlen = len;
	return 0;
}

static void
from_addr(const union addr *a, socklen_t alen, void *l, socklen_t *len)
{
	const uint16_t f = (uint16_t)from_family(alen == 0 ? AF_UNSPEC :
	    a->sa.sa_family);
	union addr t = *a;

	if (l == NULL || len == NULL)
		return;
	if (a->sa.sa_family == AF_LOCAL && alen > 2 &&
	    (alen == 3 || a->un.sun_path[0] != '\0')) {
		/* With the zero at the end. */
		alen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) +
		    strnlen(a->un.sun_path, alen - 2) + 1);
		t.buf[alen - 1] = '\0';
		if (alen == 3)
			alen = 2;
	}
	t.lfamily = f;
	memcpy(l, &t, MIN(alen, *len));
	*len = alen;
}

static int
to_type(int l)
{
	/* Without those two it is one of the types, or an error. */
	int t = l & ~(0x80000 | 0x800);

	if (l & 0x80000)
		t |= SOCK_CLOEXEC;
	if (l & 0x800)
		t |= SOCK_NONBLOCK;
	return t;
}

GLIBC(int, socket, (int f, int type, int proto))
{

	return E(socket(to_family(f), to_type(type), proto));
}

GLIBC(int, socketpair, (int f, int type, int proto, int *fds))
{

	return E(socketpair(to_family(f), to_type(type), proto, fds));
}

#define	NAMED(name)							\
	GLIBC(int, name, (int s, const void *l, socklen_t len))		\
	{								\
		union addr a;						\
		int e;							\
									\
		if ((e = to_addr(l, len, &a, &len)) != 0) {		\
			gl_errno = gl_from_errno(e);			\
			return -1;					\
		}							\
		return E(name(s, &a.sa, len));				\
	}
NAMED(connect)

GLIBC(int, bind, (int s, const void *l, socklen_t len))
{
	union addr a;
	int e;

	if ((e = to_addr(l, len, &a, &len)) != 0) {
		gl_errno = gl_from_errno(e);
		return -1;
	}
	if (a.sa.sa_family != AF_LOCAL || len != sizeof(uint16_t))
		return E(bind(s, &a.sa, len));

	/* Only the family: a name of the system's choice, a 0 and 5 digits. */
	do {
		(void)snprintf(a.un.sun_path + 1, sizeof(a.un.sun_path) - 1,
		    "%05x", arc4random_uniform(0x100000));
		e = bind(s, &a.sa, sizeof(uint16_t) + 6);
	} while (e == -1 && errno == EADDRINUSE);
	return E(e);
}

#define	NAMES(name)							\
	GLIBC(int, name, (int s, void *l, socklen_t *len))		\
	{								\
		union addr a;						\
		socklen_t alen = sizeof(a.ss);				\
		int r;							\
									\
		memset(&a, 0, sizeof(a));				\
		if ((r = E(name(s, &a.sa, &alen))) != -1)		\
			from_addr(&a, alen, l, len);			\
		return r;						\
	}
NAMES(accept)
NAMES(getsockname)
NAMES(getpeername)

GLIBC(int, accept4, (int s, void *l, socklen_t *len, int flags))
{
	union addr a;
	socklen_t alen = sizeof(a.ss);
	int r;

	memset(&a, 0, sizeof(a));
	if ((r = E(accept4(s, &a.sa, &alen, to_type(flags)))) != -1)
		from_addr(&a, alen, l, len);
	return r;
}

GLIBC2(int, listen, int, int)
GLIBC2(int, shutdown, int, int)

static const struct gl_bits msgs[] = {
	{ LINUX_MSG_OOB, MSG_OOB },
	{ LINUX_MSG_PEEK, MSG_PEEK },
	{ LINUX_MSG_DONTROUTE, MSG_DONTROUTE },
	{ LINUX_MSG_CTRUNC, MSG_CTRUNC },
	{ LINUX_MSG_TRUNC, MSG_TRUNC },
	{ LINUX_MSG_DONTWAIT, MSG_DONTWAIT },
	{ LINUX_MSG_EOR, MSG_EOR },
	{ LINUX_MSG_WAITALL, MSG_WAITALL },
	{ LINUX_MSG_CONFIRM, 0 },
	{ LINUX_MSG_NOSIGNAL, MSG_NOSIGNAL },
	{ LINUX_MSG_MORE, 0 },
	{ LINUX_MSG_CMSG_CLOEXEC, MSG_CMSG_CLOEXEC },
};

static int
to_msg(int l)
{
	unsigned int rest;
	int f;

	f = (int)gl_to_bits(msgs, __arraycount(msgs), (unsigned int)l, &rest);
	if (rest != 0)
		MISSING("send or recv: flags 0x%x", rest);
	return f;
}

GLIBC(ssize_t, send, (int s, const void *p, size_t n, int flags))
{

	return E(send(s, p, n, to_msg(flags)));
}

GLIBC(ssize_t, recv, (int s, void *p, size_t n, int flags))
{

	return E(recv(s, p, n, to_msg(flags)));
}

GLIBC(ssize_t, sendto, (int s, const void *p, size_t n, int flags,
    const void *l, socklen_t len))
{
	union addr a;
	int e;

	if (l == NULL)
		return gl_send(s, p, n, flags);
	if ((e = to_addr(l, len, &a, &len)) != 0) {
		gl_errno = gl_from_errno(e);
		return -1;
	}
	return E(sendto(s, p, n, to_msg(flags), &a.sa, len));
}

GLIBC(ssize_t, recvfrom, (int s, void *p, size_t n, int flags, void *l,
    socklen_t *len))
{
	union addr a;
	socklen_t alen = sizeof(a.ss);
	ssize_t r;

	memset(&a, 0, sizeof(a));
	r = E(recvfrom(s, p, n, to_msg(flags), &a.sa, &alen));
	if (r != -1)
		from_addr(&a, alen, l, len);
	return r;
}

/* Control messages have a larger header there. */
struct lmsghdr {
	void		*name;
	socklen_t	namelen;
	struct iovec	*iov;
	size_t		iovlen;
	void		*control;
	size_t		controllen;
	int		flags;
};

struct lcmsghdr {
	size_t	len;
	int	level, type;
};

struct lucred {
	pid_t	pid;
	uid_t	uid;
	gid_t	gid;
};

#define	CONTROL_MAX	4096

/* Returns an error of ours. */
static int
to_control(const struct lmsghdr *l, char *buf, struct msghdr *n)
{
	const char *p = l->control;
	size_t left = l->controllen, len, at = 0;
	struct lcmsghdr h;
	struct cmsghdr *c;

	while (left >= sizeof(h)) {
		memcpy(&h, p, sizeof(h));
		if (h.len < sizeof(h) || h.len > left)
			return EINVAL;
		len = h.len - sizeof(h);
		if (h.level == LINUX_SOL_SOCKET && h.type == LINUX_SCM_RIGHTS) {
			if (at + CMSG_SPACE(len) > CONTROL_MAX)
				return EMSGSIZE;
			c = (struct cmsghdr *)(void *)(buf + at);
			c->cmsg_len = (socklen_t)CMSG_LEN(len);
			c->cmsg_level = SOL_SOCKET;
			c->cmsg_type = SCM_RIGHTS;
			memcpy(CMSG_DATA(c), p + sizeof(h), len);
			at += CMSG_SPACE(len);
		} else if (h.level != LINUX_SOL_SOCKET ||
		    h.type != LINUX_SCM_CREDENTIALS) {
			/* Credentials are added here by the kernel. */
			MISSING("sendmsg: control message %d/%d", h.level,
			    h.type);
			return EINVAL;
		}
		h.len = roundup(h.len, sizeof(size_t));
		if (h.len >= left)
			break;
		p += h.len;
		left -= h.len;
	}
	n->msg_control = at != 0 ? buf : NULL;
	n->msg_controllen = (socklen_t)at;
	return 0;
}

static void
from_control(struct msghdr *n, struct lmsghdr *l)
{
	const size_t max = l->controllen;
	size_t at = 0, len;
	struct lcmsghdr h;
	struct lucred cred;
	struct cmsghdr *c;
	const void *data;

	for (c = CMSG_FIRSTHDR(n); c != NULL; c = CMSG_NXTHDR(n, c)) {
		if (c->cmsg_level != SOL_SOCKET)
			continue;
		data = CMSG_DATA(c);
		len = c->cmsg_len - CMSG_LEN(0);
		h.level = LINUX_SOL_SOCKET;
		if (c->cmsg_type == SCM_RIGHTS)
			h.type = LINUX_SCM_RIGHTS;
		else if (c->cmsg_type == SCM_CREDS) {
			const struct sockcred *sc = data;

			cred.pid = sc->sc_pid;
			cred.uid = sc->sc_euid;
			cred.gid = sc->sc_egid;
			h.type = LINUX_SCM_CREDENTIALS;
			data = &cred;
			len = sizeof(cred);
		} else
			continue;
		h.len = sizeof(h) + len;
		if (at + h.len > max) {
			/* What nobody hears of would stay open. */
			if (c->cmsg_type == SCM_RIGHTS) {
				for (size_t i = 0; i < len / sizeof(int); i++)
					(void)close(((const int *)data)[i]);
			}
			l->flags |= LINUX_MSG_CTRUNC;
			continue;
		}
		memcpy((char *)l->control + at, &h, sizeof(h));
		memcpy((char *)l->control + at + sizeof(h), data, len);
		at += MIN(roundup(h.len, sizeof(size_t)), max - at);
	}
	l->controllen = at;
}

GLIBC(ssize_t, sendmsg, (int s, const struct lmsghdr *l, int flags))
{
	_Alignas(max_align_t) char buf[CONTROL_MAX];
	struct msghdr n;
	union addr a;
	int e;

	memset(&n, 0, sizeof(n));
	if (l->name != NULL && l->namelen != 0) {
		if ((e = to_addr(l->name, l->namelen, &a, &n.msg_namelen))
		    != 0) {
			gl_errno = gl_from_errno(e);
			return -1;
		}
		n.msg_name = &a;
	}
	n.msg_iov = l->iov;
	n.msg_iovlen = (int)MIN(l->iovlen, INT_MAX);
	if (l->control != NULL && l->controllen != 0) {
		memset(buf, 0, sizeof(buf));
		if ((e = to_control(l, buf, &n)) != 0) {
			gl_errno = gl_from_errno(e);
			return -1;
		}
	}
	return E(sendmsg(s, &n, to_msg(flags)));
}

GLIBC(ssize_t, recvmsg, (int s, struct lmsghdr *l, int flags))
{
	_Alignas(max_align_t) char buf[CONTROL_MAX];
	struct msghdr n;
	union addr a;
	ssize_t r;

	memset(&n, 0, sizeof(n));
	memset(&a, 0, sizeof(a));
	n.msg_name = &a;
	n.msg_namelen = sizeof(a.ss);
	n.msg_iov = l->iov;
	n.msg_iovlen = (int)MIN(l->iovlen, INT_MAX);
	if (l->control != NULL && l->controllen != 0) {
		n.msg_control = buf;
		n.msg_controllen = sizeof(buf);
	}
	if ((r = E(recvmsg(s, &n, to_msg(flags)))) == -1)
		return -1;
	l->flags = (int)gl_from_bits(msgs, __arraycount(msgs),
	    (unsigned int)n.msg_flags);
	if (l->name != NULL)
		from_addr(&a, n.msg_namelen, l->name, &l->namelen);
	else
		l->namelen = 0;
	if (n.msg_control != NULL)
		from_control(&n, l);
	else
		l->controllen = 0;
	return r;
}

/* Options, by level. */
struct opt {
	int	l, n;
};
static const struct opt so[] = {
	{ LINUX_SO_DEBUG, SO_DEBUG },
	{ LINUX_SO_REUSEADDR, SO_REUSEADDR },
	{ LINUX_SO_TYPE, SO_TYPE },
	{ LINUX_SO_ERROR, SO_ERROR },
	{ LINUX_SO_DONTROUTE, SO_DONTROUTE },
	{ LINUX_SO_BROADCAST, SO_BROADCAST },
	{ LINUX_SO_SNDBUF, SO_SNDBUF },
	{ LINUX_SO_RCVBUF, SO_RCVBUF },
	{ LINUX_SO_KEEPALIVE, SO_KEEPALIVE },
	{ LINUX_SO_OOBINLINE, SO_OOBINLINE },
	{ LINUX_SO_LINGER, SO_LINGER },
	{ LINUX_SO_REUSEPORT, SO_REUSEPORT },
	{ LINUX_SO_RCVLOWAT, SO_RCVLOWAT },
	{ LINUX_SO_SNDLOWAT, SO_SNDLOWAT },
	{ LINUX_SO_RCVTIMEO, SO_RCVTIMEO },
	{ LINUX_SO_SNDTIMEO, SO_SNDTIMEO },
	{ LINUX_SO_ACCEPTCONN, SO_ACCEPTCONN },
	{ LINUX_SO_PROTOCOL, SO_PROTOCOL },
}, ip[] = {
	{ LINUX_IP_TOS, IP_TOS },
	{ LINUX_IP_TTL, IP_TTL },
	{ LINUX_IP_MULTICAST_IF, IP_MULTICAST_IF },
	{ LINUX_IP_MULTICAST_TTL, IP_MULTICAST_TTL },
	{ LINUX_IP_MULTICAST_LOOP, IP_MULTICAST_LOOP },
	{ LINUX_IP_ADD_MEMBERSHIP, IP_ADD_MEMBERSHIP },
	{ LINUX_IP_DROP_MEMBERSHIP, IP_DROP_MEMBERSHIP },
}, ip6[] = {
	{ LINUX_IPV6_UNICAST_HOPS, IPV6_UNICAST_HOPS },
	{ LINUX_IPV6_MULTICAST_IF, IPV6_MULTICAST_IF },
	{ LINUX_IPV6_MULTICAST_HOPS, IPV6_MULTICAST_HOPS },
	{ LINUX_IPV6_MULTICAST_LOOP, IPV6_MULTICAST_LOOP },
	{ LINUX_IPV6_JOIN_GROUP, IPV6_JOIN_GROUP },
	{ LINUX_IPV6_LEAVE_GROUP, IPV6_LEAVE_GROUP },
	{ LINUX_IPV6_V6ONLY, IPV6_V6ONLY },
}, tcp[] = {
	{ LINUX_TCP_NODELAY, TCP_NODELAY },
	{ LINUX_TCP_MAXSEG, TCP_MAXSEG },
	{ LINUX_TCP_KEEPIDLE, TCP_KEEPIDLE },
	{ LINUX_TCP_KEEPINTVL, TCP_KEEPINTVL },
	{ LINUX_TCP_KEEPCNT, TCP_KEEPCNT },
};

static bool
to_opt(int *level, int *opt)
{
	const struct opt *t;
	size_t n;

	switch (*level) {
#define	L(l, nl, tab)							\
	case l:								\
		*level = nl;						\
		t = tab;						\
		n = __arraycount(tab);					\
		break
	L(LINUX_SOL_SOCKET, SOL_SOCKET, so);
	L(LINUX_SOL_IP, IPPROTO_IP, ip);
	L(LINUX_SOL_IPV6, IPPROTO_IPV6, ip6);
	L(LINUX_SOL_TCP, IPPROTO_TCP, tcp);
#undef L
	default:
		return false;
	}
	for (; n > 0; t++, n--) {
		if (t->l == *opt) {
			*opt = t->n;
			return true;
		}
	}
	return false;
}

GLIBC(int, setsockopt, (int s, int level, int opt, const void *p,
    socklen_t len))
{
	int nl = level, no = opt;

	if (level == LINUX_SOL_SOCKET && opt == LINUX_SO_PASSCRED)
		return E(setsockopt(s, SOL_LOCAL, LOCAL_CREDS, p, len));
	if (level == LINUX_SOL_SOCKET && opt == LINUX_SO_PRIORITY)
		return 0;	/* a hint */
	if (!to_opt(&nl, &no)) {
		MISSING("setsockopt: option %d/%d", level, opt);
		return FAIL(ENOPROTOOPT);
	}
	return E(setsockopt(s, nl, no, p, len));
}

GLIBC(int, getsockopt, (int s, int level, int opt, void *p, socklen_t *len))
{
	int nl = level, no = opt, r;

	if (level == LINUX_SOL_SOCKET && opt == LINUX_SO_PASSCRED)
		return E(getsockopt(s, SOL_LOCAL, LOCAL_CREDS, p, len));
	if (level == LINUX_SOL_SOCKET && opt == LINUX_SO_PEERCRED) {
		struct unpcbid id;
		struct lucred cred;
		socklen_t n = sizeof(id);

		if (E(getsockopt(s, SOL_LOCAL, LOCAL_PEEREID, &id, &n)) == -1)
			return -1;
		cred.pid = id.unp_pid;
		cred.uid = id.unp_euid;
		cred.gid = id.unp_egid;
		*len = MIN(*len, (socklen_t)sizeof(cred));
		memcpy(p, &cred, *len);
		return 0;
	}
	if (level == LINUX_SOL_SOCKET && opt == LINUX_SO_DOMAIN) {
		if ((r = E(getsockopt(s, SOL_SOCKET, SO_DOMAIN, p, len))) == 0
		    && *len >= sizeof(int))
			*(int *)p = from_family(*(int *)p);
		return r;
	}
	if (!to_opt(&nl, &no)) {
		MISSING("getsockopt: option %d/%d", level, opt);
		return FAIL(ENOPROTOOPT);
	}
	r = E(getsockopt(s, nl, no, p, len));
	if (r == 0 && nl == SOL_SOCKET && *len >= sizeof(int)) {
		if (no == SO_ERROR)
			*(int *)p = gl_from_errno(*(int *)p);
		else if (no < SO_SNDBUF && no != SO_LINGER)
			/* Ours are the bit of the option, or 0. */
			*(int *)p = *(int *)p != 0;
	}
	return r;
}

/* Names of hosts. */
struct laddrinfo {
	int		ai_flags, ai_family, ai_socktype, ai_protocol;
	socklen_t	ai_addrlen;
	void		*ai_addr;
	char		*ai_canonname;
	struct laddrinfo *ai_next;
};

static const struct gl_bits aiflags[] = {
	{ 0x0001, AI_PASSIVE },
	{ 0x0002, AI_CANONNAME },
	{ 0x0004, AI_NUMERICHOST },
	{ 0x0008, AI_V4MAPPED },
	{ 0x0010, AI_ALL },
	{ 0x0020, AI_ADDRCONFIG },
	{ 0x0400, AI_NUMERICSERV },
};

static const struct opt eais[] = {
	{ -1, EAI_BADFLAGS },
	{ -2, EAI_NONAME },
	{ -2, EAI_NODATA },
	{ -3, EAI_AGAIN },
	{ -4, EAI_FAIL },
	{ -6, EAI_FAMILY },
	{ -6, EAI_ADDRFAMILY },
	{ -7, EAI_SOCKTYPE },
	{ -8, EAI_SERVICE },
	{ -10, EAI_MEMORY },
	{ -11, EAI_SYSTEM },
	{ -12, EAI_OVERFLOW },
};

static int
from_eai(int n)
{

	if (n == 0)
		return 0;
	for (size_t i = 0; i < __arraycount(eais); i++) {
		if (eais[i].n == n)
			return eais[i].l;
	}
	return -4;
}

GLIBC(const char *, gai_strerror, (int l))
{

	for (size_t i = 0; i < __arraycount(eais); i++) {
		if (eais[i].l == l)
			return gai_strerror(eais[i].n);
	}
	return l == 0 ? "Success" : "Unknown error";
}

GLIBC(void, freeaddrinfo, (struct laddrinfo *l))
{
	struct laddrinfo *next;

	for (; l != NULL; l = next) {
		next = l->ai_next;
		free(l->ai_canonname);
		free(l);
	}
}

GLIBC(int, getaddrinfo, (const char *host, const char *serv,
    const struct laddrinfo *hints, struct laddrinfo **res))
{
	struct addrinfo h, *list, *a;
	struct laddrinfo *first = NULL, **p = &first, *l;
	union addr t;
	socklen_t len;
	int r;

	memset(&h, 0, sizeof(h));
	if (hints != NULL) {
		h.ai_flags = (int)gl_to_bits(aiflags, __arraycount(aiflags),
		    (unsigned int)hints->ai_flags, NULL);
		if ((h.ai_family = to_family(hints->ai_family)) == -1)
			return -6;
		h.ai_socktype = to_type(hints->ai_socktype);
		h.ai_protocol = hints->ai_protocol;
	} else
		h.ai_flags = AI_V4MAPPED | AI_ADDRCONFIG;
	if ((r = E(getaddrinfo(host, serv, &h, &list))) != 0)
		return from_eai(r);

	for (a = list; a != NULL; a = a->ai_next) {
		if (a->ai_addrlen > sizeof(t.ss))
			continue;
		if ((l = calloc(1, sizeof(*l) + sizeof(t))) == NULL)
			goto nomem;
		*p = l;
		p = &l->ai_next;
		l->ai_flags = hints != NULL ? hints->ai_flags : 0;
		l->ai_family = from_family(a->ai_family);
		l->ai_socktype = a->ai_socktype;
		l->ai_protocol = a->ai_protocol;
		l->ai_addr = l + 1;
		memset(&t, 0, sizeof(t));
		memcpy(&t, a->ai_addr, a->ai_addrlen);
		len = sizeof(t);
		from_addr(&t, a->ai_addrlen, l->ai_addr, &len);
		l->ai_addrlen = len;
		if (a->ai_canonname != NULL &&
		    (l->ai_canonname = strdup(a->ai_canonname)) == NULL)
			goto nomem;
	}
	freeaddrinfo(list);
	*res = first;
	return 0;

nomem:
	freeaddrinfo(list);
	gl_freeaddrinfo(first);
	return -10;
}

GLIBC(int, getnameinfo, (const void *l, socklen_t len, char *host,
    socklen_t hlen, char *serv, socklen_t slen, int flags))
{
	static const struct gl_bits ni[] = {
		{ 1, NI_NUMERICHOST },
		{ 2, NI_NUMERICSERV },
		{ 4, NI_NOFQDN },
		{ 8, NI_NAMEREQD },
		{ 16, NI_DGRAM },
	};
	union addr a;

	if (to_addr(l, len, &a, &len) != 0)
		return -6;
	return from_eai(E(getnameinfo(&a.sa, len, host, hlen, serv, slen,
	    (int)gl_to_bits(ni, __arraycount(ni), (unsigned int)flags,
	    NULL))));
}

/* A struct hostent is the same, and this is only for IPv4. */
GLIBC1(struct hostent *, gethostbyname, const char *)
GLIBC2(int, gethostname, char *, size_t)

/* Addresses as text: the families have other numbers. */
GLIBC(const char *, inet_ntop, (int family, const void *p, char *s,
    socklen_t len))
{

	return E(inet_ntop(to_family(family), p, s, len));
}

GLIBC(int, inet_pton, (int family, const char *s, void *p))
{

	return E(inet_pton(to_family(family), s, p));
}
