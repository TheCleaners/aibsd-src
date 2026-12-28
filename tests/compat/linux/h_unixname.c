/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Local sockets of Linux programs with names that are not files: the first
 * byte is 0, all bytes of the address count, and the name goes away with
 * the socket.  Then the addresses that Linux gives and takes: lengths, names
 * of zeros only, and automatic names.
 * Exits with the line of the first check that fails, modulo 256.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>
#include <compat/linux/common/linux_errno.h>

#define	CHECK(x)	do {						\
	if (!(x))							\
		exit(__LINE__ % 256 == 0 ? 255 : __LINE__ % 256);	\
} while (0)
#define	OK(x)		CHECK((x) == 0)
#define	FAILS(e, x)	CHECK((x) == -1 && errno == (e))
#define	P(x)		((register_t)(x))

#define	AF_UNIX		1
#define	SOCK_STREAM	1
#define	SOCK_DGRAM	2
#define	SOCK_SEQPACKET	5

struct name {
	unsigned short	family;
	char		path[108];
};

#define	socket(t)	(int)syscall(LINUX_SYS_socket, AF_UNIX, t, 0)
#define	bind(s, a, n)	(int)syscall(LINUX_SYS_bind, s, P(a), n)
#define	connect(s, a, n) (int)syscall(LINUX_SYS_connect, s, P(a), n)
#define	listen(s)	(int)syscall(LINUX_SYS_listen, s, 5)
#define	accept(s, a, n)	(int)syscall(LINUX_SYS_accept4, s, P(a), P(n), 0)
#define	getsockname(s, a, n) \
			(int)syscall(LINUX_SYS_getsockname, s, P(a), P(n))
#define	getpeername(s, a, n) \
			(int)syscall(LINUX_SYS_getpeername, s, P(a), P(n))

#define	sendto(s, a, n)	(int)syscall(LINUX_SYS_sendto, s, P("s"), 1, 0, \
			    P(a), n)
#define	recvfrom(s, a, n) (int)syscall(LINUX_SYS_recvfrom, s, P(&byte), \
			    1, 0, P(a), P(n))
#define	sendmsg(s, m)	(int)syscall(LINUX_SYS_sendmsg, s, P(m), 0)
#define	recvmsg(s, m)	(int)syscall(LINUX_SYS_recvmsg, s, P(m), 0)
#define	passcred(s)	(int)syscall(LINUX_SYS_setsockopt, s, 1, 16,	\
			    P(&one), sizeof(one))

struct iov { void *base; size_t len; };
struct msg {
	void *name; int namelen; struct iov *iov; size_t iovlen;
	void *control; size_t controllen; int flags;
};

static char byte;
static int one = 1;
#define	HDR	((int)sizeof(unsigned short))	/* the family alone */
#define	MAX	((int)sizeof(struct name))

/* A name of this process: 0, letters, the PID, 0, a last byte. */
static int
name(struct name *a, char last)
{
	int n = 0, pid = (int)syscall(LINUX_SYS_getpid);

	a->family = AF_UNIX;
	a->path[n++] = 0;
	a->path[n++] = 't';
	for (; pid != 0; pid /= 10)
		a->path[n++] = '0' + pid % 10;
	a->path[n++] = 0;
	a->path[n++] = last;
	return sizeof(a->family) + n;
}

static int
same(const struct name *a, const struct name *b, int len)
{

	for (int i = 0; i < len; i++)
		if (((const char *)a)[i] != ((const char *)b)[i])
			return 0;
	return 1;
}

static void
connected(int type)
{
	struct name a, b, r;
	int s, s2, c, d, n, len = name(&a, 'a');
	char ch;

	(void)name(&b, 'b');
	CHECK((s = socket(type)) != -1);
	OK(bind(s, &a, len));
	FAILS(LINUX_EINVAL, bind(s, &b, len));
	OK(listen(s));

	n = sizeof(r);
	OK(getsockname(s, &r, &n));
	CHECK(n == len);
	CHECK(same(&a, &r, len));

	/* Taken; but a name that differs after a 0, or in length, is not. */
	CHECK((s2 = socket(type)) != -1);
	FAILS(LINUX_EADDRINUSE, bind(s2, &a, len));
	OK(bind(s2, &b, len));
	OK(close(s2));
	CHECK((s2 = socket(type)) != -1);
	OK(bind(s2, &a, len - 1));

	CHECK((c = socket(type)) != -1);
	FAILS(LINUX_ECONNREFUSED, connect(c, &b, len));
	OK(connect(c, &a, len));
	n = sizeof(r);
	OK(getpeername(c, &r, &n));
	CHECK(n == len);
	CHECK(same(&a, &r, len));
	CHECK((d = accept(s, 0, 0)) != -1);
	CHECK(write(c, "x", 1) == 1);
	CHECK(read(d, &ch, 1) == 1);
	CHECK(ch == 'x');

	/* The name goes with the socket that bound it, not with d. */
	OK(close(s));
	CHECK((s = socket(type)) != -1);
	FAILS(LINUX_ECONNREFUSED, connect(s, &a, len));
	OK(bind(s, &a, len));
	CHECK(write(d, "y", 1) == 1);
	CHECK(read(c, &ch, 1) == 1);
	CHECK(ch == 'y');
	OK(close(s));
	OK(close(s2));
	OK(close(c));
	OK(close(d));
}

static void
datagram(void)
{
	struct name a;
	int s, c, len = name(&a, 'd');
	char ch;

	CHECK((s = socket(SOCK_DGRAM)) != -1);
	OK(bind(s, &a, len));

	/* Each type of socket has its own names. */
	CHECK((c = socket(SOCK_STREAM)) != -1);
	FAILS(LINUX_ECONNREFUSED, connect(c, &a, len));
	OK(bind(c, &a, len));
	OK(close(c));
	CHECK((c = socket(SOCK_DGRAM)) != -1);
	OK(connect(c, &a, len));
	CHECK(write(c, "z", 1) == 1);
	CHECK(read(s, &ch, 1) == 1);
	CHECK(ch == 'z');
	OK(close(s));
	OK(close(c));
}

static void
zero(struct name *a)
{

	for (int i = 0; i < MAX; i++)
		((volatile char *)a)[i] = 0;
	a->family = AF_UNIX;
}

/* The length that getsockname gives, and the address. */
static int
bound(int s, struct name *r)
{
	int n = MAX;

	OK(getsockname(s, r, &n));
	return n;
}

static void
lengths(void)
{
	struct name a, r;
	int s, n, len = name(&a, 'l');

	CHECK((s = socket(SOCK_DGRAM)) != -1);
	CHECK(bound(s, &r) == HDR);
	CHECK(r.family == AF_UNIX);
	FAILS(LINUX_EINVAL, bind(s, &a, 0));
	FAILS(LINUX_EINVAL, bind(s, &a, 1));
	FAILS(LINUX_EINVAL, bind(s, &a, MAX + 1));
	FAILS(LINUX_EINVAL, connect(s, &a, HDR));
	FAILS(LINUX_EINVAL, sendto(s, &a, HDR));
	FAILS(LINUX_EINVAL, connect(s, &a, MAX + 1));
	OK(bind(s, &a, len));

	/* As much as fits is stored, and the whole length told. */
	zero(&r);
	n = HDR + 2;
	OK(getsockname(s, &r, &n));
	CHECK(n == len);
	CHECK(same(&a, &r, HDR + 2));
	CHECK(r.path[2] == 0);
	n = 0;
	OK(getsockname(s, 0, &n));
	CHECK(n == len);
	n = -1;
	FAILS(LINUX_EINVAL, getsockname(s, &r, &n));
	FAILS(LINUX_EFAULT, getsockname(s, &r, 0));
	OK(close(s));
}

/* Names of nothing but zeros differ in their length. */
static void
zeros(void)
{
	static const int len[] = { HDR + 1, HDR + 5, MAX };
	struct name a, r;
	int s[3], c;

	zero(&a);
	CHECK((c = socket(SOCK_DGRAM)) != -1);
	for (int i = 0; i < 3; i++) {
		CHECK((s[i] = socket(SOCK_DGRAM)) != -1);
		OK(bind(s[i], &a, len[i]));
		CHECK(bound(s[i], &r) == len[i]);
		CHECK(same(&a, &r, len[i]));
		FAILS(LINUX_EADDRINUSE, bind(c, &a, len[i]));
		CHECK(sendto(c, &a, len[i]) == 1);
		CHECK(recvfrom(s[i], 0, 0) == 1);
	}
	FAILS(LINUX_ECONNREFUSED, sendto(c, &a, HDR + 2));
	for (int i = 0; i < 3; i++)
		OK(close(s[i]));
	OK(close(c));
}

/* Paths end at the first zero, which is counted in the length given. */
static void
paths(void)
{
	static const char path[] = "h_unixname.sock";
	const int len = HDR + sizeof(path);
	struct name a, r;
	int s, c;

	zero(&a);
	for (unsigned i = 0; i < sizeof(path); i++)
		a.path[i] = path[i];
	a.path[sizeof(path)] = 'J';
	(void)unlink(path);
	for (int i = 0; i < 4; i++) {
		/* Without the zero, with it, with junk behind it. */
		const int n = i == 3 ? MAX : len - 1 + i;

		CHECK((s = socket(SOCK_DGRAM)) != -1);
		OK(bind(s, &a, n));
		CHECK(bound(s, &r) == len);
		CHECK(same(&a, &r, len));
		CHECK((c = socket(SOCK_DGRAM)) != -1);
		OK(connect(c, &a, n));
		OK(close(c));
		OK(close(s));
		OK(unlink(path));
	}
}

static int
hexdigit(char c)
{

	return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
}

static void
is_automatic(int s, struct name *r)
{

	CHECK(bound(s, r) == HDR + 6);
	CHECK(r->path[0] == 0);
	for (int i = 1; i < 6; i++)
		CHECK(hexdigit(r->path[i]));
}

static void
automatic(void)
{
	struct name a, r, r2;
	int s, s2, c, len = name(&a, 'u');

	/* With only the family Linux chooses a name, once. */
	CHECK((s = socket(SOCK_DGRAM)) != -1);
	OK(bind(s, &a, HDR));
	is_automatic(s, &r);
	OK(bind(s, &a, HDR));
	CHECK(bound(s, &r2) == HDR + 6);
	CHECK(same(&r, &r2, HDR + 6));
	FAILS(LINUX_EINVAL, bind(s, &a, len));
	CHECK((s2 = socket(SOCK_DGRAM)) != -1);
	FAILS(LINUX_EADDRINUSE, bind(s2, &r, HDR + 6));
	OK(bind(s2, &a, HDR));
	is_automatic(s2, &r2);
	CHECK(!same(&r, &r2, HDR + 6));
	CHECK(sendto(s2, &r, HDR + 6) == 1);
	CHECK(recvfrom(s, 0, 0) == 1);
	a.family = 0;
	CHECK((c = socket(SOCK_DGRAM)) != -1);
	FAILS(LINUX_EINVAL, bind(c, &a, HDR));
	FAILS(LINUX_EINVAL, bind(c, &a, len));
	FAILS(LINUX_EINVAL, sendto(c, &a, len));
	a.family = AF_UNIX;
	OK(close(s2));

	/* A socket that wants credentials gets one when it sends... */
	OK(bind(s2 = socket(SOCK_DGRAM), &a, len));
	OK(passcred(c));
	CHECK(bound(c, &r) == HDR);
	CHECK(sendto(c, &a, len) == 1);
	is_automatic(c, &r);
	OK(close(c));

	/* ... or connects, even if that fails. */
	CHECK((c = socket(SOCK_STREAM)) != -1);
	OK(passcred(c));
	FAILS(LINUX_ECONNREFUSED, connect(c, &a, len));
	is_automatic(c, &r);
	OK(close(c));

	/* An address of no family ends the connection. */
	CHECK((c = socket(SOCK_DGRAM)) != -1);
	OK(connect(c, &a, len));
	CHECK(write(c, "x", 1) == 1);
	CHECK(bound(c, &r) == HDR);
	r.family = 0;
	OK(connect(c, &r, HDR));
	CHECK(write(c, "x", 1) == -1);
	OK(close(c));
	OK(close(s2));
	OK(close(s));
}

static void
senders(void)
{
	struct name a, b, r;
	struct iov v = { &byte, 1 };
	struct msg m = { .iov = &v, .iovlen = 1 };
	int s, c, u, n, len = name(&a, 'r');

	(void)name(&b, 's');
	OK(bind(s = socket(SOCK_DGRAM), &a, len));
	OK(bind(c = socket(SOCK_DGRAM), &b, len));
	CHECK((u = socket(SOCK_DGRAM)) != -1);

	CHECK(sendto(c, &a, len) == 1);
	n = MAX;
	CHECK(recvfrom(s, &r, &n) == 1);
	CHECK(n == len);
	CHECK(same(&b, &r, len));
	CHECK(sendto(c, &a, len) == 1);
	zero(&r);
	n = HDR + 2;
	CHECK(recvfrom(s, &r, &n) == 1);
	CHECK(n == len);
	CHECK(same(&b, &r, HDR + 2));
	CHECK(r.path[2] == 0);
	CHECK(sendto(u, &a, len) == 1);
	n = MAX;
	CHECK(recvfrom(s, &r, &n) == 1);
	CHECK(n == 0);

	m.name = &a;
	m.namelen = len;
	CHECK(sendmsg(c, &m) == 1);
	CHECK(sendmsg(u, &m) == 1);
	CHECK(sendmsg(u, &m) == 1);
	m.name = &r;
	zero(&r);
	m.namelen = HDR + 2;
	CHECK(recvmsg(s, &m) == 1);
	CHECK(m.namelen == len);
	CHECK(same(&b, &r, HDR + 2));
	CHECK(r.path[2] == 0);
	m.namelen = MAX;
	CHECK(recvmsg(s, &m) == 1);
	CHECK(m.namelen == 0);
	m.name = 0;
	m.namelen = 77;
	CHECK(recvmsg(s, &m) == 1);
	CHECK(m.namelen == 77);
	OK(close(s));
	OK(close(c));
	OK(close(u));
}

/* What accept tells of the other side. */
static void
accepted(void)
{
	struct name a, b, r;
	int s, c, d, n, len = name(&a, 'v');

	(void)name(&b, 'w');
	OK(bind(s = socket(SOCK_STREAM), &a, len));
	OK(listen(s));
	CHECK((c = socket(SOCK_STREAM)) != -1);
	OK(connect(c, &a, len));
	n = MAX;
	CHECK((d = accept(s, &r, &n)) != -1);
	CHECK(n == HDR);
	n = MAX;
	OK(getpeername(d, &r, &n));
	CHECK(n == HDR);
	OK(close(c));
	OK(close(d));
	OK(bind(c = socket(SOCK_STREAM), &b, len));
	OK(connect(c, &a, len));
	n = HDR + 1;
	CHECK((d = accept(s, &r, &n)) != -1);
	CHECK(n == len);
	n = MAX;
	OK(getpeername(d, &r, &n));
	CHECK(n == len);
	CHECK(same(&b, &r, len));
	OK(close(d));
	OK(close(c));
	OK(close(s));
}

/*
 * A descriptor passed along: the control data may end without the padding of
 * its last message.
 */
struct fdmsg {
	size_t	len;
	int	level;
	int	type;
	int	fd;
	int	pad;
};

static void
passing(void)
{
	struct name a;
	struct fdmsg f;
	struct iov iov = { &byte, 1 };
	struct msg m;
	int s, c, d, n, i, len = name(&a, 'p');

	OK(bind(s = socket(SOCK_DGRAM), &a, len));
	CHECK((c = socket(SOCK_DGRAM)) != -1);
	for (i = 0; i < 2; i++) {
		m = (struct msg){ .name = 0 };
		f = (struct fdmsg){ .len = 0 };
		m.name = &a;
		m.namelen = len;
		m.iov = &iov;
		m.iovlen = 1;
		m.control = &f;
		m.controllen = i ? sizeof(f) : sizeof(f) - sizeof(f.pad);
		f.len = sizeof(f) - sizeof(f.pad);
		f.level = 1;		/* SOL_SOCKET */
		f.type = 1;		/* SCM_RIGHTS */
		f.fd = s;
		CHECK(sendmsg(c, &m) == 1);

		f = (struct fdmsg){ .len = 0 };
		m.name = 0;
		m.controllen = sizeof(f);
		CHECK(recvmsg(s, &m) == 1);
		CHECK(m.controllen == sizeof(f));
		CHECK(f.len == sizeof(f) - sizeof(f.pad));
		CHECK(f.level == 1 && f.type == 1);
		CHECK((d = f.fd) != -1 && d != s);
		n = MAX;
		OK(getsockname(d, &a, &n));
		CHECK(n == len);
		OK(close(d));
	}
	/* More than there is, and less than a header. */
	f.len = sizeof(f) + 1;
	m.name = &a;
	m.namelen = len;
	m.controllen = sizeof(f);
	FAILS(LINUX_EINVAL, sendmsg(c, &m));
	f.len = sizeof(f) - 2 * sizeof(int) - 1;
	FAILS(LINUX_EINVAL, sendmsg(c, &m));
	OK(close(c));
	OK(close(s));
}

void __attribute__((__force_align_arg_pointer__))
_start(void)
{

	lengths();
	zeros();
	paths();
	automatic();
	senders();
	accepted();
	passing();

	connected(SOCK_SEQPACKET);
	connected(SOCK_STREAM);
	datagram();
	exit(0);
}
