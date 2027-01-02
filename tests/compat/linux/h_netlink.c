/*-
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * How a netlink route socket behaves towards a Linux program, as netlink(7)
 * and rtnetlink(7) describe it.  The first argument names what is checked;
 * the program exits 0, or 1 after naming the line of the first check that
 * failed.
 *
 * The same program runs on Linux.  "-l" before the name leaves out what is
 * particular to the emulation: the refusals of what it does not have.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_netlink_common.h"

static int on_linux;

static char big[32768] __aligned(8);

static int __unused
l_fcntl(int fd, int cmd)
{
	return (int)syscall(LINUX_SYS_fcntl, fd, cmd, 0);
}

static int
l_getsockint(int s, int level, int opt)
{
	int v = -1, len = sizeof(v);

	CHECK(syscall(LINUX_SYS_getsockopt, s, level, opt, P(&v), P(&len)) ==
	    0);
	return v;
}

static int
have_nothing(int s)
{
	char c[16];

	return l_recv(s, c, sizeof(c), L_MSG_DONTWAIT) == -1 &&
	    errno == L_EAGAIN;
}

/* Receive one datagram holding one message. */
static struct nlh *
recv_one(int s)
{
	struct nlh *h = (struct nlh *)big;
	long n;

	CHECK((n = l_recv(s, big, sizeof(big), L_MSG_DONTWAIT)) >=
	    (long)HDRLEN);
	CHECK(h->len >= HDRLEN && ALIGN4(h->len) == (size_t)n);
	return h;
}

/* Expect an error message about request "r"; return its errno. */
static int
recv_error(int s, const struct req *r, uint32_t port, int capped)
{
	const struct nlh *h = recv_one(s);
	const struct nlh *orig;
	int e;

	CHECK(h->type == T_ERROR);
	CHECK(h->seq == r->u.h.seq);
	CHECK(h->pid == port);
	memcpy(&e, DATA(h), sizeof(e));
	orig = (const struct nlh *)((const char *)DATA(h) + sizeof(e));
	CHECK(orig->len == r->u.h.len);
	CHECK(orig->type == r->u.h.type);
	CHECK(orig->seq == r->u.h.seq);
	/* The request comes back whole, unless it was fine or capped. */
	if (e != 0 && !capped)
		CHECK(h->len ==
		    HDRLEN + sizeof(e) + ALIGN4(r->u.h.len));
	else
		CHECK(h->len == HDRLEN + sizeof(e) + HDRLEN);
	if (capped)
		CHECK((h->flags & F_CAPPED) != 0);
	return e;
}

/* The loopback interface's index, from a dump of the links. */
static int lo_index;
static char lo_name[16];

static void
find_lo(const struct nlh *h, void *arg __unused)
{
	const struct ifinfo *ifi = DATA(h);
	const char *name;
	size_t len;

	CHECK(h->type == RTM_NEWLINK_);
	attr_check(h, sizeof(*ifi));
	if ((ifi->flags & L_IFF_LOOPBACK) == 0 || lo_index != 0)
		return;
	name = attr_find(h, sizeof(*ifi), IFLA_IFNAME_, &len);
	CHECK(name != NULL && len <= sizeof(lo_name));
	memcpy(lo_name, name, len);
	lo_index = ifi->index;
}

static void
need_lo(int s, uint32_t port)
{
	nl_dump_request(s, RTM_GETLINK_, L_AF_UNSPEC, 1000);
	CHECK(nl_dump_read(s, 1000, port, find_lo, NULL) > 0);
	CHECK(lo_index > 0);
}

static void
test_socket(void)
{
	int s, sv[2];

	CHECK((s = l_socket(L_AF_NETLINK, L_SOCK_RAW, NL_ROUTE)) >= 0);
	CHECK(l_getsockint(s, L_SOL_SOCKET, L_SO_TYPE) == L_SOCK_RAW);
	CHECK(l_getsockint(s, L_SOL_SOCKET, L_SO_DOMAIN) == L_AF_NETLINK);
	CHECK(l_getsockint(s, L_SOL_SOCKET, L_SO_PROTOCOL) == NL_ROUTE);
	CHECK((l_fcntl(s, L_F_GETFD) & 1) == 0);
	CHECK((l_fcntl(s, L_F_GETFL) & L_SOCK_NONBLOCK) == 0);
	CHECK(close(s) == 0);

	CHECK((s = l_socket(L_AF_NETLINK,
	    L_SOCK_DGRAM | L_SOCK_CLOEXEC | L_SOCK_NONBLOCK, NL_ROUTE)) >= 0);
	CHECK(l_getsockint(s, L_SOL_SOCKET, L_SO_TYPE) == L_SOCK_DGRAM);
	CHECK((l_fcntl(s, L_F_GETFD) & 1) != 0);
	CHECK((l_fcntl(s, L_F_GETFL) & L_SOCK_NONBLOCK) != 0);
	/*
	 * There is nothing to listen for.  Here the socket layer itself
	 * says no, before the protocol is asked, because the socket is
	 * connected to the kernel.
	 */
	CHECK(syscall(LINUX_SYS_listen, s, 1) == -1 &&
	    (errno == L_EOPNOTSUPP || (!on_linux && errno == L_EINVAL)));
	CHECK(close(s) == 0);

	CHECK(l_socket(L_AF_NETLINK, L_SOCK_STREAM, NL_ROUTE) == -1 &&
	    errno == L_ESOCKTNOSUPPORT);
	CHECK(l_socket(L_AF_NETLINK, L_SOCK_SEQPACKET, NL_ROUTE) == -1 &&
	    errno == L_ESOCKTNOSUPPORT);
	CHECK(l_socket(L_AF_NETLINK, L_SOCK_RAW, 31) == -1 &&
	    errno == L_EPROTONOSUPPORT);
	CHECK(l_socket(L_AF_NETLINK, L_SOCK_RAW, 1000) == -1 &&
	    errno == L_EPROTONOSUPPORT);
	CHECK(l_socket(L_AF_NETLINK, L_SOCK_RAW, -1) == -1 &&
	    errno == L_EPROTONOSUPPORT);
	CHECK(syscall(LINUX_SYS_socketpair, L_AF_NETLINK, L_SOCK_RAW, NL_ROUTE,
	    P(sv)) == -1 && errno == L_EOPNOTSUPP);

	if (!on_linux) {
		/* Audit, uevents, generic netlink: not here, and say so. */
		static const int others[] = { 4, 9, 12, 15, 16 };
		unsigned i;

		for (i = 0; i < __arraycount(others); i++)
			CHECK(l_socket(L_AF_NETLINK, L_SOCK_RAW, others[i]) ==
			    -1 && errno == L_EPROTONOSUPPORT);
	}
}

static void
test_bind(void)
{
	struct snl sa, me = { .family = L_AF_NETLINK };
	struct req r;
	uint32_t port, port2;
	int s, s2, len;

	/* Nothing bound yet. */
	CHECK((s = l_socket(L_AF_NETLINK, L_SOCK_RAW, NL_ROUTE)) >= 0);
	len = sizeof(sa);
	CHECK(l_getsockname(s, &sa, &len) == 0);
	CHECK(len == sizeof(sa) && sa.family == L_AF_NETLINK);
	CHECK(sa.pid == 0 && sa.groups == 0);
	/* Unconnected sockets have the kernel for their peer. */
	len = sizeof(sa);
	CHECK(syscall(LINUX_SYS_getpeername, s, P(&sa), P(&len)) == 0);
	CHECK(len == sizeof(sa) && sa.family == L_AF_NETLINK && sa.pid == 0);

	CHECK(l_bind(s, &me, 8) == -1 && errno == L_EINVAL);
	me.family = L_AF_INET;
	CHECK(l_bind(s, &me, sizeof(me)) == -1 && errno == L_EINVAL);
	me.family = L_AF_NETLINK;

	/* The kernel chooses: the process id, for the first one. */
	CHECK(l_bind(s, &me, sizeof(me)) == 0);
	len = sizeof(sa);
	CHECK(l_getsockname(s, &sa, &len) == 0);
	CHECK(sa.pid == (uint32_t)l_getpid());
	port = sa.pid;

	/* Again with the same port is fine, with another is not. */
	me.pid = port;
	CHECK(l_bind(s, &me, sizeof(me)) == 0);
	me.pid = port + 1;
	CHECK(l_bind(s, &me, sizeof(me)) == -1 && errno == L_EINVAL);

	/* The next one gets another port. */
	port2 = 0;
	s2 = nl_open(&port2);
	CHECK(port2 != port);
	CHECK(close(s2) == 0);

	/* A port in use cannot be taken; a free one can. */
	CHECK((s2 = l_socket(L_AF_NETLINK, L_SOCK_RAW, NL_ROUTE)) >= 0);
	me.pid = port;
	CHECK(l_bind(s2, &me, sizeof(me)) == -1 && errno == L_EADDRINUSE);
	me.pid = 0x5eed1234;
	CHECK(l_bind(s2, &me, sizeof(me)) == 0);
	len = sizeof(sa);
	CHECK(l_getsockname(s2, &sa, &len) == 0);
	CHECK(sa.pid == 0x5eed1234);
	CHECK(close(s2) == 0);

	/* It is free again once closed. */
	CHECK((s2 = l_socket(L_AF_NETLINK, L_SOCK_RAW, NL_ROUTE)) >= 0);
	CHECK(l_bind(s2, &me, sizeof(me)) == 0);
	CHECK(close(s2) == 0);
	CHECK(close(s) == 0);

	/* Sending binds. */
	CHECK((s = l_socket(L_AF_NETLINK, L_SOCK_RAW, NL_ROUTE)) >= 0);
	req_init(&r, T_NOOP, F_REQUEST, 1, NULL, 0);
	nl_send(s, &r);
	len = sizeof(sa);
	CHECK(l_getsockname(s, &sa, &len) == 0);
	CHECK(sa.pid != 0);
	CHECK(have_nothing(s));

	/* connect() to the kernel, then send() without an address. */
	me.pid = 0;
	CHECK(syscall(LINUX_SYS_connect, s, P(&me), sizeof(me)) == 0);
	req_init(&r, T_NOOP, F_REQUEST | F_ACK, 2, NULL, 0);
	CHECK(l_sendto(s, r.u.b, r.u.h.len, 0, NULL, 0) == (long)r.u.h.len);
	CHECK(recv_error(s, &r, sa.pid, 0) == 0);
	CHECK(syscall(LINUX_SYS_write, s, P(r.u.b), r.u.h.len) ==
	    (long)r.u.h.len);
	CHECK(recv_error(s, &r, sa.pid, 0) == 0);

	/* Other programs are not to be had at the other end. */
	me.pid = 0x5eed4321;
	CHECK(l_sendto(s, r.u.b, r.u.h.len, 0, &me, sizeof(me)) == -1 &&
	    (errno == L_ECONNREFUSED || errno == L_EPERM));
	CHECK(have_nothing(s));
	CHECK(close(s) == 0);

	if (!on_linux) {
		/*
		 * There are no notifications here, so a subscription is
		 * refused rather than left silent.
		 */
		me.pid = 0;
		me.groups = 1;
		CHECK((s = l_socket(L_AF_NETLINK, L_SOCK_RAW, NL_ROUTE)) >= 0);
		CHECK(l_bind(s, &me, sizeof(me)) == -1 &&
		    errno == L_EOPNOTSUPP);
		CHECK(l_setint(s, L_SOL_NETLINK, NL_ADD_MEMBERSHIP, 1) == -1 &&
		    errno == L_EOPNOTSUPP);
		CHECK(close(s) == 0);
	}
}

static void
test_ack(void)
{
	struct req r;
	struct ifinfo ifi;
	uint32_t port;
	int s;

	s = nl_open(&port);

	req_init(&r, T_NOOP, F_REQUEST | F_ACK, 10, NULL, 0);
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == 0);
	CHECK(have_nothing(s));

	/* Not a request: only acknowledged if asked. */
	req_init(&r, RTM_GETLINK_, F_DUMP, 11, NULL, 0);
	nl_send(s, &r);
	CHECK(have_nothing(s));
	req_init(&r, RTM_GETLINK_, F_DUMP | F_ACK, 12, NULL, 0);
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == 0);
	CHECK(have_nothing(s));

	/* Control messages are not for the route family. */
	req_init(&r, T_DONE, F_REQUEST, 13, NULL, 0);
	nl_send(s, &r);
	CHECK(have_nothing(s));

	/* A type beyond the last one. */
	memset(&ifi, 0, sizeof(ifi));
	req_init(&r, 4000, F_REQUEST, 14, &ifi, sizeof(ifi));
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == -L_EOPNOTSUPP);
	CHECK(have_nothing(s));

	/* Capped errors carry only the request's header. */
	CHECK(l_setint(s, L_SOL_NETLINK, NL_CAP_ACK, 1) == 0);
	r.u.h.seq = 15;
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 1) == -L_EOPNOTSUPP);
	CHECK(l_setint(s, L_SOL_NETLINK, NL_CAP_ACK, 0) == 0);

	/* A dump is answered by its DONE, not by an acknowledgement too. */
	req_init(&r, RTM_GETLINK_, F_REQUEST | F_DUMP | F_ACK, 16, &ifi,
	    sizeof(ifi));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 16, port, NULL, NULL) > 0);
	CHECK(have_nothing(s));

	CHECK(l_setint(s, L_SOL_NETLINK, NL_EXT_ACK, 1) == 0);
	CHECK(l_setint(s, L_SOL_NETLINK, 200, 1) == -1 &&
	    errno == L_ENOPROTOOPT);
	CHECK(close(s) == 0);
}

static void
test_malformed(void)
{
	struct snl kernel = { .family = L_AF_NETLINK };
	struct req r, r2;
	struct nlh *h;
	uint32_t port;
	long n;
	int s, i;
	char two[64] __aligned(8);

	s = nl_open(&port);

	/* Nothing at all is refused. */
	req_init(&r, T_NOOP, F_REQUEST | F_ACK, 1, NULL, 0);
	CHECK(l_sendto(s, r.u.b, 0, 0, &kernel, sizeof(kernel)) == -1 &&
	    errno == L_ENODATA);

	/* Too short to hold a header: taken and ignored. */
	for (i = 1; i < (int)HDRLEN; i++) {
		CHECK(l_sendto(s, r.u.b, i, 0, &kernel, sizeof(kernel)) == i);
		CHECK(have_nothing(s));
	}
	/* A length that does not fit, either way. */
	r.u.h.len = HDRLEN + 4;
	CHECK(l_sendto(s, r.u.b, HDRLEN, 0, &kernel, sizeof(kernel)) ==
	    (long)HDRLEN);
	CHECK(have_nothing(s));
	r.u.h.len = HDRLEN - 1;
	CHECK(l_sendto(s, r.u.b, HDRLEN, 0, &kernel, sizeof(kernel)) ==
	    (long)HDRLEN);
	CHECK(have_nothing(s));
	r.u.h.len = 0xffffffff;
	CHECK(l_sendto(s, r.u.b, HDRLEN, 0, &kernel, sizeof(kernel)) ==
	    (long)HDRLEN);
	CHECK(have_nothing(s));

	/* Two requests in one datagram are both answered, in order. */
	req_init(&r, T_NOOP, F_REQUEST | F_ACK, 2, NULL, 0);
	req_init(&r2, 4000, F_REQUEST, 3, "x", 1);
	memset(two, 0, sizeof(two));
	memcpy(two, r.u.b, r.u.h.len);
	memcpy(two + ALIGN4(r.u.h.len), r2.u.b, r2.u.h.len);
	n = ALIGN4(r.u.h.len) + r2.u.h.len;
	CHECK(l_sendto(s, two, n, 0, &kernel, sizeof(kernel)) == n);
	CHECK(recv_error(s, &r, port, 0) == 0);
	CHECK(recv_error(s, &r2, port, 0) == -L_EOPNOTSUPP);
	CHECK(have_nothing(s));

	/* A request with no family byte at all does nothing. */
	req_init(&r, RTM_GETLINK_, F_REQUEST | F_ACK, 4, NULL, 0);
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == 0);
	CHECK(have_nothing(s));

	/* A single get with a header cut short. */
	req_init(&r, RTM_GETLINK_, F_REQUEST, 5, "\0\0\0\0", 4);
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == -L_EINVAL);

	/* An attribute that runs past the message. */
	{
		struct ifinfo ifi;
		struct attr a = { .len = 200, .type = IFLA_IFNAME_ };

		memset(&ifi, 0, sizeof(ifi));
		req_init(&r, RTM_GETLINK_, F_REQUEST, 6, &ifi, sizeof(ifi));
		memcpy(r.u.b + r.u.h.len, &a, sizeof(a));
		r.u.h.len += sizeof(a);
		nl_send(s, &r);
		h = recv_one(s);
		CHECK(h->type == T_ERROR);
	}

	/* More than fits the send buffer. */
	CHECK(l_setint(s, L_SOL_SOCKET, L_SO_SNDBUF, 8192) == 0);
	{
		static char huge[1 << 20];

		CHECK(l_sendto(s, huge, sizeof(huge), 0, &kernel,
		    sizeof(kernel)) == -1 && errno == L_EMSGSIZE);
	}
	CHECK(have_nothing(s));
	CHECK(close(s) == 0);
}

static void
test_trunc(void)
{
	struct req r;
	struct ifinfo ifi;
	struct snl from;
	struct liov iov;
	struct lmsg msg;
	uint32_t port;
	long full, n;
	int s, len;
	char small[20], a[8], b[24];

	s = nl_open(&port);
	need_lo(s, port);

	memset(&ifi, 0, sizeof(ifi));
	ifi.index = lo_index;
	req_init(&r, RTM_GETLINK_, F_REQUEST, 1, &ifi, sizeof(ifi));

	/* Ask for the length and leave the datagram where it is. */
	nl_send(s, &r);
	full = l_recv(s, NULL, 0, L_MSG_PEEK | L_MSG_TRUNC);
	CHECK(full > (long)sizeof(small));
	iov.base = NULL;
	iov.len = 0;
	memset(&msg, 0, sizeof(msg));
	msg.name = &from;
	msg.namelen = sizeof(from);
	msg.iov = &iov;
	msg.iovlen = 1;
	memset(&from, 0xff, sizeof(from));
	CHECK(syscall(LINUX_SYS_recvmsg, s, P(&msg),
	    L_MSG_PEEK | L_MSG_TRUNC) == full);
	CHECK((msg.flags & L_MSG_TRUNC) != 0);
	CHECK(msg.namelen == sizeof(from));
	CHECK(from.family == L_AF_NETLINK && from.pid == 0);

	/* Peeking without MSG_TRUNC says how much was copied. */
	CHECK(l_recv(s, small, sizeof(small), L_MSG_PEEK) == sizeof(small));
	/* With a buffer of that size, all of it arrives, once. */
	memset(big, 0, sizeof(big));
	iov.base = big;
	iov.len = sizeof(big);
	msg.namelen = sizeof(from);
	CHECK(syscall(LINUX_SYS_recvmsg, s, P(&msg), 0) == full);
	CHECK((msg.flags & L_MSG_TRUNC) == 0);
	CHECK(((struct nlh *)big)->len == (uint32_t)full);
	CHECK(have_nothing(s));

	/* A short buffer loses the rest of the datagram. */
	nl_send(s, &r);
	nl_send(s, &r);
	iov.base = small;
	iov.len = sizeof(small);
	CHECK(syscall(LINUX_SYS_recvmsg, s, P(&msg), 0) == sizeof(small));
	CHECK((msg.flags & L_MSG_TRUNC) != 0);
	CHECK(l_recv(s, big, sizeof(big), 0) == full);
	CHECK(have_nothing(s));

	/* MSG_TRUNC alone returns the length and consumes. */
	nl_send(s, &r);
	CHECK(l_recv(s, small, sizeof(small), L_MSG_TRUNC) == full);
	CHECK(have_nothing(s));
	nl_send(s, &r);
	len = sizeof(from);
	CHECK(l_recvfrom(s, small, sizeof(small), L_MSG_TRUNC, &from, &len) ==
	    full);
	CHECK(len == sizeof(from) && from.pid == 0);
	CHECK(have_nothing(s));

	/* read() truncates too. */
	nl_send(s, &r);
	CHECK(syscall(LINUX_SYS_read, s, P(small), sizeof(small)) ==
	    sizeof(small));
	CHECK(have_nothing(s));

	/* Several buffers are filled in turn. */
	nl_send(s, &r);
	{
		struct liov v[2] = { { a, sizeof(a) }, { b, sizeof(b) } };

		msg.iov = v;
		msg.iovlen = 2;
		msg.namelen = sizeof(from);
		CHECK((n = syscall(LINUX_SYS_recvmsg, s, P(&msg),
		    L_MSG_TRUNC)) == full);
		CHECK((msg.flags & L_MSG_TRUNC) != 0);
		CHECK(((struct nlh *)a)->len == (uint32_t)full);
		CHECK(((uint32_t *)b)[0] == 1);		/* the sequence */
	}
	CHECK(have_nothing(s));

	/* sendmmsg() and recvmmsg() do the same, datagram by datagram. */
	{
		struct {
			struct lmsg hdr;
			unsigned int len;
		} mm[2];
		struct liov out = { &r, 0 }, in[2] =
		    { { small, sizeof(small) }, { big, sizeof(big) } };
		struct snl to;

		memset(&to, 0, sizeof(to));
		to.family = L_AF_NETLINK;
		out.len = ((struct nlh *)&r)->len;
		memset(mm, 0, sizeof(mm));
		for (n = 0; n < 2; n++) {
			mm[n].hdr.name = &to;
			mm[n].hdr.namelen = sizeof(to);
			mm[n].hdr.iov = &out;
			mm[n].hdr.iovlen = 1;
		}
		CHECK(syscall(LINUX_SYS_sendmmsg, s, P(mm), 2, 0) == 2);
		CHECK(mm[0].len == out.len && mm[1].len == out.len);
		for (n = 0; n < 2; n++) {
			mm[n].hdr.name = NULL;
			mm[n].hdr.namelen = 0;
			mm[n].hdr.iov = &in[n];
		}
		CHECK(syscall(LINUX_SYS_recvmmsg, s, P(mm), 2,
		    L_MSG_TRUNC, 0) == 2);
		CHECK(mm[0].len == (unsigned int)full);
		CHECK((mm[0].hdr.flags & L_MSG_TRUNC) != 0);
		CHECK(mm[1].len == (unsigned int)full);
		CHECK((mm[1].hdr.flags & L_MSG_TRUNC) == 0);
	}
	CHECK(have_nothing(s));
	CHECK(close(s) == 0);
}

static void
test_poll(void)
{
	struct req r;
	uint32_t port;
	int s, status;
	long pid;
	char c[64];

	s = nl_open(&port);
	CHECK((l_poll(s, L_POLLIN | L_POLLOUT, 0) & L_POLLOUT) != 0);
	CHECK((l_poll(s, L_POLLIN, 0) & L_POLLIN) == 0);
	CHECK(have_nothing(s));

	req_init(&r, T_NOOP, F_REQUEST | F_ACK, 1, NULL, 0);
	nl_send(s, &r);
	CHECK((l_poll(s, L_POLLIN, 1000) & L_POLLIN) != 0);
	CHECK(recv_error(s, &r, port, 0) == 0);
	CHECK((l_poll(s, L_POLLIN, 0) & L_POLLIN) == 0);

	/* epoll */
	{
		struct __packed { uint32_t events; uint64_t data; } ev = {
			.events = L_POLLIN, .data = 42
		}, got;
		int ep;

		CHECK((ep = syscall(LINUX_SYS_epoll_create1, 0)) >= 0);
		CHECK(syscall(LINUX_SYS_epoll_ctl, ep, 1, s, P(&ev)) == 0);
		CHECK(syscall(LINUX_SYS_epoll_wait, ep, P(&got), 1, 0) == 0);
		nl_send(s, &r);
		CHECK(syscall(LINUX_SYS_epoll_wait, ep, P(&got), 1, 1000) ==
		    1);
		CHECK(got.data == 42 && (got.events & L_POLLIN) != 0);
		CHECK(recv_error(s, &r, port, 0) == 0);
		CHECK(close(ep) == 0);
	}

	/* A dump keeps the socket readable until its end is read. */
	nl_dump_request(s, RTM_GETLINK_, L_AF_UNSPEC, 2);
	CHECK((l_poll(s, L_POLLIN, 1000) & L_POLLIN) != 0);
	CHECK(nl_dump_read(s, 2, port, NULL, NULL) > 0);
	CHECK((l_poll(s, L_POLLIN, 0) & L_POLLIN) == 0);

	/* A blocking receive is woken by what arrives. */
	CHECK((pid = syscall(LINUX_SYS_fork)) >= 0);
	if (pid == 0) {
		struct { long sec, nsec; } ts = { 0, 200000000 };

		(void)syscall(LINUX_SYS_nanosleep, P(&ts), 0);
		nl_send(s, &r);
		(void)syscall(LINUX_SYS_exit_group, 0);
	}
	CHECK(l_recv(s, c, sizeof(c), 0) ==
	    (long)(HDRLEN + sizeof(int) + HDRLEN));
	CHECK(syscall(LINUX_SYS_wait4, pid, P(&status), 0, 0) == pid);
	CHECK(status == 0);
	CHECK(close(s) == 0);
}

struct seen {
	int count;
	int index;
	int family;
	int table;
	int v6_seen;
};

static void
seen_link(const struct nlh *h, void *arg)
{
	struct seen *sn = arg;
	const struct ifinfo *ifi = DATA(h);
	const char *name;
	size_t len;
	struct {
		char name[16];
		int index;
		char pad[20];
	} ifr;
	int s;

	CHECK(h->type == RTM_NEWLINK_);
	attr_check(h, sizeof(*ifi));
	CHECK(ifi->index > 0);
	name = attr_find(h, sizeof(*ifi), IFLA_IFNAME_, &len);
	CHECK(name != NULL && len >= 2 && len <= 16 && name[len - 1] == '\0');
	CHECK(attr_u32(h, sizeof(*ifi), IFLA_MTU_, 0) != 0);
	sn->count++;

	/* The index and name agree with what ioctl(2) says. */
	CHECK((s = l_socket(L_AF_INET, L_SOCK_DGRAM, 0)) >= 0);
	memset(&ifr, 0, sizeof(ifr));
	ifr.index = ifi->index;
	if (syscall(LINUX_SYS_ioctl, s, 0x8910 /* SIOCGIFNAME */, P(&ifr)) ==
	    0)
		CHECK(memcmp(ifr.name, name, len) == 0);
	else
		CHECK(errno == L_ENODEV);
	CHECK(close(s) == 0);
}

static void
seen_addr(const struct nlh *h, void *arg)
{
	struct seen *sn = arg;
	const struct ifamsg *ifa = DATA(h);
	size_t len, want;

	CHECK(h->type == RTM_NEWADDR_);
	attr_check(h, sizeof(*ifa));
	CHECK(ifa->family == L_AF_INET || ifa->family == L_AF_INET6);
	if (sn->family != L_AF_UNSPEC)
		CHECK(ifa->family == sn->family);
	if (sn->index != 0)
		CHECK(ifa->index == (uint32_t)sn->index);
	/* All of IPv4 comes before IPv6. */
	if (ifa->family == L_AF_INET6)
		sn->v6_seen = 1;
	else
		CHECK(!sn->v6_seen);
	want = ifa->family == L_AF_INET ? 4 : 16;
	CHECK(ifa->prefixlen <= want * 8);
	CHECK(attr_find(h, sizeof(*ifa), IFA_ADDRESS_, &len) != NULL);
	CHECK(len == want);
	if (ifa->family == L_AF_INET) {
		CHECK(attr_find(h, sizeof(*ifa), IFA_LOCAL_, &len) != NULL);
		CHECK(len == 4);
		CHECK(attr_find(h, sizeof(*ifa), IFA_LABEL_, &len) != NULL);
	}
	sn->count++;
}

static void
seen_route(const struct nlh *h, void *arg)
{
	struct seen *sn = arg;
	const struct rtm *rtm = DATA(h);
	size_t len, want;
	uint32_t table;

	CHECK(h->type == RTM_NEWROUTE_);
	attr_check(h, sizeof(*rtm));
	CHECK(rtm->family == L_AF_INET || rtm->family == L_AF_INET6);
	if (sn->family != L_AF_UNSPEC)
		CHECK(rtm->family == sn->family);
	want = rtm->family == L_AF_INET ? 4 : 16;
	CHECK(rtm->dst_len <= want * 8);
	if (rtm->dst_len != 0) {
		CHECK(attr_find(h, sizeof(*rtm), RTA_DST_, &len) != NULL);
		CHECK(len == want);
	}
	if (attr_find(h, sizeof(*rtm), RTA_GATEWAY_, &len) != NULL)
		CHECK(len == want);
	table = attr_u32(h, sizeof(*rtm), RTA_TABLE_, rtm->table);
	CHECK(table == rtm->table);
	if (sn->table != 0) {
		CHECK(table == (uint32_t)sn->table);
		CHECK((h->flags & F_DUMP_FILTERED) != 0);
	}
	if (sn->index != 0)
		CHECK(attr_u32(h, sizeof(*rtm), RTA_OIF_, 0) ==
		    (uint32_t)sn->index);
	sn->count++;
}

static void
seen_neigh(const struct nlh *h, void *arg)
{
	struct seen *sn = arg;
	const struct ndm *ndm = DATA(h);
	size_t len;

	CHECK(h->type == RTM_NEWNEIGH_);
	attr_check(h, sizeof(*ndm));
	CHECK(ndm->family == L_AF_INET || ndm->family == L_AF_INET6 ||
	    ndm->family == 7 /* bridge, on Linux */);
	if (sn->family != L_AF_UNSPEC)
		CHECK(ndm->family == sn->family);
	if (sn->index != 0)
		CHECK(ndm->ifindex == sn->index);
	CHECK(attr_find(h, sizeof(*ndm), NDA_DST_, &len) != NULL ||
	    ndm->family == 7);
	sn->count++;
}

/* Every kind of dump, for every family. */
static void
test_dump(void)
{
	static const int families[] = { L_AF_UNSPEC, L_AF_INET, L_AF_INET6 };
	static const struct {
		int type;
		void (*fn)(const struct nlh *, void *);
	} kinds[] = {
		{ RTM_GETADDR_, seen_addr },
		{ RTM_GETROUTE_, seen_route },
		{ RTM_GETNEIGH_, seen_neigh },
	};
	struct seen sn;
	uint32_t port, seq = 100;
	unsigned i, f;
	long links, n, total[3];
	int s;

	s = nl_open(&port);

	memset(&sn, 0, sizeof(sn));
	nl_dump_request(s, RTM_GETLINK_, L_AF_UNSPEC, ++seq);
	CHECK((links = nl_dump_read(s, seq, port, seen_link, &sn)) > 0);
	CHECK(have_nothing(s));
	/*
	 * Programs look for DONE at the head of a datagram only, so Linux
	 * sends it apart from the objects in these dumps.
	 */
	CHECK(dump_done_alone);
	/* ip link asks for AF_PACKET. */
	nl_dump_request(s, RTM_GETLINK_, L_AF_PACKET, ++seq);
	CHECK(nl_dump_read(s, seq, port, seen_link, &sn) == links);

	for (i = 0; i < __arraycount(kinds); i++) {
		for (f = 0; f < __arraycount(families); f++) {
			memset(&sn, 0, sizeof(sn));
			sn.family = families[f];
			nl_dump_request(s, kinds[i].type, families[f], ++seq);
			n = nl_dump_read(s, seq, port, kinds[i].fn, &sn);
			CHECK(n >= 0);
			CHECK(have_nothing(s));
			if (kinds[i].type == RTM_GETROUTE_ ||
			    (kinds[i].type == RTM_GETADDR_ &&
			    families[f] != L_AF_INET6))
				CHECK(dump_done_alone);
			total[f] = n;
		}
		if (!on_linux)
			CHECK(total[0] == total[1] + total[2]);
	}
	CHECK(close(s) == 0);
}

/* One object at a time. */
static void
test_getlink(void)
{
	struct req r;
	struct ifinfo ifi;
	const struct nlh *h;
	const struct ifinfo *got;
	uint32_t port;
	int s, e;
	size_t len;

	s = nl_open(&port);
	need_lo(s, port);

	memset(&ifi, 0, sizeof(ifi));
	ifi.index = lo_index;
	req_init(&r, RTM_GETLINK_, F_REQUEST, 1, &ifi, sizeof(ifi));
	nl_send(s, &r);
	h = recv_one(s);
	CHECK(h->type == RTM_NEWLINK_ && h->seq == 1 && h->pid == port);
	CHECK((h->flags & F_MULTI) == 0);
	attr_check(h, sizeof(*got));
	got = DATA(h);
	CHECK(got->index == lo_index);
	CHECK((got->flags & L_IFF_LOOPBACK) != 0);
	CHECK(have_nothing(s));

	/* By name, and acknowledged: the answer, then the ack. */
	ifi.index = 0;
	req_init(&r, RTM_GETLINK_, F_REQUEST | F_ACK, 2, &ifi, sizeof(ifi));
	req_attr(&r, IFLA_IFNAME_, lo_name, strlen(lo_name) + 1);
	nl_send(s, &r);
	h = recv_one(s);
	CHECK(h->type == RTM_NEWLINK_);
	CHECK(((const struct ifinfo *)DATA(h))->index == lo_index);
	CHECK(recv_error(s, &r, port, 0) == 0);
	CHECK(have_nothing(s));

	/* A name without its zero is still a name. */
	req_init(&r, RTM_GETLINK_, F_REQUEST, 3, &ifi, sizeof(ifi));
	req_attr(&r, IFLA_IFNAME_, lo_name, strlen(lo_name));
	nl_send(s, &r);
	h = recv_one(s);
	CHECK(h->type == RTM_NEWLINK_);
	CHECK(attr_find(h, sizeof(ifi), IFLA_IFNAME_, &len) != NULL);

	/* Not there. */
	ifi.index = 0x7ffffff;
	req_init(&r, RTM_GETLINK_, F_REQUEST, 4, &ifi, sizeof(ifi));
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == -L_ENODEV);
	ifi.index = 0;
	req_init(&r, RTM_GETLINK_, F_REQUEST, 5, &ifi, sizeof(ifi));
	req_attr(&r, IFLA_IFNAME_, "nosuch0", 8);
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == -L_ENODEV);
	/* A number is not a name for an index. */
	req_init(&r, RTM_GETLINK_, F_REQUEST, 7, &ifi, sizeof(ifi));
	req_attr(&r, IFLA_IFNAME_, "1", 2);
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == -L_ENODEV);

	/* Neither index nor name. */
	req_init(&r, RTM_GETLINK_, F_REQUEST, 6, &ifi, sizeof(ifi));
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == -L_EINVAL);

	/* A name too long for an interface. */
	req_init(&r, RTM_GETLINK_, F_REQUEST, 7, &ifi, sizeof(ifi));
	req_attr(&r, IFLA_IFNAME_, "a-name-much-too-long-to-be-one", 31);
	nl_send(s, &r);
	CHECK(recv_one(s)->type == T_ERROR);

	/* Addresses have no single get for IPv4. */
	{
		struct ifamsg ifa;

		memset(&ifa, 0, sizeof(ifa));
		ifa.family = L_AF_INET;
		ifa.index = lo_index;
		req_init(&r, RTM_GETADDR_, F_REQUEST, 8, &ifa, sizeof(ifa));
		nl_send(s, &r);
		e = recv_error(s, &r, port, 0);
		CHECK(e == -L_EOPNOTSUPP);
	}
	CHECK(have_nothing(s));

	/*
	 * if_nametoindex() and if_indextoname() are ioctls, not netlink,
	 * and have to tell of the same interfaces.
	 */
	{
		struct {
			char name[16];
			int index;
			char pad[20];
		} ifr;

		memset(&ifr, 0, sizeof(ifr));
		memcpy(ifr.name, lo_name, sizeof(ifr.name));
		CHECK(syscall(LINUX_SYS_ioctl, s, L_SIOCGIFINDEX,
		    P(&ifr)) == 0);
		CHECK(ifr.index == lo_index);
		memset(ifr.name, 0, sizeof(ifr.name));
		CHECK(syscall(LINUX_SYS_ioctl, s, L_SIOCGIFNAME,
		    P(&ifr)) == 0);
		CHECK(strcmp(ifr.name, lo_name) == 0);
		memcpy(ifr.name, "nosuchif0", 10);
		CHECK(syscall(LINUX_SYS_ioctl, s, L_SIOCGIFINDEX,
		    P(&ifr)) == -1 && errno == L_ENODEV);
		/* A name is a name, even one made of digits. */
		memcpy(ifr.name, "1", 2);
		CHECK(syscall(LINUX_SYS_ioctl, s, L_SIOCGIFINDEX,
		    P(&ifr)) == -1 && errno == L_ENODEV);
		CHECK(syscall(LINUX_SYS_ioctl, s, L_SIOCGIFINDEX, P(NULL)) ==
		    -1 && errno == L_EFAULT);
	}
	CHECK(close(s) == 0);
}

static const unsigned char v4lo[4] = { 127, 0, 0, 1 };
static const unsigned char v6lo[16] = { [15] = 1 };

static void
test_getroute(void)
{
	const void *last;
	struct req r;
	struct rtm rtm;
	const struct nlh *h;
	const struct rtm *got;
	const void *p;
	uint32_t port;
	size_t len, alen;
	int s, i;

	s = nl_open(&port);
	need_lo(s, port);

	for (i = 0; i < 2; i++) {
		memset(&rtm, 0, sizeof(rtm));
		rtm.family = i == 0 ? L_AF_INET : L_AF_INET6;
		alen = i == 0 ? 4 : 16;
		rtm.dst_len = alen * 8;
		req_init(&r, RTM_GETROUTE_, F_REQUEST, 1 + i, &rtm,
		    sizeof(rtm));
		req_attr(&r, RTA_DST_, i == 0 ? v4lo : v6lo, alen);
		nl_send(s, &r);
		h = recv_one(s);
		CHECK(h->type == RTM_NEWROUTE_);
		CHECK(h->seq == (uint32_t)(1 + i) && h->pid == port);
		CHECK((h->flags & F_MULTI) == 0);
		attr_check(h, sizeof(rtm));
		got = DATA(h);
		CHECK(got->family == rtm.family);
		CHECK(got->dst_len == rtm.dst_len);
		p = attr_find(h, sizeof(rtm), RTA_DST_, &len);
		CHECK(p != NULL && len == alen);
		CHECK(memcmp(p, i == 0 ? v4lo : v6lo, alen) == 0);
		CHECK(attr_u32(h, sizeof(rtm), RTA_OIF_, 0) ==
		    (uint32_t)lo_index);
		p = attr_find(h, sizeof(rtm), RTA_PREFSRC_, &len);
		CHECK(p != NULL && len == alen);
		CHECK(memcmp(p, i == 0 ? v4lo : v6lo, alen) == 0);
		/*
		 * Programs read short (nmap leaves off the last bytes):
		 * what matters does not come last.
		 */
		last = attr_find(h, sizeof(rtm), RTA_CACHEINFO_, &len);
		CHECK(last != NULL && len == 32);
		CHECK((const char *)last > (const char *)p);
		CHECK((const char *)last > (const char *)attr_find(h,
		    sizeof(rtm), RTA_OIF_, NULL));
		CHECK(have_nothing(s));
	}

	/* An address of the wrong size. */
	memset(&rtm, 0, sizeof(rtm));
	rtm.family = L_AF_INET;
	rtm.dst_len = 32;
	req_init(&r, RTM_GETROUTE_, F_REQUEST, 5, &rtm, sizeof(rtm));
	req_attr(&r, RTA_DST_, v6lo, 3);
	nl_send(s, &r);
	CHECK(recv_one(s)->type == T_ERROR);

	/* A header cut short. */
	req_init(&r, RTM_GETROUTE_, F_REQUEST, 6, &rtm, 4);
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == -L_EINVAL);

	/* A family without routes. */
	rtm.family = 200;
	req_init(&r, RTM_GETROUTE_, F_REQUEST, 7, &rtm, sizeof(rtm));
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == -L_EOPNOTSUPP);
	CHECK(have_nothing(s));
	CHECK(close(s) == 0);
}

/* NETLINK_GET_STRICT_CHK: full headers, and filters that work. */
static void
test_strict(void)
{
	struct req r;
	struct ifamsg ifa;
	struct rtm rtm;
	struct ndm ndm;
	struct ifinfo ifi;
	struct seen sn;
	uint32_t port, table, oif;
	int s;

	s = nl_open(&port);
	need_lo(s, port);
	CHECK(l_setint(s, L_SOL_NETLINK, NL_GET_STRICT_CHK, 1) == 0);

	/* The short header glibc sends is not enough any more. */
	nl_dump_request(s, RTM_GETADDR_, L_AF_INET, 1);
	CHECK(nl_dump_read(s, 1, port, NULL, NULL) == -L_EINVAL);
	nl_dump_request(s, RTM_GETROUTE_, L_AF_INET, 2);
	CHECK(nl_dump_read(s, 2, port, NULL, NULL) == -L_EINVAL);

	/* Addresses of one interface. */
	memset(&ifa, 0, sizeof(ifa));
	ifa.index = lo_index;
	req_init(&r, RTM_GETADDR_, F_REQUEST | F_DUMP, 3, &ifa, sizeof(ifa));
	nl_send(s, &r);
	memset(&sn, 0, sizeof(sn));
	sn.index = lo_index;
	CHECK(nl_dump_read(s, 3, port, seen_addr, &sn) >= 2);
	ifa.index = 0x7ffffff;
	req_init(&r, RTM_GETADDR_, F_REQUEST | F_DUMP, 4, &ifa, sizeof(ifa));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 4, port, NULL, NULL) == -L_ENODEV);
	ifa.index = 0;
	ifa.prefixlen = 8;
	req_init(&r, RTM_GETADDR_, F_REQUEST | F_DUMP, 5, &ifa, sizeof(ifa));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 5, port, NULL, NULL) == -L_EINVAL);

	/* Routes of one table, as ip route asks for them. */
	memset(&rtm, 0, sizeof(rtm));
	rtm.family = L_AF_INET;
	table = T_LOCAL;
	req_init(&r, RTM_GETROUTE_, F_REQUEST | F_DUMP, 6, &rtm, sizeof(rtm));
	req_attr(&r, RTA_TABLE_, &table, sizeof(table));
	nl_send(s, &r);
	memset(&sn, 0, sizeof(sn));
	sn.family = L_AF_INET;
	sn.table = T_LOCAL;
	CHECK(nl_dump_read(s, 6, port, seen_route, &sn) >= 1);

	/* ...by the header's field too. */
	rtm.table = T_LOCAL;
	req_init(&r, RTM_GETROUTE_, F_REQUEST | F_DUMP, 7, &rtm, sizeof(rtm));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 7, port, seen_route, &sn) >= 1);

	/* Through one interface. */
	rtm.table = 0;
	oif = lo_index;
	req_init(&r, RTM_GETROUTE_, F_REQUEST | F_DUMP, 8, &rtm, sizeof(rtm));
	req_attr(&r, RTA_OIF_, &oif, sizeof(oif));
	nl_send(s, &r);
	sn.table = 0;
	sn.index = lo_index;
	CHECK(nl_dump_read(s, 8, port, seen_route, &sn) >= 0);

	rtm.dst_len = 8;
	req_init(&r, RTM_GETROUTE_, F_REQUEST | F_DUMP, 9, &rtm, sizeof(rtm));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 9, port, NULL, NULL) == -L_EINVAL);

	/* Neighbours of one interface are asked for with an attribute. */
	memset(&ndm, 0, sizeof(ndm));
	ndm.family = L_AF_INET;
	oif = lo_index;
	req_init(&r, RTM_GETNEIGH_, F_REQUEST | F_DUMP, 10, &ndm,
	    sizeof(ndm));
	req_attr(&r, NDA_IFINDEX_, &oif, sizeof(oif));
	nl_send(s, &r);
	memset(&sn, 0, sizeof(sn));
	sn.family = L_AF_INET;
	sn.index = lo_index;
	CHECK(nl_dump_read(s, 10, port, seen_neigh, &sn) >= 0);
	ndm.ifindex = lo_index;
	req_init(&r, RTM_GETNEIGH_, F_REQUEST | F_DUMP, 11, &ndm,
	    sizeof(ndm));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 11, port, NULL, NULL) == -L_EINVAL);

	/* Links take no filter in their header. */
	memset(&ifi, 0, sizeof(ifi));
	req_init(&r, RTM_GETLINK_, F_REQUEST | F_DUMP, 12, &ifi, sizeof(ifi));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 12, port, NULL, NULL) > 0);
	ifi.index = lo_index;
	req_init(&r, RTM_GETLINK_, F_REQUEST | F_DUMP, 13, &ifi, sizeof(ifi));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 13, port, NULL, NULL) == -L_EINVAL);
	CHECK(have_nothing(s));
	CHECK(close(s) == 0);
}

static const int modifications[] = {
	RTM_NEWLINK_, RTM_DELLINK_, RTM_SETLINK_,
	RTM_NEWADDR_, RTM_DELADDR_,
	RTM_NEWROUTE_, RTM_DELROUTE_,
	RTM_NEWNEIGH_, RTM_DELNEIGH_,
};

/*
 * Requests to change something are refused, with an error, whether or not an
 * acknowledgement was asked for.  The message names the loopback interface
 * and nothing else, so that a kernel that acted on it would have little to
 * do; on Linux this only runs without privilege.
 */
static void
refused(int e)
{
	struct req r;
	struct ifinfo ifi;
	uint32_t port;
	unsigned i;
	int s;

	s = nl_open(&port);
	need_lo(s, port);
	for (i = 0; i < __arraycount(modifications); i++) {
		memset(&ifi, 0, sizeof(ifi));
		ifi.index = lo_index;
		req_init(&r, modifications[i], F_REQUEST, 2 * i + 1, &ifi,
		    sizeof(ifi));
		nl_send(s, &r);
		CHECK(recv_error(s, &r, port, 0) == -e);
		req_init(&r, modifications[i],
		    F_REQUEST | F_ACK | F_CREATE | F_EXCL, 2 * i + 2, &ifi,
		    sizeof(ifi));
		nl_send(s, &r);
		CHECK(recv_error(s, &r, port, 0) == -e);
		CHECK(have_nothing(s));
	}
	CHECK(close(s) == 0);
}

static void
test_modify(void)
{
	if (on_linux)
		return;
	refused(L_EOPNOTSUPP);
}

/* Dumps need no privilege; changes are refused for lack of it. */
static void
test_unpriv(void)
{
	if (syscall(LINUX_SYS_getuid) == 0)
		CHECK(syscall(LINUX_SYS_setresuid, 32767, 32767, 32767) == 0);
	CHECK(syscall(LINUX_SYS_getuid) != 0);
	test_dump();
	refused(L_EPERM);
}

/* Get and read requests that this kernel does not answer. */
static void
test_unsupported(void)
{
	static const int types[] = { RTM_GETRULE_, RTM_GETQDISC_, 42, 46, 66 };
	struct req r;
	uint32_t port;
	unsigned i;
	uint8_t fam = 7;	/* bridge */
	int s;

	if (on_linux)
		return;
	s = nl_open(&port);
	for (i = 0; i < __arraycount(types); i++) {
		nl_dump_request(s, types[i], L_AF_UNSPEC, i + 1);
		CHECK(nl_dump_read(s, i + 1, port, NULL, NULL) ==
		    -L_EOPNOTSUPP);
		CHECK(have_nothing(s));
	}
	/* Bridge views of links and neighbours are not there either. */
	req_init(&r, RTM_GETLINK_, F_REQUEST | F_DUMP, 10, &fam, 1);
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 10, port, NULL, NULL) == -L_EOPNOTSUPP);
	req_init(&r, RTM_GETNEIGH_, F_REQUEST | F_DUMP, 11, &fam, 1);
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 11, port, NULL, NULL) == -L_EOPNOTSUPP);
	CHECK(close(s) == 0);
}

/*
 * A dump much larger than the buffers: "large <ifindex> <addresses>" expects
 * the interface to have that many IPv4 addresses.
 */
static unsigned large_index;

static void
count_index(const struct nlh *h, void *arg)
{
	const struct ifamsg *ifa = DATA(h);

	attr_check(h, sizeof(*ifa));
	if (ifa->index == large_index)
		(*(long *)arg)++;
}

static void
test_large(unsigned index, long want)
{
	struct req r;
	uint32_t port;
	long got, n;
	int s, i, round;

	large_index = index;
	s = nl_open(&port);
	for (round = 0; round < 2; round++) {
		/* Then with the smallest receive buffer there is. */
		if (round == 1)
			CHECK(l_setint(s, L_SOL_SOCKET, L_SO_RCVBUF, 1) == 0);
		got = 0;
		nl_dump_request(s, RTM_GETADDR_, L_AF_INET, 1 + round);
		CHECK(nl_dump_read(s, 1 + round, port, count_index, &got) >=
		    want);
		CHECK(got == want);
		CHECK(dump_datagrams > 2);
		CHECK(have_nothing(s));
	}

	/*
	 * A datagram that cannot be copied out is lost, but the dump goes
	 * on.
	 */
	nl_dump_request(s, RTM_GETADDR_, L_AF_INET, 4);
	CHECK(l_recv(s, (void *)1, sizeof(big), 0) == -1 && errno == L_EFAULT);
	CHECK(l_recv(s, big, sizeof(big), L_MSG_DONTWAIT) > 0);
	while (l_recv(s, big, sizeof(big), L_MSG_DONTWAIT) > 0)
		continue;
	CHECK(errno == L_EAGAIN);

	/*
	 * While one dump is being read, another is turned away; the first
	 * goes on to its end.
	 */
	nl_dump_request(s, RTM_GETADDR_, L_AF_INET, 5);
	CHECK(l_recv(s, big, sizeof(big), 0) > 0);
	req_init(&r, RTM_GETLINK_, F_REQUEST | F_DUMP, 6, "", 1);
	nl_send(s, &r);
	for (n = 0, i = 0;;) {
		const struct nlh *h;
		unsigned off;
		long len;

		len = l_recv(s, big, sizeof(big), L_MSG_DONTWAIT);
		if (len < 0) {
			CHECK(errno == L_EAGAIN || errno == 105 /* ENOBUFS */);
			if (errno == L_EAGAIN)
				break;
			continue;
		}
		for (off = 0; off < len; off += ALIGN4(h->len)) {
			h = (const struct nlh *)(big + off);
			CHECK(h->len >= HDRLEN && h->len <= len - off);
			if (h->seq == 6) {
				int e;

				CHECK(h->type == T_ERROR);
				memcpy(&e, DATA(h), sizeof(e));
				CHECK(e == -L_EBUSY);
				i++;
			} else if (h->type == T_DONE) {
				n++;
			}
		}
	}
	CHECK(n == 1);
	if (!on_linux)
		CHECK(i == 1);
	CHECK(close(s) == 0);

	/* Closing with a dump unread, many times over. */
	for (i = 0; i < 500; i++) {
		s = nl_open(NULL);
		CHECK(l_setint(s, L_SOL_SOCKET, L_SO_RCVBUF, 4096) == 0);
		nl_dump_request(s, RTM_GETADDR_, L_AF_INET, 1);
		if (i % 2 == 0)
			CHECK(l_recv(s, big, sizeof(big), 0) > 0);
		CHECK(close(s) == 0);
	}
}

static void
stress_one(const struct nlh *h, void *arg)
{
	const struct ifinfo *ifi;

	switch (h->type) {
	case RTM_NEWLINK_:
		ifi = DATA(h);
		attr_check(h, sizeof(*ifi));
		if (ifi->flags & L_IFF_LOOPBACK)
			*(int *)arg = 1;
		break;
	case RTM_NEWADDR_:
		attr_check(h, sizeof(struct ifamsg));
		break;
	case RTM_NEWROUTE_:
		attr_check(h, sizeof(struct rtm));
		break;
	case RTM_NEWNEIGH_:
		attr_check(h, sizeof(struct ndm));
		break;
	default:
		CHECK(!"message type");
	}
}

/* "stress <rounds>": every dump, over and over, while things change. */
static void
test_stress(long rounds)
{
	static const int types[] = {
		RTM_GETLINK_, RTM_GETADDR_, RTM_GETROUTE_, RTM_GETNEIGH_
	};
	uint32_t port, seq = 0;
	long i, n;
	unsigned t;
	int s, lo;

	dump_may_be_disturbed = 1;
	s = nl_open(&port);
	for (i = 0; i < rounds; i++) {
		for (t = 0; t < __arraycount(types); t++) {
			lo = 0;
			nl_dump_request(s, types[t], L_AF_UNSPEC, ++seq);
			n = nl_dump_read(s, seq, port, stress_one, &lo);
			CHECK(n >= 0);
			if (types[t] == RTM_GETLINK_)
				CHECK(lo == 1);
		}
	}
	CHECK(close(s) == 0);
}

/*
 * "hold <program> [args]": open a route socket, leave a dump unread, and
 * become that program with the socket still open.
 */
static void
test_hold(char **argv)
{
	uint32_t port;
	int s;

	s = nl_open(&port);
	nl_dump_request(s, RTM_GETLINK_, L_AF_UNSPEC, 1);
	(void)syscall(LINUX_SYS_execve, P(argv[0]), P(argv), P(nl_envp));
	CHECK(!"execve");
}

/*
 * The filters of dumps that test_strict() has not seen: what is accepted,
 * what is filtered out, and what can not be asked.
 */
static void
seen_clone(const struct nlh *h, void *arg __unused)
{

	CHECK(h->type == RTM_NEWROUTE_);
	CHECK((((const struct rtm *)DATA(h))->flags & L_RTM_F_CLONED) != 0);
}

static void
test_filters(void)
{
	struct req r;
	struct rtm rtm;
	struct ndm ndm;
	struct ifinfo ifi;
	uint32_t port, v;
	int s;

	s = nl_open(&port);
	need_lo(s, port);
	CHECK(l_setint(s, L_SOL_NETLINK, NL_GET_STRICT_CHK, 1) == 0);

	/* What ip link sends along is accepted. */
	memset(&ifi, 0, sizeof(ifi));
	req_init(&r, RTM_GETLINK_, F_REQUEST | F_DUMP, 1, &ifi, sizeof(ifi));
	v = 1;
	req_attr(&r, IFLA_EXT_MASK_, &v, sizeof(v));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 1, port, NULL, NULL) > 0);

	/* Only the cache of routes is asked for. */
	memset(&rtm, 0, sizeof(rtm));
	rtm.family = L_AF_INET;
	rtm.flags = L_RTM_F_CLONED;
	req_init(&r, RTM_GETROUTE_, F_REQUEST | F_DUMP, 2, &rtm, sizeof(rtm));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 2, port, seen_clone, NULL) >= 0);

	/* Routes through an interface that is not there. */
	rtm.flags = 0;
	req_init(&r, RTM_GETROUTE_, F_REQUEST | F_DUMP, 3, &rtm, sizeof(rtm));
	v = 0x7ffffff;
	req_attr(&r, RTA_OIF_, &v, sizeof(v));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 3, port, NULL, NULL) == -L_ENODEV);

	/* Neighbours on one: none, which here is not an error. */
	memset(&ndm, 0, sizeof(ndm));
	ndm.family = L_AF_INET;
	req_init(&r, RTM_GETNEIGH_, F_REQUEST | F_DUMP, 4, &ndm, sizeof(ndm));
	req_attr(&r, NDA_IFINDEX_, &v, sizeof(v));
	nl_send(s, &r);
	CHECK(nl_dump_read(s, 4, port, NULL, NULL) == 0);

	/*
	 * Which interfaces are members of which is not told here, so
	 * asking for the members of one is refused rather than answered
	 * with nothing.
	 */
	if (!on_linux) {
		v = lo_index;
		req_init(&r, RTM_GETLINK_, F_REQUEST | F_DUMP, 5, &ifi,
		    sizeof(ifi));
		req_attr(&r, IFLA_MASTER_, &v, sizeof(v));
		nl_send(s, &r);
		CHECK(nl_dump_read(s, 5, port, NULL, NULL) == -L_EOPNOTSUPP);
		req_init(&r, RTM_GETNEIGH_, F_REQUEST | F_DUMP, 6, &ndm,
		    sizeof(ndm));
		req_attr(&r, NDA_MASTER_, &v, sizeof(v));
		nl_send(s, &r);
		CHECK(nl_dump_read(s, 6, port, NULL, NULL) == -L_EOPNOTSUPP);
	}
	CHECK(have_nothing(s));
	CHECK(close(s) == 0);
}

/*
 * Replies that do not fit into the receive buffer are lost, and the socket
 * says so, once.
 */
static void
test_overrun(void)
{
	struct req r;
	uint32_t port;
	long len, got, lost;
	int s, i;

	s = nl_open(&port);
	CHECK(l_setint(s, L_SOL_SOCKET, L_SO_RCVBUF, 0) == 0);
	req_init(&r, T_NOOP, F_REQUEST | F_ACK, 0, NULL, 0);
	for (i = 1; i <= 2000; i++) {
		r.u.h.seq = i;
		nl_send(s, &r);
	}
	for (got = lost = 0;;) {
		len = l_recv(s, big, sizeof(big), L_MSG_DONTWAIT);
		if (len > 0)
			got++;
		else if (len == -1 && errno == L_ENOBUFS)
			lost++;
		else
			break;
	}
	CHECK(errno == L_EAGAIN);
	CHECK(got > 0 && got < 2000);
	CHECK(lost == 1);
	/* The socket is as good as before. */
	r.u.h.seq = 3000;
	nl_send(s, &r);
	CHECK(recv_error(s, &r, port, 0) == 0);
	CHECK(have_nothing(s));
	CHECK(close(s) == 0);
}

/*
 * Why there is no route.  The caller has made unreachable and blackhole
 * routes to the documentation addresses below.
 */
static void
test_routeerr(void)
{
	static const struct {
		int family, error;
		unsigned char addr[16];
	} w[] = {
		{ L_AF_INET, L_EHOSTUNREACH, { 203, 0, 113, 1 } },
		{ L_AF_INET, L_EINVAL, { 203, 0, 113, 65 } },
		{ L_AF_INET6, L_EHOSTUNREACH,
		    { 0x20, 1, 0x0d, 0xb8, 0xde, 0xad, [15] = 1 } },
		{ L_AF_INET6, L_EINVAL,
		    { 0x20, 1, 0x0d, 0xb8, 0xbe, 0xef, [15] = 1 } },
	};
	struct req r;
	struct rtm rtm;
	uint32_t port;
	unsigned i;
	size_t alen;
	int s;

	s = nl_open(&port);
	for (i = 0; i < __arraycount(w); i++) {
		alen = w[i].family == L_AF_INET ? 4 : 16;
		memset(&rtm, 0, sizeof(rtm));
		rtm.family = w[i].family;
		rtm.dst_len = alen * 8;
		req_init(&r, RTM_GETROUTE_, F_REQUEST, i + 1, &rtm,
		    sizeof(rtm));
		req_attr(&r, RTA_DST_, w[i].addr, alen);
		nl_send(s, &r);
		CHECK(recv_error(s, &r, port, 0) == -w[i].error);
	}
	CHECK(have_nothing(s));
	CHECK(close(s) == 0);
}

/* connect() leaves the kernel the peer of a netlink socket. */
static void
test_disconnect(void)
{
	struct snl sa = { .family = L_AF_UNSPEC };
	struct req r;
	uint32_t port;
	int s;

	(void)syscall(LINUX_SYS_alarm, 30);
	s = nl_open(&port);
	CHECK(syscall(LINUX_SYS_connect, s, P(&sa), sizeof(sa)) == 0);
	req_init(&r, T_NOOP, F_REQUEST | F_ACK, 1, NULL, 0);
	CHECK(l_sendto(s, r.u.b, r.u.h.len, 0, NULL, 0) == (long)r.u.h.len);
	CHECK(recv_error(s, &r, port, 0) == 0);

	/* A refused one changes nothing. */
	sa.family = L_AF_INET;
	CHECK(syscall(LINUX_SYS_connect, s, P(&sa), sizeof(sa)) == -1 &&
	    errno == L_EINVAL);
	r.u.h.seq = 2;
	CHECK(l_sendto(s, r.u.b, r.u.h.len, 0, NULL, 0) == (long)r.u.h.len);
	CHECK(recv_error(s, &r, port, 0) == 0);
	CHECK(have_nothing(s));
	CHECK(close(s) == 0);
}

struct llinger {
	int onoff, seconds;
};

static int
linger_socket(int seconds)
{
	struct llinger lg = { 1, seconds };
	int s;

	s = nl_open(NULL);
	CHECK(l_setsockopt(s, L_SOL_SOCKET, L_SO_LINGER, &lg,
	    sizeof(lg)) == 0);
	return s;
}

/* SO_LINGER has nothing to wait for on close(). */
static void
test_linger(void)
{
	long pid;
	int status = -1;

	/* Ends us should a close() never come back. */
	(void)syscall(LINUX_SYS_alarm, 30);
	CHECK(close(linger_socket(0)) == 0);
	CHECK(close(linger_socket(3600)) == 0);

	/* The same when it is an exit that closes. */
	CHECK((pid = syscall(LINUX_SYS_fork)) >= 0);
	if (pid == 0) {
		(void)linger_socket(0);
		(void)linger_socket(3600);
		(void)syscall(LINUX_SYS_exit_group, 0);
	}
	CHECK(syscall(LINUX_SYS_wait4, pid, P(&status), 0, 0) == pid);
	CHECK(status == 0);
}

/*
 * What one user leaves unread does not stop another's requests.  Run as
 * root, with enough routes for a dump not to fit one receive buffer.
 */
static void
test_quota(void)
{
	const struct {
		uint64_t cur, max;
	} nofile = { 2048, 2048 };
	int up[2], down[2], i, s, status = -1;
	uint32_t port;
	long pid, n;
	char c;

	(void)syscall(LINUX_SYS_alarm, 120);
	CHECK(syscall(LINUX_SYS_setrlimit, L_RLIMIT_NOFILE, P(&nofile)) == 0);
	CHECK(syscall(LINUX_SYS_pipe2, P(up), 0) == 0);
	CHECK(syscall(LINUX_SYS_pipe2, P(down), 0) == 0);
	CHECK((pid = syscall(LINUX_SYS_fork)) >= 0);
	if (pid == 0) {
		CHECK(close(down[1]) == 0);
		CHECK(syscall(LINUX_SYS_setuid, 32767) == 0);
		for (i = 0; i < 1500; i++) {
			s = nl_open(NULL);
			CHECK(l_setint(s, L_SOL_SOCKET, L_SO_RCVBUF, 1) == 0);
			nl_dump_request(s, RTM_GETROUTE_, L_AF_INET, 1);
			n = l_recv(s, big, sizeof(big),
			    L_MSG_PEEK | L_MSG_DONTWAIT);
			if (n < 0) {
				CHECK(errno == L_ENOBUFS);
				break;
			}
		}
		/* The limit was reached. */
		CHECK(i < 1500);
		CHECK(syscall(LINUX_SYS_write, up[1], P("x"), 1) == 1);
		(void)syscall(LINUX_SYS_read, down[0], P(&c), 1);
		(void)syscall(LINUX_SYS_exit_group, 0);
	}
	CHECK(close(up[1]) == 0);
	CHECK(syscall(LINUX_SYS_read, up[0], P(&c), 1) == 1);

	s = nl_open(&port);
	nl_dump_request(s, RTM_GETROUTE_, L_AF_INET, 2);
	CHECK(nl_dump_read(s, 2, port, NULL, NULL) > 100);
	CHECK(close(s) == 0);

	CHECK(close(down[1]) == 0);
	CHECK(syscall(LINUX_SYS_wait4, pid, P(&status), 0, 0) == pid);
	CHECK(status == 0);
}

int
nl_main(int argc, char **argv)
{
	const char *what;

	if (argc > 1 && strcmp(argv[1], "-l") == 0) {
		on_linux = 1;
		argv++;
		argc--;
	}
	CHECK(argc > 1);
	what = argv[1];

	if (strcmp(what, "socket") == 0)
		test_socket();
	else if (strcmp(what, "bind") == 0)
		test_bind();
	else if (strcmp(what, "ack") == 0)
		test_ack();
	else if (strcmp(what, "malformed") == 0)
		test_malformed();
	else if (strcmp(what, "trunc") == 0)
		test_trunc();
	else if (strcmp(what, "poll") == 0)
		test_poll();
	else if (strcmp(what, "dump") == 0)
		test_dump();
	else if (strcmp(what, "getlink") == 0)
		test_getlink();
	else if (strcmp(what, "getroute") == 0)
		test_getroute();
	else if (strcmp(what, "strict") == 0)
		test_strict();
	else if (strcmp(what, "filters") == 0)
		test_filters();
	else if (strcmp(what, "overrun") == 0)
		test_overrun();
	else if (strcmp(what, "routeerr") == 0)
		test_routeerr();
	else if (strcmp(what, "modify") == 0)
		test_modify();
	else if (strcmp(what, "unpriv") == 0)
		test_unpriv();
	else if (strcmp(what, "disconnect") == 0)
		test_disconnect();
	else if (strcmp(what, "linger") == 0)
		test_linger();
	else if (strcmp(what, "quota") == 0)
		test_quota();
	else if (strcmp(what, "unsupported") == 0)
		test_unsupported();
	else if (strcmp(what, "large") == 0 && argc == 4)
		test_large(parse_u(argv[2]), parse_u(argv[3]));
	else if (strcmp(what, "stress") == 0 && argc == 3)
		test_stress(parse_u(argv[2]));
	else if (strcmp(what, "hold") == 0 && argc > 2)
		test_hold(argv + 2);
	else
		CHECK(!"known check");
	return 0;
}
