/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Options and control messages of sockets, with the numbers and structures
 * that Linux programs have for them.
 * Exits with the line of the first check that fails.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>
#include <compat/linux/common/linux_errno.h>
#include <compat/linux/common/linux_fcntl.h>

#define	CHECK(x)	do {						\
	if (!(x))							\
		exit(__LINE__);						\
} while (0)
#define	OK(x)		CHECK((x) == 0)
#define	FAILS(e, x)	CHECK((x) == -1 && errno == (e))
#define	P(x)		((register_t)(x))

#define	AF_UNIX		1
#define	AF_INET		2
#define	AF_INET6	10
#define	SOCK_STREAM	1
#define	SOCK_DGRAM	2
#define	SOL_SOCKET	1
#define	SO_SNDBUF	7
#define	SO_RCVBUF	8
#define	SO_PRIORITY	12
#define	SO_REUSEPORT	15
#define	SO_PASSCRED	16
#define	SO_PEERCRED	17
#define	SO_TIMESTAMP	29
#define	SCM_RIGHTS	1
#define	SCM_CREDENTIALS	2
#define	IP_TTL		2
#define	IP_PKTINFO	8
#define	IP_RECVTTL	12
#define	IPV6_UNICAST_HOPS 16
#define	IPV6_V6ONLY	26
#define	IPV6_RECVPKTINFO 49
#define	IPV6_PKTINFO	50
#define	IPV6_RECVHOPLIMIT 51
#define	IPV6_HOPLIMIT	52

#define	socket(d, t)	(int)syscall(LINUX_SYS_socket, d, t, 0)
#define	bind(s, a)	(int)syscall(LINUX_SYS_bind, s, P(&(a)), sizeof(a))
#define	getsockname(s, a, n) \
	(int)syscall(LINUX_SYS_getsockname, s, P(&(a)), P(&(n)))
#define	setopt(s, l, o, v) \
	(int)syscall(LINUX_SYS_setsockopt, s, l, o, P(&(v)), sizeof(v))
#define	getopt(s, l, o, v, n) \
	(int)syscall(LINUX_SYS_getsockopt, s, l, o, P(&(v)), P(&(n)))

struct ucred { int pid; unsigned uid, gid; };
struct iov { void *base; size_t len; };
struct msg {
	void *name; int namelen; struct iov *iov; size_t iovlen;
	void *control; size_t controllen; int flags;
};
struct cmsg { size_t len; int level, type; unsigned char data[]; };
struct sin { unsigned short family, port; unsigned addr; char zero[8]; };
struct sin6 {
	unsigned short family, port; unsigned flow;
	unsigned char addr[16]; unsigned scope;
};
struct in_pktinfo { int ifindex; unsigned spec_dst, addr; };
struct in6_pktinfo { unsigned char addr[16]; int ifindex; };

static union { unsigned char b[512]; size_t align; } ctl;
static char data[16];
static struct iov iov = { data, sizeof(data) };
static struct msg msg;

static const struct cmsg *
find(int level, int type)
{
	const struct cmsg *c;
	size_t off;

	for (off = 0; off + sizeof(*c) <= msg.controllen;
	    off += (c->len + 7) & ~(size_t)7) {
		c = (const void *)&ctl.b[off];
		if (c->len < sizeof(*c))
			break;
		if (c->level == level && c->type == type)
			return c;
	}
	return 0;
}

static int
recvmsg(int s, size_t space)
{

	msg = (struct msg){ .iov = &iov, .iovlen = 1, .control = &ctl,
	    .controllen = space };
	return (int)syscall(LINUX_SYS_recvmsg, s, P(&msg), 0);
}

static void
local(void)
{
	const int one = 1, pid = (int)syscall(LINUX_SYS_getpid);
	struct ucred cred;
	struct cmsg *c = (void *)&ctl;
	const struct cmsg *r;
	int s[2], n;

	OK(syscall(LINUX_SYS_socketpair, AF_UNIX, SOCK_STREAM, 0, P(s)));
	cred = (struct ucred){ -5, 12345, 12345 };
	n = sizeof(cred);
	OK(getopt(s[0], SOL_SOCKET, SO_PEERCRED, cred, n));
	CHECK(n == sizeof(cred) && cred.pid == pid);
	CHECK(cred.uid == (unsigned)syscall(LINUX_SYS_geteuid));

	/* The kernel says who it was, and what we say is not passed on. */
	OK(setopt(s[1], SOL_SOCKET, SO_PASSCRED, one));
	c->len = sizeof(*c) + sizeof(cred);
	c->level = SOL_SOCKET;
	c->type = SCM_CREDENTIALS;
	*(struct ucred *)c->data = cred;
	msg = (struct msg){ .iov = &iov, .iovlen = 1, .control = &ctl,
	    .controllen = 32 };
	CHECK(syscall(LINUX_SYS_sendmsg, s[0], P(&msg), 0) == sizeof(data));
	CHECK(recvmsg(s[1], sizeof(ctl)) == sizeof(data));
	CHECK((r = find(SOL_SOCKET, SCM_CREDENTIALS)) != 0);
	CHECK(r->len == sizeof(*r) + sizeof(cred));
	CHECK(((const struct ucred *)r->data)->pid == pid);

	/* Files after credentials arrive. */
	c->len = sizeof(*c) + sizeof(cred);
	c->level = SOL_SOCKET;
	c->type = SCM_CREDENTIALS;
	*(struct ucred *)c->data = cred;
	c = (void *)&ctl.b[32];
	c->len = sizeof(*c) + sizeof(int);
	c->level = SOL_SOCKET;
	c->type = SCM_RIGHTS;
	*(int *)c->data = s[0];
	msg = (struct msg){ .iov = &iov, .iovlen = 1, .control = &ctl,
	    .controllen = 32 + 24 };
	CHECK(syscall(LINUX_SYS_sendmsg, s[0], P(&msg), 0) == sizeof(data));
	CHECK(recvmsg(s[1], sizeof(ctl)) == sizeof(data));
	CHECK((r = find(SOL_SOCKET, SCM_RIGHTS)) != 0);
	CHECK(r->len == sizeof(*r) + sizeof(int));
	CHECK(fcntl(*(const int *)r->data, LINUX_F_GETFD, 0) == 0);
	OK(close(*(const int *)r->data));

	/* Files that arrive with close-on-exec, and only our own flags. */
	c = (void *)&ctl;
	c->len = sizeof(*c) + sizeof(int);
	c->level = SOL_SOCKET;
	c->type = SCM_RIGHTS;
	*(int *)c->data = s[0];
	msg = (struct msg){ .iov = &iov, .iovlen = 1, .control = &ctl,
	    .controllen = 24 };
	CHECK(syscall(LINUX_SYS_sendmsg, s[0], P(&msg), 0x8000) ==
	    sizeof(data));				/* MSG_MORE */
	msg = (struct msg){ .iov = &iov, .iovlen = 1, .control = &ctl,
	    .controllen = sizeof(ctl) };
	CHECK(syscall(LINUX_SYS_recvmsg, s[1], P(&msg), 0x40000040) ==
	    sizeof(data));		/* MSG_CMSG_CLOEXEC | MSG_DONTWAIT */
	CHECK((msg.flags & ~0x40000000) == 0);
	CHECK((r = find(SOL_SOCKET, SCM_RIGHTS)) != 0);
	CHECK(fcntl(*(const int *)r->data, LINUX_F_GETFD, 0) == 1);
	OK(close(*(const int *)r->data));

	OK(close(s[0]));
	OK(close(s[1]));
}

/*
 * Several messages at a time, to a socket that isn't connected.
 */
static void
many(int s, int s2, struct sin *to)
{
	static struct { struct msg hdr; unsigned len; } mm[3];
	static struct sin from[3];
	static char in[3][8];
	struct iov iv[3];
	int i;

	for (i = 0; i < 3; i++) {
		iv[i] = (struct iov){ data, i + 3 };
		mm[i].hdr = (struct msg){ .name = to, .namelen = sizeof(*to),
		    .iov = &iv[i], .iovlen = 1 };
	}
	CHECK(syscall(LINUX_SYS_sendmmsg, s, P(mm), 3, 0) == 3);
	CHECK(mm[0].len == 3 && mm[2].len == 5);

	/* The last one doesn't fit. */
	for (i = 0; i < 3; i++) {
		iv[i] = (struct iov){ in[i], 4 };
		mm[i].hdr = (struct msg){ .name = &from[i],
		    .namelen = sizeof(from[i]), .iov = &iv[i], .iovlen = 1 };
	}
	/* MSG_WAITFORONE */
	CHECK(syscall(LINUX_SYS_recvmmsg, s2, P(mm), 2, 0x10000, 0) == 2);
	CHECK(mm[0].len == 3 && mm[1].len == 4);
	/* Linux says that the control messages are lost; allow for that. */
	CHECK((mm[0].hdr.flags & ~8) == 0 && (mm[1].hdr.flags & ~8) == 0);
	CHECK(mm[0].hdr.namelen == sizeof(from[0]));
	CHECK(from[1].family == AF_INET && from[1].addr == to->addr);
	CHECK(syscall(LINUX_SYS_recvmmsg, s2, P(mm), 1, 0, 0) == 1);
	CHECK(mm[0].len == 4 && (mm[0].hdr.flags & ~8) == 0x20);
							/* MSG_TRUNC */

	/* MSG_CONFIRM, and the queue of errors */
	CHECK(syscall(LINUX_SYS_sendto, s, P(data), 1, 0x800, P(to),
	    sizeof(*to)) == 1);
	FAILS(LINUX_EAGAIN,
	    syscall(LINUX_SYS_recvfrom, s, P(data), 1, 0x2000, 0, 0));
	CHECK(syscall(LINUX_SYS_recvfrom, s2, P(data), 1, 0, 0, 0) == 1);

	/* MSG_DONTWAIT */
	FAILS(LINUX_EAGAIN,
	    syscall(LINUX_SYS_recvmmsg, s2, P(mm), 3, 0x40, 0));
}

static void
inet(void)
{
	const int one = 1, ttl = 33;
	const struct in_pktinfo *pi;
	const struct cmsg *r;
	struct cmsg *c = (void *)&ctl;
	struct sin sin = { .family = AF_INET, .addr = 0x0100007f }, from;
	int n, v, s, s2;

	/* An option for local sockets must not change another one here. */
	CHECK((s = socket(AF_INET, SOCK_DGRAM)) != -1);
	OK(setopt(s, 0, IP_TTL, ttl));
	FAILS(LINUX_EOPNOTSUPP, setopt(s, SOL_SOCKET, SO_PASSCRED, one));
	n = sizeof(v);
	OK(getopt(s, 0, IP_TTL, v, n));
	CHECK(v == ttl);
	OK(setopt(s, SOL_SOCKET, SO_REUSEPORT, one));
	OK(setopt(s, SOL_SOCKET, SO_PRIORITY, one));
	FAILS(LINUX_ENOPROTOOPT, setopt(s, SOL_SOCKET, 9999, one));
	FAILS(LINUX_ENOPROTOOPT, setopt(s, 0, 9999, one));

	CHECK((s2 = socket(AF_INET, SOCK_DGRAM)) != -1);
	OK(bind(s2, sin));
	n = sizeof(sin);
	OK(getsockname(s2, sin, n));
	OK(setopt(s2, 0, IP_PKTINFO, one));
	OK(setopt(s2, 0, IP_RECVTTL, one));
	OK(setopt(s2, SOL_SOCKET, SO_TIMESTAMP, one));

	/* Send with the source address in a control message. */
	c->len = sizeof(*c) + sizeof(*pi);
	c->level = 0;
	c->type = IP_PKTINFO;
	*(struct in_pktinfo *)c->data = (struct in_pktinfo){ 0, sin.addr,
	    0x01010101 };
	msg = (struct msg){ .name = &sin, .namelen = sizeof(sin), .iov = &iov,
	    .iovlen = 1, .control = &ctl, .controllen = 32 };
	CHECK(syscall(LINUX_SYS_sendmsg, s, P(&msg), 0) == sizeof(data));

	msg = (struct msg){ .name = &from, .namelen = sizeof(from),
	    .iov = &iov, .iovlen = 1, .control = &ctl,
	    .controllen = sizeof(ctl) };
	CHECK(syscall(LINUX_SYS_recvmsg, s2, P(&msg), 0) == sizeof(data));
	CHECK(from.family == AF_INET && from.addr == sin.addr);
	CHECK((r = find(0, IP_PKTINFO)) != 0);
	CHECK(r->len == sizeof(*r) + sizeof(*pi));
	pi = (const void *)r->data;
	CHECK(pi->ifindex > 0 && pi->addr == sin.addr);
	CHECK((r = find(0, IP_TTL)) != 0);
	CHECK(r->len == sizeof(*r) + sizeof(int));
	CHECK(*(const int *)r->data == ttl);
	CHECK((r = find(SOL_SOCKET, SO_TIMESTAMP)) != 0);
	CHECK(r->len == sizeof(*r) + 16);

	/* No room: told so, and not a byte too many. */
	CHECK(syscall(LINUX_SYS_sendto, s, P(data), 1, 0, P(&sin),
	    sizeof(sin)) == 1);
	ctl.b[20] = 0x55;
	CHECK(recvmsg(s2, 20) == 1);
	CHECK((msg.flags & 8) != 0);		/* MSG_CTRUNC */
	CHECK(msg.controllen == 20 && ctl.b[20] == 0x55);

	many(s, s2, &sin);

	OK(close(s));
	OK(close(s2));
}

static void
tcp(void)
{
	static const int opts[] = { 4, 5, 6 };	/* KEEPIDLE, INTVL, CNT */
	int i, n, s, v;

	CHECK((s = socket(AF_INET, SOCK_STREAM)) != -1);
	for (i = 0; i < 3; i++) {
		v = 7 + i;
		OK(setopt(s, 6, opts[i], v));
	}
	for (i = 0; i < 3; i++) {
		n = sizeof(v);
		OK(getopt(s, 6, opts[i], v, n));
		CHECK(v == 7 + i);
	}
	v = 1;
	OK(setopt(s, 6, 3, v));			/* TCP_CORK */
	OK(setopt(s, 6, 12, v));		/* TCP_QUICKACK */
	FAILS(LINUX_ENOPROTOOPT, setopt(s, 6, 999, v));
	OK(close(s));
}

static void
inet6(void)
{
	const int one = 1, zero = 0, hops = 44;
	const struct in6_pktinfo *pi;
	const struct cmsg *r;
	struct sin6 sin6 = { .family = AF_INET6, .addr = { [15] = 1 } };
	int n, s, v;

	s = socket(AF_INET6, SOCK_DGRAM);
	if (s == -1)
		return;		/* a kernel without IPv6 */
	OK(setopt(s, 41, IPV6_V6ONLY, zero));
	n = sizeof(v);
	OK(getopt(s, 41, IPV6_V6ONLY, v, n));
	CHECK(v == 0);
	OK(setopt(s, 41, IPV6_V6ONLY, one));
	OK(setopt(s, 41, IPV6_UNICAST_HOPS, hops));
	OK(setopt(s, 41, IPV6_RECVPKTINFO, one));
	OK(setopt(s, 41, IPV6_RECVHOPLIMIT, one));
	if (bind(s, sin6) == -1) {
		CHECK(errno == LINUX_EADDRNOTAVAIL);
		return;
	}
	n = sizeof(sin6);
	OK(getsockname(s, sin6, n));
	CHECK(syscall(LINUX_SYS_sendto, s, P(data), 1, 0, P(&sin6),
	    sizeof(sin6)) == 1);
	CHECK(recvmsg(s, sizeof(ctl)) == 1);
	CHECK((r = find(41, IPV6_PKTINFO)) != 0);
	CHECK(r->len == sizeof(*r) + sizeof(*pi));
	pi = (const void *)r->data;
	CHECK(pi->ifindex > 0 && pi->addr[15] == 1);
	CHECK((r = find(41, IPV6_HOPLIMIT)) != 0);
	CHECK(*(const int *)r->data == hops);
	OK(close(s));
}

/*
 * Linux gives as large a buffer as it allows and says nothing: programs ask
 * for far more than that and take an error for a broken socket.
 */
static void
buffers(void)
{
	static const int opts[] = { SO_SNDBUF, SO_RCVBUF };
	static const int sizes[] = { 4096, 32768, 1 << 20, 1 << 30, 0x7fffffff };

	for (int t = 0; t < 2; t++) {
		int s = socket(t == 0 ? AF_INET : AF_UNIX, SOCK_DGRAM);

		CHECK(s != -1);
		for (int o = 0; o < 2; o++) {
			int was, got, last = 0;
			int len = sizeof(was);

			OK(getopt(s, SOL_SOCKET, opts[o], was, len));
			CHECK(was > 0);
			for (int i = 0; i < 5; i++) {
				OK(setopt(s, SOL_SOCKET, opts[o], sizes[i]));
				len = sizeof(got);
				OK(getopt(s, SOL_SOCKET, opts[o], got, len));
				CHECK(got >= last && got > 0);
				CHECK(got >= sizes[i] || got >= 65536);
				last = got;
			}
		}
		OK(close(s));
	}
}

void __attribute__((__force_align_arg_pointer__))
_start(void)
{

	local();
	inet();
	tcp();
	inet6();
	buffers();
	exit(0);
}
