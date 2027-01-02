/*-
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What h_netlink and h_netlink_dump share: Linux's netlink layouts and
 * numbers as netlink(7) and rtnetlink(7) give them, and the little that a
 * program without a C library needs to talk to the kernel with them.
 */

#ifndef _H_NETLINK_COMMON_H_
#define _H_NETLINK_COMMON_H_

#include <stddef.h>
#include <stdint.h>

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>

#define	P(x)		((register_t)(x))

/* errno */
#define	L_EPERM		1
#define	L_EFAULT	14
#define	L_EAGAIN	11
#define	L_EBUSY		16
#define	L_ENODEV	19
#define	L_EINVAL	22
#define	L_ENODATA	61
#define	L_ENOBUFS	105
#define	L_EMSGSIZE	90
#define	L_ENOPROTOOPT	92
#define	L_EPROTONOSUPPORT 93
#define	L_ESOCKTNOSUPPORT 94
#define	L_EOPNOTSUPP	95
#define	L_EADDRINUSE	98
#define	L_ENETUNREACH	101
#define	L_ECONNREFUSED	111
#define	L_EHOSTUNREACH	113

/* sockets */
#define	L_AF_UNSPEC	0
#define	L_AF_INET	2
#define	L_AF_INET6	10
#define	L_AF_NETLINK	16
#define	L_AF_PACKET	17
#define	L_SOCK_STREAM	1
#define	L_SOCK_DGRAM	2
#define	L_SOCK_RAW	3
#define	L_SOCK_SEQPACKET 5
#define	L_SOCK_NONBLOCK	04000
#define	L_SOCK_CLOEXEC	02000000
#define	L_SOL_SOCKET	1
#define	L_SO_TYPE	3
#define	L_SO_LINGER	13
#define	L_RLIMIT_NOFILE	7
#define	L_SO_SNDBUF	7
#define	L_SO_RCVBUF	8
#define	L_SO_PROTOCOL	38
#define	L_SO_DOMAIN	39
#define	L_SOL_NETLINK	270
#define	L_MSG_PEEK	0x02
#define	L_MSG_TRUNC	0x20
#define	L_MSG_DONTWAIT	0x40
#define	L_F_GETFD	1
#define	L_F_GETFL	3
#define	L_POLLIN	0x01
#define	L_POLLOUT	0x04
#define	L_SIOCGIFNAME	0x8910
#define	L_SIOCGIFINDEX	0x8933

/* netlink */
#define	NL_ROUTE	0

#define	NL_ADD_MEMBERSHIP	1
#define	NL_CAP_ACK		10
#define	NL_EXT_ACK		11
#define	NL_GET_STRICT_CHK	12

#define	F_REQUEST	0x0001
#define	F_MULTI		0x0002
#define	F_ACK		0x0004
#define	F_DUMP_INTR	0x0010
#define	F_DUMP_FILTERED	0x0020
#define	F_CAPPED	0x0100
#define	F_ROOT		0x0100
#define	F_MATCH		0x0200
#define	F_DUMP		(F_ROOT | F_MATCH)
#define	F_EXCL		0x0200
#define	F_CREATE	0x0400

#define	T_NOOP		1
#define	T_ERROR		2
#define	T_DONE		3

#define	RTM_NEWLINK_	16
#define	RTM_DELLINK_	17
#define	RTM_GETLINK_	18
#define	RTM_SETLINK_	19
#define	RTM_NEWADDR_	20
#define	RTM_DELADDR_	21
#define	RTM_GETADDR_	22
#define	RTM_NEWROUTE_	24
#define	RTM_DELROUTE_	25
#define	RTM_GETROUTE_	26
#define	RTM_NEWNEIGH_	28
#define	RTM_DELNEIGH_	29
#define	RTM_GETNEIGH_	30
#define	RTM_GETRULE_	34
#define	RTM_GETQDISC_	38

#define	IFLA_ADDRESS_	1
#define	IFLA_BROADCAST_	2
#define	IFLA_IFNAME_	3
#define	IFLA_MTU_	4
#define	IFLA_STATS_	7
#define	IFLA_OPERSTATE_	16
#define	IFLA_STATS64_	23

#define	IFA_ADDRESS_	1
#define	IFA_LOCAL_	2
#define	IFA_LABEL_	3
#define	IFA_BROADCAST_	4
#define	IFA_CACHEINFO_	6
#define	IFA_FLAGS_	8

#define	RTA_DST_	1
#define	RTA_OIF_	4
#define	RTA_GATEWAY_	5
#define	RTA_PREFSRC_	7
#define	RTA_METRICS_	8
#define	RTA_CACHEINFO_	12
#define	RTA_TABLE_	15
#define	RTAX_MTU_	2

#define	NDA_DST_	1
#define	NDA_LLADDR_	2
#define	NDA_IFINDEX_	8
#define	NDA_MASTER_	9
#define	IFLA_MASTER_	10
#define	IFLA_EXT_MASK_	29
#define	L_RTM_F_CLONED	0x200

#define	T_COMPAT	252
#define	T_DEFAULT	253
#define	T_MAIN		254
#define	T_LOCAL		255

#define	L_IFF_UP	0x1
#define	L_IFF_LOOPBACK	0x8
#define	L_IFF_RUNNING	0x40
#define	L_IFF_LOWER_UP	0x10000

struct nlh {
	uint32_t len;
	uint16_t type;
	uint16_t flags;
	uint32_t seq;
	uint32_t pid;
};
struct attr {
	uint16_t len;
	uint16_t type;
};
struct ifinfo {
	uint8_t family, pad;
	uint16_t type;
	int32_t index;
	uint32_t flags, change;
};
struct ifamsg {
	uint8_t family, prefixlen, flags, scope;
	uint32_t index;
};
struct rtm {
	uint8_t family, dst_len, src_len, tos;
	uint8_t table, protocol, scope, type;
	uint32_t flags;
};
struct ndm {
	uint8_t family, pad1;
	uint16_t pad2;
	int32_t ifindex;
	uint16_t state;
	uint8_t flags, type;
};
struct snl {
	uint16_t family, pad;
	uint32_t pid, groups;
};
struct liov {
	void *base;
	size_t len;
};
struct lmsg {
	void *name;
	int namelen;
	struct liov *iov;
	size_t iovlen;
	void *control;
	size_t controllen;
	int flags;
};
struct lpollfd {
	int fd;
	short events, revents;
};

#define	ALIGN4(x)	(((x) + 3) & ~(size_t)3)
#define	HDRLEN		sizeof(struct nlh)
#define	DATA(h)		((void *)((char *)(h) + HDRLEN))

extern void *memcpy(void *, const void *, size_t);
extern void *memset(void *, int, size_t);
extern int memcmp(const void *, const void *, size_t);

/* Output, a line at a time. */

static char out_buf[512];
static size_t out_len;
static int out_fd = 1;

static void
out_flush(void)
{
	if (out_len != 0)
		(void)syscall(LINUX_SYS_write, out_fd, P(out_buf), out_len);
	out_len = 0;
}

static void
out_c(char c)
{
	out_buf[out_len++] = c;
	if (c == '\n' || out_len == sizeof(out_buf))
		out_flush();
}

static void __unused
out_s(const char *s)
{
	while (*s != '\0')
		out_c(*s++);
}

static void __unused
out_u(unsigned long v)
{
	char tmp[24];
	int i = 0;

	do {
		tmp[i++] = '0' + v % 10;
		v /= 10;
	} while (v != 0);
	while (i > 0)
		out_c(tmp[--i]);
}

static void __unused
out_x(unsigned long v, int width)
{
	char tmp[24];
	int i = 0;

	do {
		tmp[i++] = "0123456789abcdef"[v & 15];
		v >>= 4;
	} while (v != 0 || i < width);
	while (i > 0)
		out_c(tmp[--i]);
}

#define	CHECK(x)	do {						\
	if (!(x))							\
		fail(__LINE__, #x);					\
} while (0)

static __dead void
fail(int line, const char *what)
{
	int e = errno;

	out_flush();
	out_fd = 2;
	out_s("check failed at line ");
	out_u(line);
	out_s(": ");
	out_s(what);
	out_s(" (errno ");
	out_u(e);
	out_s(")\n");
	(void)syscall(LINUX_SYS_exit_group, 1);
	__builtin_unreachable();
}

static unsigned long __unused
parse_u(const char *s)
{
	unsigned long v = 0;

	CHECK(*s != '\0');
	for (; *s != '\0'; s++) {
		CHECK(*s >= '0' && *s <= '9');
		v = v * 10 + (*s - '0');
	}
	return v;
}

/* System calls. */

static int __unused
l_socket(int domain, int type, int protocol)
{
	return (int)syscall(LINUX_SYS_socket, domain, type, protocol);
}

static int __unused
l_bind(int s, const void *a, int len)
{
	return (int)syscall(LINUX_SYS_bind, s, P(a), len);
}

static long __unused
l_sendto(int s, const void *b, size_t n, int flags, const void *to, int tolen)
{
	return syscall(LINUX_SYS_sendto, s, P(b), n, flags, P(to), tolen);
}

static long __unused
l_recvfrom(int s, void *b, size_t n, int flags, void *from, int *fromlen)
{
	return syscall(LINUX_SYS_recvfrom, s, P(b), n, flags, P(from),
	    P(fromlen));
}

static long __unused
l_recv(int s, void *b, size_t n, int flags)
{
	return l_recvfrom(s, b, n, flags, NULL, NULL);
}

static int __unused
l_setsockopt(int s, int level, int opt, const void *v, int len)
{
	return (int)syscall(LINUX_SYS_setsockopt, s, level, opt, P(v), len);
}

static int __unused
l_setint(int s, int level, int opt, int v)
{
	return l_setsockopt(s, level, opt, &v, sizeof(v));
}

static int __unused
l_getsockname(int s, void *a, int *len)
{
	return (int)syscall(LINUX_SYS_getsockname, s, P(a), P(len));
}

static int __unused
l_getpid(void)
{
	return (int)syscall(LINUX_SYS_getpid);
}

static int __unused
l_poll(int s, int events, int timeout)
{
	struct lpollfd p = { .fd = s, .events = events };

	CHECK(syscall(LINUX_SYS_poll, P(&p), 1, timeout) >= 0);
	return p.revents;
}

/* Netlink. */

/* A socket bound to a port of the kernel's choice. */
static int __unused
nl_open(uint32_t *port)
{
	struct snl sa = { .family = L_AF_NETLINK };
	int s, len = sizeof(sa);

	CHECK((s = l_socket(L_AF_NETLINK, L_SOCK_RAW, NL_ROUTE)) >= 0);
	CHECK(l_bind(s, &sa, sizeof(sa)) == 0);
	CHECK(l_getsockname(s, &sa, &len) == 0);
	CHECK(len == sizeof(sa));
	CHECK(sa.family == L_AF_NETLINK);
	CHECK(sa.pid != 0);
	if (port != NULL)
		*port = sa.pid;
	return s;
}

/* A request being built. */
struct req {
	union {
		struct nlh h;
		char b[1024];
	} u;
};

static struct nlh * __unused
req_init(struct req *r, int type, int flags, uint32_t seq, const void *fixed,
    size_t fixedlen)
{
	memset(r, 0, sizeof(*r));
	r->u.h.type = type;
	r->u.h.flags = flags;
	r->u.h.seq = seq;
	r->u.h.len = HDRLEN + fixedlen;
	if (fixedlen != 0)
		memcpy(DATA(&r->u.h), fixed, fixedlen);
	return &r->u.h;
}

static void __unused
req_attr(struct req *r, int type, const void *data, size_t len)
{
	struct attr *a = (struct attr *)(r->u.b + ALIGN4(r->u.h.len));

	CHECK(ALIGN4(r->u.h.len) + sizeof(*a) + len <= sizeof(r->u.b));
	a->type = type;
	a->len = sizeof(*a) + len;
	memcpy(a + 1, data, len);
	r->u.h.len = ALIGN4(r->u.h.len) + a->len;
}

static void __unused
nl_send(int s, const struct req *r)
{
	struct snl kernel = { .family = L_AF_NETLINK };

	CHECK(l_sendto(s, r->u.b, r->u.h.len, 0, &kernel, sizeof(kernel)) ==
	    (long)r->u.h.len);
}

/* A request for all of one kind, with the short header glibc sends. */
static void __unused
nl_dump_request(int s, int type, int family, uint32_t seq)
{
	struct req r;
	uint8_t fam = family;

	req_init(&r, type, F_REQUEST | F_DUMP, seq, &fam, sizeof(fam));
	nl_send(s, &r);
}

/* Find an attribute after a fixed header of "fixed" bytes. */
static const void * __unused
attr_find(const struct nlh *h, size_t fixed, int type, size_t *lenp)
{
	const char *p = (const char *)h + HDRLEN + ALIGN4(fixed);
	const char *end = (const char *)h + h->len;

	while (p + sizeof(struct attr) <= end) {
		const struct attr *a = (const struct attr *)p;

		CHECK(a->len >= sizeof(*a));
		CHECK(p + a->len <= end);
		if (a->type == type) {
			if (lenp != NULL)
				*lenp = a->len - sizeof(*a);
			return a + 1;
		}
		p += ALIGN4(a->len);
	}
	return NULL;
}

static uint32_t __unused
attr_u32(const struct nlh *h, size_t fixed, int type, uint32_t missing)
{
	size_t len;
	const void *p = attr_find(h, fixed, type, &len);
	uint32_t v;

	if (p == NULL)
		return missing;
	CHECK(len >= sizeof(v));
	memcpy(&v, p, sizeof(v));
	return v;
}

/* The attributes must fill the message exactly. */
static void __unused
attr_check(const struct nlh *h, size_t fixed)
{
	const char *p = (const char *)h + HDRLEN + ALIGN4(fixed);
	const char *end = (const char *)h + h->len;

	CHECK(h->len >= HDRLEN + fixed);
	while (p < end) {
		const struct attr *a = (const struct attr *)p;

		CHECK(p + sizeof(*a) <= end);
		CHECK(a->len >= sizeof(*a));
		CHECK(p + a->len <= end);
		p += ALIGN4(a->len);
	}
}

static char dump_buf[32768] __aligned(8);
static unsigned dump_datagrams;
/* Whether the DONE of the last dump came in a datagram of its own. */
static int dump_done_alone __unused;
/* Set while interfaces come and go: a dump may then say it was disturbed. */
static int dump_may_be_disturbed;

/*
 * Read the answer to a dump, calling "fn" for every object in it.  Returns
 * the number of objects, or the negative errno that the kernel sent.
 */
static long __unused
nl_dump_read(int s, uint32_t seq, uint32_t port,
    void (*fn)(const struct nlh *, void *), void *arg)
{
	long count = 0, n;
	unsigned off;

	dump_datagrams = 0;
	for (;;) {
		struct snl from;
		int fromlen = sizeof(from);

		n = l_recvfrom(s, dump_buf, sizeof(dump_buf), 0, &from,
		    &fromlen);
		CHECK(n > 0);
		CHECK(fromlen == sizeof(from));
		CHECK(from.family == L_AF_NETLINK && from.pid == 0);
		dump_datagrams++;

		for (off = 0; off < n; ) {
			const struct nlh *h =
			    (const struct nlh *)(dump_buf + off);

			CHECK(n - off >= HDRLEN);
			CHECK(h->len >= HDRLEN && h->len <= n - off);
			CHECK(h->seq == seq);
			CHECK(h->pid == port);
			if (h->type == T_ERROR) {
				int e;

				CHECK(h->len >= HDRLEN + sizeof(e));
				memcpy(&e, DATA(h), sizeof(e));
				CHECK(e < 0);
				return e;
			}
			CHECK((h->flags & F_MULTI) != 0);
			if (!dump_may_be_disturbed)
				CHECK((h->flags & F_DUMP_INTR) == 0);
			if (h->type == T_DONE) {
				int e;

				/* A dump can also end in an error. */
				CHECK(h->len >= HDRLEN + sizeof(e));
				memcpy(&e, DATA(h), sizeof(e));
				CHECK(e <= 0);
				CHECK(off + ALIGN4(h->len) >= n);
				dump_done_alone = off == 0;
				return e < 0 ? e : count;
			}
			if (fn != NULL)
				(*fn)(h, arg);
			count++;
			off += ALIGN4(h->len);
		}
	}
}

/* The program's arguments, without a C library to find them. */

int nl_main(int, char **);

__asm__(
"	.text\n"
"	.globl	_start\n"
"_start:\n"
"	xor	%ebp, %ebp\n"
"	mov	%rsp, %rdi\n"
"	and	$-16, %rsp\n"
"	call	nl_start\n"
"	hlt\n");

static char **nl_envp;

void nl_start(long *) __used;

void
nl_start(long *sp)
{
	int argc = sp[0];
	char **argv = (char **)&sp[1];

	nl_envp = argv + argc + 1;
	(void)syscall(LINUX_SYS_exit_group, nl_main(argc, argv));
}

#endif /* !_H_NETLINK_COMMON_H_ */
