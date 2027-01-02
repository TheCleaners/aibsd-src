/*
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Linux packet sockets.  One section per subject: "h_packet section
 * [interface [peer]]".  The peer is the other end of the interface's wire:
 * the device node of a tap(4) interface, or the name of the other half of a
 * veth pair on Linux.  The program needs no library and no headers, builds
 * for x86_64 and for i386, and passes on Linux itself, which is where what
 * it expects was checked.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef unsigned long ulong;

#ifdef __x86_64__
__asm__(
"	.text\n"
"	.globl	_start\n"
"_start:\n"
"	xorl	%ebp, %ebp\n"
"	movq	(%rsp), %rdi\n"
"	leaq	8(%rsp), %rsi\n"
"	andq	$-16, %rsp\n"
"	call	cmain\n"
"	.globl	sys6\n"
"sys6:\n"
"	movq	%rdi, %rax\n"
"	movq	%rsi, %rdi\n"
"	movq	%rdx, %rsi\n"
"	movq	%rcx, %rdx\n"
"	movq	%r8, %r10\n"
"	movq	%r9, %r8\n"
"	movq	8(%rsp), %r9\n"
"	syscall\n"
"	ret\n"
);
#define	SYS(x64, x32)	(x64)
#else
__asm__(
"	.text\n"
"	.globl	_start\n"
"_start:\n"
"	xorl	%ebp, %ebp\n"
"	movl	(%esp), %eax\n"
"	leal	4(%esp), %edx\n"
"	andl	$-16, %esp\n"
"	subl	$8, %esp\n"
"	pushl	%edx\n"
"	pushl	%eax\n"
"	call	cmain\n"
"	.globl	sys6\n"
"sys6:\n"
"	pushl	%ebp\n"
"	pushl	%edi\n"
"	pushl	%esi\n"
"	pushl	%ebx\n"
"	movl	20(%esp), %eax\n"
"	movl	24(%esp), %ebx\n"
"	movl	28(%esp), %ecx\n"
"	movl	32(%esp), %edx\n"
"	movl	36(%esp), %esi\n"
"	movl	40(%esp), %edi\n"
"	movl	44(%esp), %ebp\n"
"	int	$0x80\n"
"	popl	%ebx\n"
"	popl	%esi\n"
"	popl	%edi\n"
"	popl	%ebp\n"
"	ret\n"
);
#define	SYS(x64, x32)	(x32)
#endif

long sys6(long, long, long, long, long, long, long);

#define	call(n, ...)	call_(n, ## __VA_ARGS__, 0, 0, 0, 0, 0, 0)
#define	call_(n, a, b, c, d, e, f, ...)					\
	sys6(n, (long)(a), (long)(b), (long)(c), (long)(d), (long)(e),	\
	    (long)(f))

#define	NR_read			SYS(0, 3)
#define	NR_write		SYS(1, 4)
#define	NR_open			SYS(2, 5)
#define	NR_close		SYS(3, 6)
#define	NR_exit_group		SYS(231, 252)
#define	NR_alarm		SYS(37, 27)
#define	NR_fork			SYS(57, 2)
#define	NR_wait4		SYS(61, 114)
#define	NR_execve		SYS(59, 11)
#define	NR_nanosleep		SYS(35, 162)
#define	NR_ioctl		SYS(16, 54)
#define	NR_fcntl		SYS(72, 55)
#define	NR_poll			SYS(7, 168)
#define	NR_select		SYS(23, 142)
#define	NR_mmap			SYS(9, 192)	/* i386: mmap2 */
#define	NR_munmap		SYS(11, 91)
#define	NR_epoll_create1	291
#define	NR_epoll_ctl		233
#define	NR_epoll_wait		232

#define	EPERM		1
#define	ENOENT		2
#define	ENXIO		6
#define	EAGAIN		11
#define	ENOMEM		12
#define	EFAULT		14
#define	EBUSY		16
#define	ENODEV		19
#define	EINVAL		22
#define	EAFNOSUPPORT	97
#define	EOPNOTSUPP	95
#define	EMSGSIZE	90
#define	ENOPROTOOPT	92
#define	ESOCKTNOSUPPORT	94
#define	EADDRNOTAVAIL	99
#define	ENETDOWN	100

#define	AF_INET		2
#define	IPPROTO_RAW	255
#define	IP_HDRINCL	3
#define	IPPROTO_IP	0
#define	AF_PACKET	17
#define	SOCK_STREAM	1
#define	SOCK_DGRAM	2
#define	SOCK_RAW	3
#define	SOCK_NONBLOCK	0x800
#define	SOCK_CLOEXEC	0x80000

#define	ETH_P_802_2	4
#define	ETH_P_ALL	3
#define	ETH_P_IP	0x0800
#define	ETH_P_8021Q	0x8100
#define	ETH_P_TEST	0x88b5		/* local experiments */

#define	SOL_SOCKET	1
#define	SOL_PACKET	263

#define	SO_TYPE			3
#define	SO_ERROR		4
#define	SO_RCVBUF		8
#define	SO_RCVTIMEO		20
#define	SO_ATTACH_FILTER	26
#define	SO_DETACH_FILTER	27
#define	SO_TIMESTAMP		29
#define	SO_TIMESTAMPNS		35
#define	SO_DOMAIN		39
#define	SO_LOCK_FILTER		44
#define	SO_TIMESTAMPNS_NEW	64

#define	PACKET_ADD_MEMBERSHIP	1
#define	PACKET_DROP_MEMBERSHIP	2
#define	PACKET_RX_RING		5
#define	PACKET_STATISTICS	6
#define	PACKET_AUXDATA		8
#define	PACKET_VERSION		10
#define	PACKET_HDRLEN		11
#define	PACKET_RESERVE		12

#define	PACKET_MR_MULTICAST	0
#define	PACKET_MR_PROMISC	1
#define	PACKET_MR_ALLMULTI	2
#define	PACKET_MR_UNICAST	3

#define	PACKET_HOST		0
#define	PACKET_BROADCAST	1
#define	PACKET_MULTICAST	2
#define	PACKET_OTHERHOST	3
#define	PACKET_OUTGOING		4

#define	ARPHRD_ETHER		1
#define	ARPHRD_LOOPBACK		772

#define	TP_STATUS_KERNEL	0
#define	TP_STATUS_USER		1
#define	TP_STATUS_LOSING	4
#define	TP_STATUS_BLK_TMO	0x20

#define	MSG_PEEK	2
#define	MSG_CTRUNC	8
#define	MSG_TRUNC	0x20
#define	MSG_DONTWAIT	0x40

#define	POLLIN		1
#define	POLLOUT		4
#define	POLLERR		8

#define	SKF_AD_OFF	(-0x1000)
#define	SKF_AD_PROTOCOL	0
#define	SKF_AD_PKTTYPE	4
#define	SKF_AD_IFINDEX	8

#define	SIOCGIFFLAGS	0x8913
#define	SIOCGIFMTU	0x8921
#define	SIOCGIFHWADDR	0x8927
#define	SIOCGIFINDEX	0x8933

struct sll {
	u16 family, protocol;
	int ifindex;
	u16 hatype;
	u8 pkttype, halen;
	u8 addr[8];
};

struct ifr {
	char name[16];
	union {
		int ifindex;
		u16 flags;
		struct {
			u16 family;
			u8 data[14];
		} hwaddr;
		char pad[24];
	} u;
};

struct sin {
	u16 family, port;
	u32 addr;
	char zero[8];
};

struct pfd {
	int fd;
	short events, revents;
};

struct iov {
	void *base;
	ulong len;
};

struct msg {
	void *name;
	int namelen;
	struct iov *iov;
	ulong iovlen;
	void *control;
	ulong controllen;
	int flags;
};

struct cmsg {
	ulong len;
	int level, type;
};

struct insn {
	u16 code;
	u8 jt, jf;
	u32 k;
};

struct fprog {
	u16 len;
	struct insn *filter;
};

struct req {
	u32 block_size, block_nr, frame_size, frame_nr;
};

struct req3 {
	u32 block_size, block_nr, frame_size, frame_nr;
	u32 retire_tov, priv, features;
};

struct stats {
	u32 packets, drops, freeze;
};

struct mreq {
	int ifindex;
	u16 type, alen;
	u8 addr[8];
};

struct auxdata {
	u32 status, len, snaplen;
	u16 mac, net, vlan_tci, vlan_tpid;
};

/* The ring's headers; the first is what a 64-bit kernel writes. */
struct hdr1 {
	u64 status;
	u32 len, snaplen;
	u16 mac, net;
	u32 sec, usec;
};

struct hdr2 {
	u32 status, len, snaplen;
	u16 mac, net;
	u32 sec, nsec;
	u16 vlan_tci, vlan_tpid;
	u8 pad[4];
};

struct hdr3 {
	u32 next_offset, sec, nsec, snaplen, len, status;
	u16 mac, net;
	u32 rxhash, vlan_tci;
	u16 vlan_tpid, pad1;
	u8 pad2[8];
};

struct block {
	u32 version, offset_to_priv;
	u32 status, num_pkts, offset_to_first_pkt, blk_len;
	u64 seq_num __attribute__((aligned(8)));
	u32 first_sec, first_nsec, last_sec, last_nsec;
};

_Static_assert(sizeof(struct sll) == 20, "sockaddr_ll");
_Static_assert(sizeof(struct hdr1) == 32 || sizeof(struct hdr1) == 28, "v1");
_Static_assert(sizeof(struct hdr2) == 32, "v2");
_Static_assert(sizeof(struct hdr3) == 48, "v3");
_Static_assert(sizeof(struct block) == 48, "block");

static int failed;

void *
memset(void *p, int c, __SIZE_TYPE__ n)
{
	volatile u8 *d = p;

	while (n-- > 0)
		*d++ = c;
	return p;
}

void *
memcpy(void *p, const void *q, __SIZE_TYPE__ n)
{
	volatile u8 *d = p;
	const u8 *s = q;

	while (n-- > 0)
		*d++ = *s++;
	return p;
}

int
memcmp(const void *p, const void *q, __SIZE_TYPE__ n)
{
	const u8 *a = p, *b = q;

	for (; n > 0; n--, a++, b++)
		if (*a != *b)
			return *a - *b;
	return 0;
}

static ulong
strlen_(const char *s)
{
	const char *e = s;

	while (*e != '\0')
		e++;
	return e - s;
}

static void
say(const char *s)
{

	call(NR_write, 1, s, strlen_(s));
}

static void
saynum(long v)
{
	char b[32], *p = b + sizeof(b) - 1;
	ulong u = v < 0 ? -(ulong)v : (ulong)v;

	*p = '\0';
	do {
		*--p = '0' + u % 10;
		u /= 10;
	} while (u != 0);
	if (v < 0)
		*--p = '-';
	say(p);
}

static __attribute__((noreturn)) void
quit(int status)
{

	for (;;)
		call(NR_exit_group, status);
}

/* Both sides are evaluated once. */
#define	EQ(got, want)	eq_((got), (want), #got, __LINE__)
#define	CHECK(cond)	eq_((cond) != 0, 1, #cond, __LINE__)
/* What the rest depends on. */
#define	MUST(cond)							\
	do {								\
		if (!CHECK(cond))					\
			quit(1);					\
	} while (0)

static int
eq_(long got, long want, const char *what, int line)
{

	if (got == want)
		return 1;
	failed = 1;
	say("line ");
	saynum(line);
	say(": ");
	say(what);
	say(" is ");
	saynum(got);
	say(", expected ");
	saynum(want);
	say("\n");
	return 0;
}

static int
streq(const char *a, const char *b)
{

	while (*a != '\0' && *a == *b)
		a++, b++;
	return *a == *b;
}

static void
msleep(long ms)
{
	long ts[2] = { ms / 1000, (ms % 1000) * 1000000 };

	call(NR_nanosleep, ts, 0);
}

static u16
htons(u16 v)
{

	return (u16)(v << 8 | v >> 8);
}

/* Sockets.  i386 programs of the C library go through socketcall(2). */

enum {
	S_SOCKET = 1, S_BIND = 2, S_CONNECT = 3, S_GETSOCKNAME = 6,
	S_SOCKETPAIR = 8,
	S_SENDTO = 11, S_RECVFROM = 12, S_SETSOCKOPT = 14,
	S_GETSOCKOPT = 15, S_SENDMSG = 16, S_RECVMSG = 17,
};

static long
sockop(int op, long a, long b, long c, long d, long e, long f)
{
#ifdef __x86_64__
	static const short nr[] = {
		[S_SOCKET] = 41, [S_BIND] = 49, [S_CONNECT] = 42,
		[S_SOCKETPAIR] = 53,
		[S_GETSOCKNAME] = 51, [S_SENDTO] = 44, [S_RECVFROM] = 45,
		[S_SETSOCKOPT] = 54, [S_GETSOCKOPT] = 55, [S_SENDMSG] = 46,
		[S_RECVMSG] = 47,
	};

	return sys6(nr[op], a, b, c, d, e, f);
#else
	long args[6] = { a, b, c, d, e, f };

	return call(102, op, args);
#endif
}

#define	SOCK(op, ...)	sock_(op, ## __VA_ARGS__, 0, 0, 0, 0, 0, 0)
#define	sock_(op, a, b, c, d, e, f, ...)				\
	sockop(op, (long)(a), (long)(b), (long)(c), (long)(d),		\
	    (long)(e), (long)(f))

static long
setopt(int s, int level, int name, const void *val, u32 len)
{

	return SOCK(S_SETSOCKOPT, s, level, name, val, len);
}

static long
setint(int s, int level, int name, int val)
{

	return setopt(s, level, name, &val, sizeof(val));
}

static long
getint(int s, int level, int name, int *val)
{
	u32 len = sizeof(*val);

	return SOCK(S_GETSOCKOPT, s, level, name, val, &len);
}

static long
so_error(int s)
{
	int v = -1;

	if (getint(s, SOL_SOCKET, SO_ERROR, &v) != 0)
		return -1;
	return v;
}

static int
psock(int type, int proto)
{
	long s = SOCK(S_SOCKET, AF_PACKET, type, htons(proto));

	if (s < 0) {
		say("socket(AF_PACKET) is ");
		saynum(s);
		say("\n");
		quit(1);
	}
	return s;
}

static long
bindll(int s, int ifindex, int proto)
{
	struct sll a;

	memset(&a, 0, sizeof(a));
	a.family = AF_PACKET;
	a.protocol = htons(proto);
	a.ifindex = ifindex;
	return SOCK(S_BIND, s, &a, sizeof(a));
}

/* A socket that receives proto on the interface and on no other. */
static int
bound(int type, int ifindex, int proto)
{
	int s = psock(type, 0);

	EQ(bindll(s, ifindex, proto), 0);
	return s;
}

static long
getname(int s, struct sll *a)
{
	u32 len = sizeof(*a);
	long error;

	memset(a, 0, sizeof(*a));
	error = SOCK(S_GETSOCKNAME, s, a, &len);
	return error != 0 ? error : (long)len;
}

static long
ifioctl(ulong cmd, const char *name, struct ifr *ifr)
{
	long s, error;
	int i;

	memset(ifr, 0, sizeof(*ifr));
	for (i = 0; i < 15 && name[i] != '\0'; i++)
		ifr->name[i] = name[i];
	s = SOCK(S_SOCKET, AF_INET, SOCK_DGRAM, 0);
	error = call(NR_ioctl, s, cmd, ifr);
	call(NR_close, s);
	return error;
}

static int
ifindex_of(const char *name)
{
	struct ifr ifr;

	if (ifioctl(SIOCGIFINDEX, name, &ifr) != 0)
		return -1;
	return ifr.u.ifindex;
}

static const char *
loopback_name(void)
{

	return ifindex_of("lo0") > 0 ? "lo0" : "lo";
}

static void
hwaddr_of(const char *name, u8 *mac)
{
	struct ifr ifr;

	EQ(ifioctl(SIOCGIFHWADDR, name, &ifr), 0);
	EQ(ifr.u.hwaddr.family, ARPHRD_ETHER);
	memcpy(mac, ifr.u.hwaddr.data, 6);
}

static long
pollfor(int fd, int events, int ms, int *revents)
{
	struct pfd p = { .fd = fd, .events = events };
	long n = call(NR_poll, &p, 1, ms);

	if (revents != 0)
		*revents = n > 0 ? p.revents : 0;
	return n;
}

static long
recvll(int s, void *buf, ulong size, int flags, struct sll *a)
{
	u32 len = sizeof(*a);

	if (a != 0)
		memset(a, 0, sizeof(*a));
	return SOCK(S_RECVFROM, s, buf, size, flags, a, a != 0 ? &len : 0);
}

static long
sendb(int s, const void *buf, ulong len)
{

	return SOCK(S_SENDTO, s, buf, len, 0, 0, 0);
}

/* The test frames: an Ethernet header, 'P', the kind, a number, filler. */

static const u8 broadcast[6] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
static const u8 peermac[6] = { 0x02, 0x00, 0x00, 0x00, 0x00, 0x02 };
static const u8 othermac[6] = { 0x02, 0x00, 0x00, 0x00, 0x00, 0x99 };
static const u8 groupmac[6] = { 0x01, 0x00, 0x5e, 0x01, 0x02, 0x03 };
static const u8 zeromac[6];

static u8 txbuf[2048], rxbuf[2048], peerbuf[2048];

static void
mkframe(u8 *f, const u8 *dst, const u8 *src, int len, int kind, int seq)
{
	int i;

	memcpy(f, dst, 6);
	memcpy(f + 6, src, 6);
	f[12] = ETH_P_TEST >> 8;
	f[13] = ETH_P_TEST & 0xff;
	f[14] = 'P';
	f[15] = kind;
	f[16] = seq >> 8;
	f[17] = seq;
	for (i = 18; i < len; i++)
		f[i] = i;
}

/* Is this a test frame of the kind, with its header at off - 14? */
static int
isframe(const u8 *data, long n, int off, int kind)
{

	return n >= off + 4 && data[off] == 'P' && data[off + 1] == kind;
}

/*
 * The next test frame of the kind.  Others, among them what the system
 * itself sends on an interface that came up, are passed over.
 */
static long
next_frame(int s, int off, int kind, struct sll *a, int ms)
{
	long n;
	int i;

	for (i = 0; i < 100; i++) {
		if (pollfor(s, POLLIN, ms, 0) <= 0)
			return -1;
		n = recvll(s, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, a);
		if (n < 0)
			return n;
		if (isframe(rxbuf, n, off, kind))
			return n;
	}
	return -1;
}

/* The next test frame of the kind on one interface. */
static long
next_on(int s, int ifindex, int kind, struct sll *a, int ms)
{
	long n;
	int i;

	for (i = 0; i < 4; i++) {
		n = next_frame(s, 0, kind, a, ms);
		if (n < 0 || a->ifindex == ifindex)
			return n;
	}
	return -1;
}

/* No frame of the kind comes for a moment. */
static void
nothing_(int s, int off, int kind, int line)
{
	struct sll a;

	eq_(next_frame(s, off, kind, &a, 200), -1, "unexpected frame", line);
}
#define	NOTHING(s, off, kind)	nothing_(s, off, kind, __LINE__)

/* The other end of the wire. */

static int peerfd = -1;
static int peer_is_dev;

static void
peer_open(const char *name)
{

	peer_is_dev = name[0] == '/';
	if (peer_is_dev) {
		peerfd = call(NR_open, name, 2);
		MUST(peerfd >= 0);
	} else {
		peerfd = psock(SOCK_RAW, 0);
		MUST(bindll(peerfd, ifindex_of(name), ETH_P_ALL) == 0);
		setint(peerfd, SOL_SOCKET, SO_RCVBUF, 1 << 20);
	}
}

static void
peer_send_(const u8 *f, int len, int line)
{
	long n;

	if (peer_is_dev)
		n = call(NR_write, peerfd, f, len);
	else
		n = sendb(peerfd, f, len);
	eq_(n, len, "peer send", line);
}
#define	PEER_SEND(f, len)	peer_send_(f, len, __LINE__)

/* The next test frame of the kind that arrives at the other end. */
static long
peer_recv(int kind, int ms)
{
	struct sll a;
	long n;
	int i;

	for (i = 0; i < 100; i++) {
		if (pollfor(peerfd, POLLIN, ms, 0) <= 0)
			return -1;
		if (peer_is_dev) {
			n = call(NR_read, peerfd, peerbuf, sizeof(peerbuf));
			a.pkttype = PACKET_HOST;
		} else
			n = recvll(peerfd, peerbuf, sizeof(peerbuf), 0, &a);
		if (n >= 18 && a.pkttype != PACKET_OUTGOING &&
		    peerbuf[14] == 'P' && peerbuf[15] == kind)
			return n;
	}
	return -1;
}

/* Filters. */

#define	STMT(c, k)		{ (c), 0, 0, (k) }
#define	JUMP(c, k, jt, jf)	{ (c), (jt), (jf), (k) }
#define	LDW	0x20	/* ld [k] */
#define	LDH	0x28
#define	LDB	0x30
#define	JEQ	0x15
#define	JA	0x05
#define	RET	0x06

static long
attach(int s, const struct insn *p, int n)
{
	struct fprog f;

	memset(&f, 0, sizeof(f));
	f.len = n;
	f.filter = (struct insn *)p;
	return setopt(s, SOL_SOCKET, SO_ATTACH_FILTER, &f, sizeof(f));
}

#define	ATTACH(s, p)	attach(s, p, sizeof(p) / sizeof((p)[0]))

/* Only test frames of one kind, off being the link header's length. */
static long
kind_filter(int s, int off, int kind, u32 snaplen)
{
	struct insn p[] = {
		STMT(LDB, off),
		JUMP(JEQ, 'P', 0, 3),
		STMT(LDB, off + 1),
		JUMP(JEQ, kind, 0, 1),
		STMT(RET, snaplen),
		STMT(RET, 0),
	};

	return ATTACH(s, p);
}

static void
udp_listener(int *sp, struct sin *a)
{
	u32 len = sizeof(*a);
	long s;

	memset(a, 0, sizeof(*a));
	a->family = AF_INET;
	a->addr = 0x0100007f;
	s = SOCK(S_SOCKET, AF_INET, SOCK_DGRAM, 0);
	EQ(SOCK(S_BIND, s, a, sizeof(*a)), 0);
	EQ(SOCK(S_GETSOCKNAME, s, a, &len), 0);
	*sp = s;
}

static void
udp_send(const struct sin *a, const char *text)
{
	long s = SOCK(S_SOCKET, AF_INET, SOCK_DGRAM, 0);

	EQ(SOCK(S_SENDTO, s, text, strlen_(text), 0, a, sizeof(*a)),
	    (long)strlen_(text));
	call(NR_close, s);
}

/* The next UDP datagram to the port, in an IP packet at off. */
static long
next_udp(int s, int off, u16 port, struct sll *a)
{
	long n;
	int i;

	for (i = 0; i < 100; i++) {
		if (pollfor(s, POLLIN, 500, 0) <= 0)
			return -1;
		n = recvll(s, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, a);
		if (n >= off + 28 && rxbuf[off] == 0x45 &&
		    rxbuf[off + 9] == 17 &&
		    rxbuf[off + 22] == (port & 0xff) &&
		    rxbuf[off + 23] == port >> 8)
			return n;
	}
	return -1;
}

/* Sections. */

static const char *ifname, *peername;

static void
sec_socket(void)
{
	struct sll a;
	int s, v, sv[2];

	/*
	 * libpcap probes for other kinds of sockets (Bluetooth), and
	 * expects to hear that there is no such family.
	 */
	EQ(SOCK(S_SOCKET, 1000, SOCK_RAW, 0), -EAFNOSUPPORT);
	EQ(SOCK(S_SOCKETPAIR, AF_PACKET, SOCK_RAW, 0, sv), -EOPNOTSUPP);

	s = psock(SOCK_RAW, ETH_P_ALL);
	EQ(getint(s, SOL_SOCKET, SO_TYPE, &v), 0);
	EQ(v, SOCK_RAW);
	EQ(getint(s, SOL_SOCKET, SO_DOMAIN, &v), 0);
	EQ(v, AF_PACKET);
	EQ(so_error(s), 0);
	EQ(call(NR_close, s), 0);

	s = psock(SOCK_DGRAM, 0);
	EQ(getint(s, SOL_SOCKET, SO_TYPE, &v), 0);
	EQ(v, SOCK_DGRAM);
	/* No protocol: nothing is received. */
	EQ(recvll(s, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, 0), -EAGAIN);
	/* Unbound, the name is the family and the protocol. */
	EQ(getname(s, &a), 12);
	EQ(a.family, AF_PACKET);
	EQ(a.protocol, 0);
	EQ(a.ifindex, 0);
	EQ(call(NR_close, s), 0);

	EQ(SOCK(S_SOCKET, AF_PACKET, SOCK_STREAM, 0), -ESOCKTNOSUPPORT);

	s = psock(SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC, ETH_P_ALL);
	CHECK((call(NR_fcntl, s, 3) & 0x800) != 0);
	EQ(call(NR_fcntl, s, 1), 1);
	EQ(getname(s, &a), 12);
	EQ(a.protocol, htons(ETH_P_ALL));
	call(NR_close, s);
}

static void
sec_unpriv(void)
{

	EQ(SOCK(S_SOCKET, AF_PACKET, SOCK_RAW, htons(ETH_P_ALL)), -EPERM);
	EQ(SOCK(S_SOCKET, AF_PACKET, SOCK_RAW, 0), -EPERM);
	EQ(SOCK(S_SOCKET, AF_PACKET, SOCK_DGRAM, htons(ETH_P_ALL)), -EPERM);
	EQ(SOCK(S_SOCKET, AF_PACKET, SOCK_DGRAM, 0), -EPERM);
}

static void
sec_bind(void)
{
	struct sll a, b;
	struct ifr ifr;
	u8 mac[6];
	int s, idx, lo;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	lo = ifindex_of(loopback_name());
	MUST(lo > 0);
	/* libpcap looks for the loopback interface by this name. */
	EQ(ifindex_of("lo"), lo);
	hwaddr_of(ifname, mac);

	s = psock(SOCK_RAW, 0);
	memset(&b, 0, sizeof(b));
	b.family = AF_PACKET;
	b.ifindex = idx;
	EQ(SOCK(S_BIND, s, &b, 10), -EINVAL);
	b.family = AF_INET;
	EQ(SOCK(S_BIND, s, &b, sizeof(b)), -EINVAL);
	EQ(SOCK(S_BIND, s, (void *)1, sizeof(b)), -EFAULT);
	EQ(bindll(s, 99999, ETH_P_ALL), -ENODEV);

	EQ(bindll(s, idx, 0), 0);
	EQ(so_error(s), 0);
	EQ(getname(s, &a), 18);
	EQ(a.family, AF_PACKET);
	EQ(a.protocol, 0);
	EQ(a.ifindex, idx);
	EQ(a.hatype, ARPHRD_ETHER);
	EQ(a.halen, 6);
	EQ(memcmp(a.addr, mac, 6), 0);

	EQ(bindll(s, idx, ETH_P_ALL), 0);
	EQ(getname(s, &a), 18);
	EQ(a.protocol, htons(ETH_P_ALL));
	/* Protocol 0 keeps the protocol. */
	EQ(bindll(s, idx, 0), 0);
	EQ(getname(s, &a), 18);
	EQ(a.protocol, htons(ETH_P_ALL));

	EQ(bindll(s, lo, ETH_P_IP), 0);
	EQ(getname(s, &a), 18);
	EQ(a.ifindex, lo);
	EQ(a.protocol, htons(ETH_P_IP));
	EQ(a.hatype, ARPHRD_LOOPBACK);
	EQ(a.halen, 6);

	EQ(bindll(s, 0, 0), 0);
	EQ(getname(s, &a), 12);
	EQ(a.ifindex, 0);
	call(NR_close, s);

	/* What libpcap asks of an interface before it captures. */
	EQ(ifioctl(SIOCGIFMTU, ifname, &ifr), 0);
	EQ(ifr.u.ifindex, 1500);
}

/* The one's complement sum of a correct IP header. */
static u32
ipsum(const u8 *p)
{
	u32 sum = 0;
	int i;

	for (i = 0; i < 20; i += 2)
		sum += (u32)p[i] << 8 | p[i + 1];
	while (sum >> 16)
		sum = (sum & 0xffff) + (sum >> 16);
	return sum;
}

/* A packet of protocol 253, as it is on the wire. */
static void
check_raw(const u8 *p, long n, u8 ttl)
{

	EQ(n, 25);
	EQ(p[0], 0x45);
	EQ(p[2] << 8 | p[3], 25);		/* total length */
	EQ(p[4] << 8 | p[5], 0x1234);
	EQ(p[6] << 8 | p[7], 0x4000);		/* don't fragment */
	EQ(p[8], ttl);
	EQ(p[9], 253);
	/* A loopback interface need not compute the checksum. */
	CHECK(ipsum(p) == 0xffff || (p[10] | p[11]) == 0);
	EQ(p[12] << 24 | p[13] << 16 | p[14] << 8 | p[15], 0x7f000001);
	EQ(memcmp(p + 20, "probe", 5), 0);
}

static long
next_raw(int s, u8 ttl)
{
	long n;
	int i;

	for (i = 0; i < 20; i++) {
		if (pollfor(s, POLLIN, 500, 0) <= 0)
			return -1;
		n = SOCK(S_RECVFROM, s, rxbuf, sizeof(rxbuf), MSG_DONTWAIT);
		if (n >= 20 && rxbuf[8] == ttl && rxbuf[9] == 253)
			return n;
	}
	return -1;
}

/*
 * Programs like nmap write the IP header themselves, in the byte order of
 * the wire, and leave the total length and the checksum to the kernel.
 * What is received on a raw socket is in the order of the wire too.
 */
static void
sec_rawip(void)
{
	static const u8 hdr[25] = {
		0x45, 0, 0, 0, 0x12, 0x34, 0x40, 0, 33, 253, 0, 0,
		0, 0, 0, 0, 127, 0, 0, 1,
		'p', 'r', 'o', 'b', 'e'
	};
	struct sin to;
	struct sll a;
	u8 pkt[25];
	long n;
	int s, any, cap, lo, one = 1, i;

	memset(&to, 0, sizeof(to));
	to.family = AF_INET;
	to.addr = 0x0100007f;
	lo = ifindex_of(loopback_name());
	s = SOCK(S_SOCKET, AF_INET, SOCK_RAW, 253);
	MUST(s >= 0);
	EQ(setint(s, IPPROTO_IP, IP_HDRINCL, one), 0);
	cap = bound(SOCK_DGRAM, lo, ETH_P_IP);

	/* A total length of zero is filled in, and so is the source. */
	memcpy(pkt, hdr, sizeof(pkt));
	EQ(SOCK(S_SENDTO, s, pkt, 25, 0, &to, sizeof(to)), 25);
	for (i = 0, n = -1; i < 20 && n < 0; i++) {
		if (pollfor(cap, POLLIN, 500, 0) <= 0)
			break;
		n = recvll(cap, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, &a);
		if (n < 20 || rxbuf[9] != 253)
			n = -1;
	}
	check_raw(rxbuf, n, 33);
	check_raw(rxbuf, next_raw(s, 33), 33);

	/* The right length, given. */
	pkt[3] = 25;
	pkt[8] = 34;
	EQ(SOCK(S_SENDTO, s, pkt, 25, 0, &to, sizeof(to)), 25);
	check_raw(rxbuf, next_raw(s, 34), 34);

	/* IPPROTO_RAW implies IP_HDRINCL. */
	any = SOCK(S_SOCKET, AF_INET, SOCK_RAW | SOCK_CLOEXEC, IPPROTO_RAW);
	MUST(any >= 0);
	pkt[8] = 35;
	EQ(SOCK(S_SENDTO, any, pkt, 25, 0, &to, sizeof(to)), 25);
	check_raw(rxbuf, next_raw(s, 35), 35);

	/* A header longer than the packet is not one. */
	pkt[0] = 0x4f;
	EQ(SOCK(S_SENDTO, s, pkt, 25, 0, &to, sizeof(to)), -EINVAL);
	call(NR_close, cap);

	/*
	 * Through an interface with the address 192.0.2.1 and a known
	 * neighbour 192.0.2.2 the checksum is filled in.  The address can
	 * take some seconds to become usable.
	 */
	if (peername[0] != '\0')
		peer_open(peername);
	cap = bound(SOCK_DGRAM, ifindex_of(ifname), ETH_P_ALL);
	memcpy(pkt, hdr, sizeof(pkt));
	memset(pkt + 16, 0, 4);
	pkt[16] = 192;
	pkt[18] = 2;
	pkt[19] = 2;
	to.addr = 0x020200c0;
	for (i = 0, n = -1; i < 100 && n < 0; i++) {
		SOCK(S_SENDTO, s, pkt, 25, 0, &to, sizeof(to));
		/* A tap shows a frame only once its device reads it. */
		while (peerfd >= 0 && pollfor(peerfd, POLLIN, 10, 0) > 0)
			call(NR_read, peerfd, peerbuf, sizeof(peerbuf));
		while (n < 0 && pollfor(cap, POLLIN, 200, 0) > 0) {
			n = recvll(cap, rxbuf, sizeof(rxbuf), MSG_DONTWAIT,
			    &a);
			if (n < 20 || rxbuf[9] != 253)
				n = -1;
		}
	}
	CHECK(n >= 25);
	EQ(rxbuf[2] << 8 | rxbuf[3], 25);
	EQ(ipsum(rxbuf), 0xffff);
	EQ(memcmp(rxbuf + 12, "\300\0\2\1", 4), 0);

	call(NR_close, any);
	call(NR_close, cap);
	call(NR_close, s);
}

static void
sec_loopback(void)
{
	struct sll a;
	struct sin to;
	long n;
	int all, ip, cooked, sender, other, udp, lo, i;

	lo = ifindex_of(loopback_name());
	MUST(lo > 0);
	udp_listener(&udp, &to);
	all = bound(SOCK_RAW, lo, ETH_P_ALL);
	ip = bound(SOCK_RAW, lo, ETH_P_IP);
	cooked = bound(SOCK_DGRAM, lo, ETH_P_ALL);

	udp_send(&to, "probe");

	/* Sent, then received. */
	for (i = 0; i < 2; i++) {
		n = next_udp(all, 14, to.port, &a);
		EQ(n, 14 + 28 + 5);
		EQ(memcmp(rxbuf, zeromac, 6), 0);
		EQ(memcmp(rxbuf + 6, zeromac, 6), 0);
		EQ(rxbuf[12] << 8 | rxbuf[13], ETH_P_IP);
		EQ(memcmp(rxbuf + 14 + 28, "probe", 5), 0);
		EQ(a.pkttype, i == 0 ? PACKET_OUTGOING : PACKET_HOST);
		EQ(a.family, AF_PACKET);
		EQ(a.protocol, htons(ETH_P_IP));
		EQ(a.ifindex, lo);
		EQ(a.hatype, ARPHRD_LOOPBACK);
		EQ(a.halen, 6);
	}
	EQ(next_udp(all, 14, to.port, &a), -1);

	/* One protocol only sees what arrives. */
	n = next_udp(ip, 14, to.port, &a);
	EQ(n, 14 + 28 + 5);
	EQ(a.pkttype, PACKET_HOST);
	EQ(next_udp(ip, 14, to.port, &a), -1);

	for (i = 0; i < 2; i++) {
		n = next_udp(cooked, 0, to.port, &a);
		EQ(n, 28 + 5);
		EQ(a.pkttype, i == 0 ? PACKET_OUTGOING : PACKET_HOST);
		EQ(a.protocol, htons(ETH_P_IP));
	}

	/*
	 * A frame sent on the loopback interface comes back.  Its sender
	 * doesn't see it go out.
	 */
	sender = bound(SOCK_RAW, lo, ETH_P_ALL);
	other = bound(SOCK_RAW, lo, ETH_P_ALL);
	mkframe(txbuf, zeromac, zeromac, 60, 'l', 1);
	EQ(sendb(sender, txbuf, 60), 60);
	n = next_frame(other, 14, 'l', &a, 500);
	EQ(n, 60);
	EQ(a.pkttype, PACKET_OUTGOING);
	n = next_frame(other, 14, 'l', &a, 500);
	EQ(n, 60);
	EQ(a.pkttype, PACKET_HOST);
	EQ(memcmp(rxbuf, txbuf, 60), 0);
	n = next_frame(sender, 14, 'l', &a, 500);
	EQ(n, 60);
	EQ(a.pkttype, PACKET_HOST);
	NOTHING(sender, 14, 'l');
}

static void
sec_capture(void)
{
	static const struct {
		const u8 *dst;
		int pkttype;
	} in[] = {
		{ broadcast, PACKET_BROADCAST },
		{ 0, PACKET_HOST },
		{ groupmac, PACKET_MULTICAST },
		{ othermac, PACKET_OTHERHOST },
	};
	struct sll a;
	u8 mac[6];
	long n;
	int raw, cooked, second, idx, i, len;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	hwaddr_of(ifname, mac);
	raw = bound(SOCK_RAW, idx, ETH_P_ALL);
	cooked = bound(SOCK_DGRAM, idx, ETH_P_ALL);
	peer_open(peername);

	/*
	 * connect(2) is refused and leaves the socket as it was: all that
	 * follows goes through it.
	 */
	memset(&a, 0, sizeof(a));
	a.family = AF_PACKET;
	a.ifindex = idx;
	EQ(SOCK(S_CONNECT, raw, &a, sizeof(a)), -EOPNOTSUPP);

	for (i = 0; i < 4; i++) {
		mkframe(txbuf, in[i].dst != 0 ? in[i].dst : mac, peermac,
		    64 + i, 'a' + i, i);
		PEER_SEND(txbuf, 64 + i);

		n = next_frame(raw, 14, 'a' + i, &a, 500);
		EQ(n, 64 + i);
		EQ(memcmp(rxbuf, txbuf, 64 + i), 0);
		EQ(a.family, AF_PACKET);
		EQ(a.pkttype, in[i].pkttype);
		EQ(a.protocol, htons(ETH_P_TEST));
		EQ(a.ifindex, idx);
		EQ(a.hatype, ARPHRD_ETHER);
		EQ(a.halen, 6);
		EQ(memcmp(a.addr, peermac, 6), 0);
		NOTHING(raw, 14, 'a' + i);

		n = next_frame(cooked, 0, 'a' + i, &a, 500);
		EQ(n, 64 + i - 14);
		EQ(memcmp(rxbuf, txbuf + 14, 64 + i - 14), 0);
		EQ(a.pkttype, in[i].pkttype);
		EQ(a.protocol, htons(ETH_P_TEST));
		EQ(a.halen, 6);
		EQ(memcmp(a.addr, peermac, 6), 0);
		NOTHING(cooked, 0, 'a' + i);
	}

	/* What is sent, as seen by others than the sender. */
	second = bound(SOCK_RAW, idx, ETH_P_ALL);
	for (i = 0; i < 3; i++) {
		len = i == 0 ? 60 : i == 1 ? 200 : 1514;
		mkframe(txbuf, peermac, mac, len, 'o' + i, i);
		EQ(sendb(raw, txbuf, len), len);
		EQ(peer_recv('o' + i, 500), len);
		EQ(memcmp(peerbuf, txbuf, len), 0);

		n = next_frame(second, 14, 'o' + i, &a, 500);
		EQ(n, len);
		EQ(memcmp(rxbuf, txbuf, len), 0);
		EQ(a.pkttype, PACKET_OUTGOING);
		EQ(a.protocol, htons(ETH_P_TEST));
		EQ(a.ifindex, idx);
		EQ(memcmp(a.addr, mac, 6), 0);
		NOTHING(second, 14, 'o' + i);
		NOTHING(raw, 14, 'o' + i);

		n = next_frame(cooked, 0, 'o' + i, &a, 500);
		EQ(n, len - 14);
		EQ(a.pkttype, PACKET_OUTGOING);
	}
}

static void
sec_protocol(void)
{
	struct sll a;
	u8 mac[6];
	long n;
	int test, ip, none, llc, sender, idx, i;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	hwaddr_of(ifname, mac);
	test = bound(SOCK_RAW, idx, ETH_P_TEST);
	ip = bound(SOCK_RAW, idx, ETH_P_IP);
	none = bound(SOCK_RAW, idx, 0);
	llc = bound(SOCK_RAW, idx, ETH_P_802_2);
	sender = bound(SOCK_RAW, idx, 0);
	peer_open(peername);

	mkframe(txbuf, broadcast, peermac, 64, 'p', 0);
	PEER_SEND(txbuf, 64);
	EQ(next_frame(test, 14, 'p', &a, 500), 64);
	EQ(a.protocol, htons(ETH_P_TEST));
	NOTHING(ip, 14, 'p');
	NOTHING(none, 14, 'p');

	/* Only those that take every protocol see what is sent. */
	mkframe(txbuf, peermac, mac, 64, 'q', 0);
	EQ(sendb(sender, txbuf, 64), 64);
	EQ(peer_recv('q', 500), 64);
	NOTHING(test, 14, 'q');

	/* A protocol given later starts the delivery. */
	EQ(bindll(none, idx, ETH_P_TEST), 0);
	mkframe(txbuf, broadcast, peermac, 64, 'r', 0);
	PEER_SEND(txbuf, 64);
	EQ(next_frame(none, 14, 'r', &a, 500), 64);

	/* A length where the type belongs: 802.2. */
	mkframe(txbuf, broadcast, peermac, 64, 's', 0);
	txbuf[12] = 0;
	txbuf[13] = 50;
	PEER_SEND(txbuf, 64);
	n = -1;
	for (i = 0; i < 10 && pollfor(llc, POLLIN, 500, 0) > 0; i++) {
		n = recvll(llc, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, &a);
		if (isframe(rxbuf, n, 14, 's'))
			break;
	}
	EQ(n, 64);
	EQ(a.protocol, htons(ETH_P_802_2));
	NOTHING(test, 14, 's');
}

static void
sec_filter(void)
{
	static struct insn big[4097];
	struct insn pkttype[] = {
		STMT(LDW, (u32)(SKF_AD_OFF + SKF_AD_PKTTYPE)),
		JUMP(JEQ, PACKET_OUTGOING, 0, 1),
		STMT(RET, ~0U),
		STMT(RET, 0),
	};
	struct insn proto[] = {
		STMT(LDW, (u32)(SKF_AD_OFF + SKF_AD_PROTOCOL)),
		JUMP(JEQ, ETH_P_TEST, 0, 1),
		STMT(RET, ~0U),
		STMT(RET, 0),
	};
	struct insn ifidx[] = {
		STMT(LDW, (u32)(SKF_AD_OFF + SKF_AD_IFINDEX)),
		JUMP(JEQ, 0, 0, 1),
		STMT(RET, ~0U),
		STMT(RET, 0),
	};
	struct insn jumpout[] = {
		STMT(LDB, 0),
		JUMP(JEQ, 0, 5, 0),
		STMT(RET, 0),
	};
	struct insn noret[] = {
		STMT(LDB, 0),
	};
	struct insn beyond[] = {
		STMT(LDW, 100000),
		STMT(RET, ~0U),
	};
	struct sll a;
	struct fprog bad;
	u8 mac[6];
	long n;
	int s, sender, cooked, idx, i;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	hwaddr_of(ifname, mac);
	s = bound(SOCK_RAW, idx, ETH_P_ALL);
	sender = bound(SOCK_RAW, idx, 0);
	peer_open(peername);

	EQ(kind_filter(s, 14, 'f', ~0U), 0);
	mkframe(txbuf, broadcast, peermac, 64, 'g', 0);
	PEER_SEND(txbuf, 64);
	mkframe(txbuf, broadcast, peermac, 64, 'f', 0);
	PEER_SEND(txbuf, 64);
	CHECK(pollfor(s, POLLIN, 500, 0) > 0);
	EQ(recvll(s, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, 0), 64);
	CHECK(isframe(rxbuf, 64, 14, 'f'));
	msleep(100);
	EQ(recvll(s, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, 0), -EAGAIN);

	/* Without a filter's limit, MSG_TRUNC tells the frame's length. */
	mkframe(txbuf, broadcast, peermac, 64, 'f', 1);
	PEER_SEND(txbuf, 64);
	CHECK(pollfor(s, POLLIN, 500, 0) > 0);
	EQ(recvll(s, rxbuf, 8, MSG_PEEK | MSG_TRUNC, 0), 64);
	EQ(recvll(s, rxbuf, 8, MSG_PEEK, 0), 8);
	EQ(recvll(s, rxbuf, 8, 0, 0), 8);
	EQ(recvll(s, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, 0), -EAGAIN);

	/* The filter's result is the snapshot length. */
	EQ(kind_filter(s, 14, 'f', 20), 0);
	mkframe(txbuf, broadcast, peermac, 64, 'f', 2);
	PEER_SEND(txbuf, 64);
	CHECK(pollfor(s, POLLIN, 500, 0) > 0);
	EQ(recvll(s, rxbuf, sizeof(rxbuf), MSG_PEEK, 0), 20);
	EQ(recvll(s, rxbuf, 8, MSG_TRUNC, 0), 20);

	/* A load beyond the frame rejects it. */
	EQ(ATTACH(s, beyond), 0);
	PEER_SEND(txbuf, 64);
	NOTHING(s, 14, 'f');

	/* What the kernel knows about the packet. */
	EQ(ATTACH(s, pkttype), 0);
	mkframe(txbuf, broadcast, peermac, 64, 'h', 0);
	PEER_SEND(txbuf, 64);
	NOTHING(s, 14, 'h');
	mkframe(txbuf, peermac, mac, 64, 'i', 0);
	EQ(sendb(sender, txbuf, 64), 64);
	EQ(peer_recv('i', 500), 64);
	EQ(next_frame(s, 14, 'i', &a, 500), 64);
	EQ(a.pkttype, PACKET_OUTGOING);

	EQ(ATTACH(s, proto), 0);
	mkframe(txbuf, broadcast, peermac, 64, 'j', 0);
	PEER_SEND(txbuf, 64);
	EQ(next_frame(s, 14, 'j', &a, 500), 64);

	ifidx[1].k = idx;
	EQ(ATTACH(s, ifidx), 0);
	mkframe(txbuf, broadcast, peermac, 64, 'k', 0);
	PEER_SEND(txbuf, 64);
	EQ(next_frame(s, 14, 'k', &a, 500), 64);
	ifidx[1].k = idx + 1000;
	EQ(ATTACH(s, ifidx), 0);
	PEER_SEND(txbuf, 64);
	NOTHING(s, 14, 'k');

	/* Programs that cannot be. */
	EQ(ATTACH(s, jumpout), -EINVAL);
	EQ(ATTACH(s, noret), -EINVAL);
	EQ(attach(s, beyond, 0), -EINVAL);
	for (i = 0; i < 4097; i++) {
		big[i].code = 0x00;	/* ld #0 */
		big[i].k = 0;
	}
	big[4096].code = RET;
	big[4096].k = ~0U;
	EQ(attach(s, big, 4097), -EINVAL);
	memset(&bad, 0, sizeof(bad));
	bad.len = 4;
	bad.filter = (struct insn *)1;
	EQ(setopt(s, SOL_SOCKET, SO_ATTACH_FILTER, &bad, sizeof(bad)),
	    -EFAULT);
	EQ(setopt(s, SOL_SOCKET, SO_ATTACH_FILTER, &bad, 4), -EINVAL);

	/* libpcap's programs can be long. */
	big[999].code = RET;
	big[999].k = ~0U;
	EQ(attach(s, big, 1000), 0);
	mkframe(txbuf, broadcast, peermac, 64, 'm', 0);
	PEER_SEND(txbuf, 64);
	EQ(next_frame(s, 14, 'm', &a, 500), 64);
	big[999].code = 0x00;
	big[999].k = 0;
	EQ(attach(s, big + 1, 4096), 0);
	PEER_SEND(txbuf, 64);
	EQ(next_frame(s, 14, 'm', &a, 500), 64);

	/* Nothing passes, then everything again. */
	big[0].code = RET;
	big[0].k = 0;
	EQ(attach(s, big, 1), 0);
	PEER_SEND(txbuf, 64);
	NOTHING(s, 14, 'm');
	EQ(setint(s, SOL_SOCKET, SO_DETACH_FILTER, 0), 0);
	PEER_SEND(txbuf, 64);
	EQ(next_frame(s, 14, 'm', &a, 500), 64);
	EQ(setint(s, SOL_SOCKET, SO_DETACH_FILTER, 0), -ENOENT);

	/* A cooked socket's filter starts at the network header. */
	cooked = bound(SOCK_DGRAM, idx, ETH_P_ALL);
	EQ(kind_filter(cooked, 0, 'n', ~0U), 0);
	mkframe(txbuf, broadcast, peermac, 64, 'g', 0);
	PEER_SEND(txbuf, 64);
	mkframe(txbuf, broadcast, peermac, 64, 'n', 0);
	PEER_SEND(txbuf, 64);
	CHECK(pollfor(cooked, POLLIN, 500, 0) > 0);
	n = recvll(cooked, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, 0);
	EQ(n, 50);
	CHECK(isframe(rxbuf, n, 0, 'n'));

	/* A locked filter stays. */
	EQ(setint(s, SOL_SOCKET, SO_LOCK_FILTER, 1), 0);
	EQ(getint(s, SOL_SOCKET, SO_LOCK_FILTER, &i), 0);
	EQ(i, 1);
	EQ(kind_filter(s, 14, 'f', ~0U), -EPERM);
	EQ(setint(s, SOL_SOCKET, SO_DETACH_FILTER, 0), -EPERM);
	EQ(setint(s, SOL_SOCKET, SO_LOCK_FILTER, 0), -EPERM);
}

static struct cmsg *
find_cmsg(void *control, ulong len, int level, int type)
{
	ulong off = 0;

	while (off + sizeof(struct cmsg) <= len) {
		struct cmsg *c = (void *)((char *)control + off);

		if (c->len < sizeof(*c))
			break;
		if (c->level == level && c->type == type)
			return c;
		off += (c->len + sizeof(long) - 1) & ~(sizeof(long) - 1);
	}
	return 0;
}

static void
sec_message(void)
{
	static u64 control[32];
	struct auxdata *aux;
	struct cmsg *c;
	struct msg m;
	struct iov v[2];
	struct sll a;
	long *tv;
	u64 *tn;
	int s, cooked, idx, i;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	s = bound(SOCK_RAW, idx, ETH_P_TEST);
	cooked = bound(SOCK_DGRAM, idx, ETH_P_TEST);
	peer_open(peername);

	EQ(setint(s, SOL_PACKET, PACKET_AUXDATA, 1), 0);
	EQ(setint(cooked, SOL_PACKET, PACKET_AUXDATA, 1), 0);
	EQ(getint(s, SOL_PACKET, PACKET_AUXDATA, &i), 0);
	EQ(i, 1);
	EQ(kind_filter(s, 14, 't', 40), 0);

	mkframe(txbuf, broadcast, peermac, 64, 't', 0);
	PEER_SEND(txbuf, 64);

	memset(&m, 0, sizeof(m));
	m.name = &a;
	m.namelen = sizeof(a);
	v[0].base = rxbuf;
	v[0].len = 10;
	v[1].base = rxbuf + 10;
	v[1].len = 100;
	m.iov = v;
	m.iovlen = 2;
	m.control = control;
	m.controllen = sizeof(control);
	CHECK(pollfor(s, POLLIN, 500, 0) > 0);
	EQ(SOCK(S_RECVMSG, s, &m, 0), 40);
	EQ(m.flags & (MSG_TRUNC | MSG_CTRUNC), 0);
	EQ(memcmp(rxbuf, txbuf, 40), 0);
	/* The whole structure, unlike getsockname(). */
	EQ(m.namelen, sizeof(a));
	EQ(a.family, AF_PACKET);
	EQ(a.pkttype, PACKET_BROADCAST);
	c = find_cmsg(control, m.controllen, SOL_PACKET, PACKET_AUXDATA);
	MUST(c != 0);
	EQ(c->len, sizeof(*c) + sizeof(*aux));
	aux = (void *)(c + 1);
	CHECK((aux->status & TP_STATUS_USER) != 0);
	EQ(aux->len, 64);
	EQ(aux->snaplen, 40);
	EQ(aux->mac, 0);
	EQ(aux->net, 14);

	m.namelen = sizeof(a);
	m.controllen = sizeof(control);
	v[0].len = 8;
	m.iovlen = 1;
	CHECK(pollfor(cooked, POLLIN, 500, 0) > 0);
	EQ(SOCK(S_RECVMSG, cooked, &m, 0), 8);
	EQ(m.flags & (MSG_TRUNC | MSG_CTRUNC), MSG_TRUNC);
	c = find_cmsg(control, m.controllen, SOL_PACKET, PACKET_AUXDATA);
	MUST(c != 0);
	aux = (void *)(c + 1);
	EQ(aux->len, 50);
	EQ(aux->snaplen, 50);
	EQ(aux->net, 0);

	/* Room for no control message. */
	PEER_SEND(txbuf, 64);
	CHECK(pollfor(s, POLLIN, 500, 0) > 0);
	m.namelen = sizeof(a);
	m.controllen = 8;
	v[0].len = 100;
	EQ(SOCK(S_RECVMSG, s, &m, 0), 40);
	EQ(m.flags & MSG_CTRUNC, MSG_CTRUNC);

	EQ(setint(s, SOL_PACKET, PACKET_AUXDATA, 0), 0);
	EQ(setint(s, SOL_SOCKET, SO_TIMESTAMP, 1), 0);
	PEER_SEND(txbuf, 64);
	CHECK(pollfor(s, POLLIN, 500, 0) > 0);
	m.namelen = sizeof(a);
	m.controllen = sizeof(control);
	EQ(SOCK(S_RECVMSG, s, &m, 0), 40);
	CHECK(find_cmsg(control, m.controllen, SOL_PACKET,
	    PACKET_AUXDATA) == 0);
	c = find_cmsg(control, m.controllen, SOL_SOCKET, SO_TIMESTAMP);
	MUST(c != 0);
	EQ(c->len, sizeof(*c) + 2 * sizeof(long));
	tv = (long *)(c + 1);
	CHECK(tv[0] > 1000000000);
	CHECK(tv[1] >= 0 && tv[1] < 1000000);

	EQ(setint(s, SOL_SOCKET, SO_TIMESTAMP, 0), 0);
	EQ(setint(s, SOL_SOCKET, SO_TIMESTAMPNS, 1), 0);
	PEER_SEND(txbuf, 64);
	CHECK(pollfor(s, POLLIN, 500, 0) > 0);
	m.controllen = sizeof(control);
	EQ(SOCK(S_RECVMSG, s, &m, 0), 40);
	c = find_cmsg(control, m.controllen, SOL_SOCKET, SO_TIMESTAMPNS);
	MUST(c != 0);
	EQ(c->len, sizeof(*c) + 2 * sizeof(long));
	tv = (long *)(c + 1);
	CHECK(tv[0] > 1000000000);
	CHECK(tv[1] >= 0 && tv[1] < 1000000000);

	/* The 64-bit form, which a 32-bit libpcap asks for. */
	EQ(setint(s, SOL_SOCKET, SO_TIMESTAMPNS, 0), 0);
	EQ(setint(s, SOL_SOCKET, SO_TIMESTAMPNS_NEW, 1), 0);
	PEER_SEND(txbuf, 64);
	CHECK(pollfor(s, POLLIN, 500, 0) > 0);
	m.controllen = sizeof(control);
	EQ(SOCK(S_RECVMSG, s, &m, 0), 40);
	c = find_cmsg(control, m.controllen, SOL_SOCKET, SO_TIMESTAMPNS_NEW);
	MUST(c != 0);
	EQ(c->len, sizeof(*c) + 16);
	tn = (u64 *)(c + 1);
	CHECK(tn[0] > 1000000000);
	CHECK(tn[1] < 1000000000);
}

static void
sec_stats(void)
{
	struct stats st;
	u32 len;
	int s, idx, i, got;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	s = bound(SOCK_RAW, idx, ETH_P_TEST);
	EQ(setint(s, SOL_SOCKET, SO_RCVBUF, 4096), 0);
	peer_open(peername);

	for (i = 0; i < 100; i++) {
		mkframe(txbuf, broadcast, peermac, 1000, 'u', i);
		PEER_SEND(txbuf, 1000);
	}
	msleep(300);
	len = sizeof(st);
	memset(&st, 0, sizeof(st));
	EQ(SOCK(S_GETSOCKOPT, s, SOL_PACKET, PACKET_STATISTICS, &st, &len),
	    0);
	EQ(len, 8);
	EQ(st.packets, 100);
	CHECK(st.drops > 0 && st.drops < 100);
	for (got = 0;
	    recvll(s, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, 0) == 1000; got++)
		continue;
	EQ(got, st.packets - st.drops);
	/* Reading resets. */
	len = sizeof(st);
	EQ(SOCK(S_GETSOCKOPT, s, SOL_PACKET, PACKET_STATISTICS, &st, &len),
	    0);
	EQ(st.packets, 0);
	EQ(st.drops, 0);
}

static void
sec_poll(void)
{
	ulong rfds[16], wfds[16];
	long tv[2];
	long pid;
	int s, idx, revents, status;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	s = bound(SOCK_RAW, idx, ETH_P_TEST);
	peer_open(peername);
	mkframe(txbuf, broadcast, peermac, 64, 'v', 0);

	EQ(pollfor(s, POLLIN, 0, 0), 0);
	EQ(pollfor(s, POLLIN | POLLOUT, 0, &revents), 1);
	EQ(revents, POLLOUT);
	PEER_SEND(txbuf, 64);
	EQ(pollfor(s, POLLIN, 1000, &revents), 1);
	EQ(revents, POLLIN);
	EQ(recvll(s, rxbuf, sizeof(rxbuf), 0, 0), 64);
	EQ(pollfor(s, POLLIN, 0, 0), 0);

	memset(rfds, 0, sizeof(rfds));
	memset(wfds, 0, sizeof(wfds));
	rfds[s / (8 * sizeof(long))] |= 1UL << (s % (8 * sizeof(long)));
	tv[0] = 0;
	tv[1] = 0;
	EQ(call(NR_select, s + 1, rfds, 0, 0, tv), 0);
	PEER_SEND(txbuf, 64);
	rfds[s / (8 * sizeof(long))] |= 1UL << (s % (8 * sizeof(long)));
	tv[0] = 1;
	EQ(call(NR_select, s + 1, rfds, 0, 0, tv), 1);
	EQ(recvll(s, rxbuf, sizeof(rxbuf), 0, 0), 64);

#ifdef __x86_64__
	{
		struct ev {
			u32 events;
			u64 data;
		} __attribute__((packed)) ev, out;
		long level, edge;

		level = call(NR_epoll_create1, 0);
		edge = call(NR_epoll_create1, 0);
		MUST(level >= 0 && edge >= 0);
		ev.events = POLLIN;
		ev.data = 12345;
		EQ(call(NR_epoll_ctl, level, 1, s, &ev), 0);
		ev.events = POLLIN | 1U << 31;		/* EPOLLET */
		EQ(call(NR_epoll_ctl, edge, 1, s, &ev), 0);
		EQ(call(NR_epoll_wait, level, &out, 1, 0), 0);
		EQ(call(NR_epoll_wait, edge, &out, 1, 0), 0);
		PEER_SEND(txbuf, 64);
		EQ(call(NR_epoll_wait, level, &out, 1, 1000), 1);
		EQ(out.events, POLLIN);
		EQ(out.data, 12345);
		EQ(call(NR_epoll_wait, level, &out, 1, 0), 1);
		EQ(call(NR_epoll_wait, edge, &out, 1, 1000), 1);
		EQ(call(NR_epoll_wait, edge, &out, 1, 0), 0);
		PEER_SEND(txbuf, 64);
		EQ(call(NR_epoll_wait, edge, &out, 1, 1000), 1);
		EQ(recvll(s, rxbuf, sizeof(rxbuf), 0, 0), 64);
		EQ(recvll(s, rxbuf, sizeof(rxbuf), 0, 0), 64);
		EQ(call(NR_epoll_wait, level, &out, 1, 0), 0);
	}
#endif

	/* A blocking receive ends with a frame, or with its time. */
	tv[0] = 0;
	tv[1] = 100000;
	EQ(setopt(s, SOL_SOCKET, SO_RCVTIMEO, tv, sizeof(tv)), 0);
	EQ(recvll(s, rxbuf, sizeof(rxbuf), 0, 0), -EAGAIN);
	tv[0] = 5;
	tv[1] = 0;
	EQ(setopt(s, SOL_SOCKET, SO_RCVTIMEO, tv, sizeof(tv)), 0);
	pid = call(NR_fork);
	if (pid == 0) {
		msleep(200);
		PEER_SEND(txbuf, 64);
		quit(failed);
	}
	MUST(pid > 0);
	EQ(recvll(s, rxbuf, sizeof(rxbuf), 0, 0), 64);
	EQ(call(NR_wait4, pid, &status, 0, 0), pid);
	EQ(status, 0);
}

/* Rings. */

struct ring {
	int fd, version;
	u8 *map;
	ulong size;
	struct req3 req;
};

static long
ring_request(int s, int version, const struct req3 *req)
{

	return setopt(s, SOL_PACKET, PACKET_RX_RING, req,
	    version == 2 ? sizeof(struct req3) : sizeof(struct req));
}

static long
ring_mmap(int s, ulong size)
{

	return call(NR_mmap, 0, size, 3 /* rw */, 1 /* MAP_SHARED */, s, 0);
}

static void
ring_open(struct ring *r, int type, int version, u32 bs, u32 bn, u32 fs,
    u32 tov)
{
	long map;

	memset(r, 0, sizeof(*r));
	r->fd = psock(type, 0);
	r->version = version;
	if (version != 0)
		EQ(setint(r->fd, SOL_PACKET, PACKET_VERSION, version), 0);
	r->req.block_size = bs;
	r->req.block_nr = bn;
	r->req.frame_size = fs;
	r->req.frame_nr = bs / fs * bn;
	r->req.retire_tov = tov;
	EQ(ring_request(r->fd, version, &r->req), 0);
	r->size = (ulong)bs * bn;
	map = ring_mmap(r->fd, r->size);
	MUST(map > 0 || map < -4095);
	r->map = (u8 *)map;
}

static u8 *
ring_frame(const struct ring *r, u32 i)
{
	u32 per = r->req.block_size / r->req.frame_size;

	return r->map + (ulong)(i / per) * r->req.block_size +
	    (ulong)(i % per) * r->req.frame_size;
}

static u32
load(const void *p)
{

	return __atomic_load_n((const u32 *)p, __ATOMIC_ACQUIRE);
}

static void
store(void *p, u32 v)
{

	__atomic_store_n((u32 *)p, v, __ATOMIC_RELEASE);
}

static int
wait_status(const void *p, int ms)
{
	int i;

	for (i = 0; i < ms / 10; i++) {
		if (load(p) & TP_STATUS_USER)
			return 1;
		msleep(10);
	}
	return (load(p) & TP_STATUS_USER) != 0;
}

static void
get_stats(int s, int version, struct stats *st)
{
	u32 len = sizeof(*st);

	memset(st, 0, sizeof(*st));
	EQ(SOCK(S_GETSOCKOPT, s, SOL_PACKET, PACKET_STATISTICS, st, &len), 0);
	EQ(len, version == 2 ? 12 : 8);
}

static void
sec_ring2(void)
{
	struct ring r;
	struct stats st;
	struct hdr2 *h;
	struct sll *a;
	u8 mac[6];
	u32 i, next, round;
	long pid, n;
	int v, status, ifi, revents;

	ifi = ifindex_of(ifname);
	MUST(ifi > 0);
	hwaddr_of(ifname, mac);

	/* libpcap asks for the header's length by version. */
	{
		int s = psock(SOCK_RAW, 0);
		static const int lengths[] = { 32, 32, 48 };

		for (i = 0; i < 3; i++) {
			v = i;
			EQ(getint(s, SOL_PACKET, PACKET_HDRLEN, &v), 0);
			EQ(v, lengths[i]);
		}
		v = 3;
		EQ(getint(s, SOL_PACKET, PACKET_HDRLEN, &v), -EINVAL);
		EQ(getint(s, SOL_PACKET, PACKET_VERSION, &v), 0);
		EQ(v, 0);
		call(NR_close, s);
	}

	ring_open(&r, SOCK_RAW, 1, 4096, 4, 2048, 0);
	EQ(getint(r.fd, SOL_PACKET, PACKET_VERSION, &v), 0);
	EQ(v, 1);
	for (i = 0; i < 8; i++)
		EQ(load(ring_frame(&r, i)), TP_STATUS_KERNEL);

	/* What is fixed while there is a ring. */
	EQ(setint(r.fd, SOL_PACKET, PACKET_VERSION, 2), -EBUSY);
	EQ(setint(r.fd, SOL_PACKET, PACKET_RESERVE, 4), -EBUSY);
	EQ(ring_request(r.fd, 1, &r.req), -EBUSY);

	EQ(bindll(r.fd, ifi, ETH_P_TEST), 0);
	peer_open(peername);
	EQ(pollfor(r.fd, POLLIN, 0, 0), 0);

	mkframe(txbuf, broadcast, peermac, 64, 'w', 0);
	PEER_SEND(txbuf, 64);
	EQ(pollfor(r.fd, POLLIN, 1000, &revents), 1);
	EQ(revents, POLLIN);
	h = (void *)ring_frame(&r, 0);
	MUST(wait_status(&h->status, 1000));
	EQ(h->len, 64);
	EQ(h->snaplen, 64);
	EQ(h->mac, 66);
	EQ(h->net, 80);
	CHECK(h->sec > 1000000000);
	CHECK(h->nsec < 1000000000);
	EQ(memcmp((u8 *)h + h->mac, txbuf, 64), 0);
	a = (void *)((u8 *)h + sizeof(*h));
	EQ(a->family, AF_PACKET);
	EQ(a->protocol, htons(ETH_P_TEST));
	EQ(a->ifindex, ifi);
	EQ(a->hatype, ARPHRD_ETHER);
	EQ(a->pkttype, PACKET_BROADCAST);
	EQ(a->halen, 6);
	EQ(memcmp(a->addr, peermac, 6), 0);
	/* Nothing is queued besides the ring. */
	EQ(recvll(r.fd, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, 0), -EAGAIN);
	/* Readable while the program has not given the last frame back. */
	EQ(pollfor(r.fd, POLLIN, 0, 0), 1);
	store(&h->status, TP_STATUS_KERNEL);
	EQ(pollfor(r.fd, POLLIN, 0, 0), 0);

	/* Several times around. */
	next = 1;
	for (round = 0; round < 5; round++) {
		for (i = 0; i < 6; i++) {
			mkframe(txbuf, mac, peermac, 64 + i, 'x',
			    round * 6 + i);
			PEER_SEND(txbuf, 64 + i);
		}
		for (i = 0; i < 6; i++, next = (next + 1) % 8) {
			u8 *d;

			h = (void *)ring_frame(&r, next);
			MUST(wait_status(&h->status, 1000));
			d = (u8 *)h + h->mac;
			EQ(h->len, 64 + i);
			EQ(d[16] << 8 | d[17], round * 6 + i);
			CHECK((h->status & TP_STATUS_LOSING) == 0);
			store(&h->status, TP_STATUS_KERNEL);
		}
	}
	get_stats(r.fd, 1, &st);
	EQ(st.packets, 31);
	EQ(st.drops, 0);

	/* A full ring loses what does not fit, and says so. */
	for (i = 0; i < 12; i++) {
		mkframe(txbuf, mac, peermac, 64, 'y', i);
		PEER_SEND(txbuf, 64);
	}
	msleep(200);
	for (i = 0; i < 8; i++) {
		h = (void *)ring_frame(&r, (next + i) % 8);
		CHECK((load(&h->status) & TP_STATUS_USER) != 0);
		EQ(((u8 *)h + h->mac)[17], i);
	}
	store(&((struct hdr2 *)ring_frame(&r, next))->status,
	    TP_STATUS_KERNEL);
	mkframe(txbuf, mac, peermac, 64, 'y', 12);
	PEER_SEND(txbuf, 64);
	h = (void *)ring_frame(&r, next);
	MUST(wait_status(&h->status, 1000));
	EQ(((u8 *)h + h->mac)[17], 12);
	CHECK((h->status & TP_STATUS_LOSING) != 0);
	get_stats(r.fd, 1, &st);
	EQ(st.packets, 13);
	EQ(st.drops, 4);
	for (i = 0; i < 8; i++)
		store(ring_frame(&r, i), TP_STATUS_KERNEL);
	next = (next + 1) % 8;

	/* The ring's memory is shared with a child. */
	pid = call(NR_fork);
	if (pid == 0) {
		mkframe(txbuf, mac, peermac, 64, 'z', 7);
		PEER_SEND(txbuf, 64);
		h = (void *)ring_frame(&r, next);
		MUST(wait_status(&h->status, 1000));
		EQ(((u8 *)h + h->mac)[17], 7);
		store(&h->status, TP_STATUS_KERNEL);
		quit(failed);
	}
	MUST(pid > 0);
	EQ(call(NR_wait4, pid, &status, 0, 0), pid);
	EQ(status, 0);

	/* Mapped, the ring stays. */
	{
		struct req3 none;

		memset(&none, 0, sizeof(none));
		EQ(ring_request(r.fd, 1, &none), -EBUSY);
		EQ(call(NR_munmap, r.map, r.size), 0);
		EQ(ring_request(r.fd, 1, &none), 0);
		EQ(setint(r.fd, SOL_PACKET, PACKET_VERSION, 2), 0);
		EQ(ring_mmap(r.fd, r.size), -EINVAL);
		/* Without the ring, frames are queued again. */
		mkframe(txbuf, mac, peermac, 64, 'z', 8);
		PEER_SEND(txbuf, 64);
		EQ(next_frame(r.fd, 14, 'z', 0, 500), 64);
	}
	call(NR_close, r.fd);

	/* A frame too long for its slot is cut. */
	ring_open(&r, SOCK_RAW, 1, 4096, 1, 256, 0);
	EQ(bindll(r.fd, ifi, ETH_P_TEST), 0);
	mkframe(txbuf, mac, peermac, 1000, 'w', 1);
	PEER_SEND(txbuf, 1000);
	h = (void *)ring_frame(&r, 0);
	MUST(wait_status(&h->status, 1000));
	EQ(h->len, 1000);
	EQ(h->snaplen, 256 - 66);
	EQ(memcmp((u8 *)h + h->mac, txbuf, 256 - 66), 0);
	EQ(load(ring_frame(&r, 1)), TP_STATUS_KERNEL);

	/* The filter's length, too. */
	store(&h->status, TP_STATUS_KERNEL);
	EQ(kind_filter(r.fd, 14, 'w', 30), 0);
	mkframe(txbuf, mac, peermac, 100, 'w', 2);
	PEER_SEND(txbuf, 100);
	h = (void *)ring_frame(&r, 1);
	MUST(wait_status(&h->status, 1000));
	EQ(h->len, 100);
	EQ(h->snaplen, 30);

	/*
	 * A closed socket's mapping stays.  Whether the socket is still fed
	 * until it is unmapped is the system's business.
	 */
	n = call(NR_close, r.fd);
	EQ(n, 0);
	PEER_SEND(txbuf, 100);
	msleep(50);
	EQ(h->len, 100);
	EQ(call(NR_munmap, r.map, r.size), 0);
}

static void
sec_ring1(void)
{
	struct ring r;
	struct stats st;
	struct hdr1 *h;
	struct sll *a;
	u8 mac[6];
	u32 i;
	int ifi;

	ifi = ifindex_of(ifname);
	MUST(ifi > 0);
	hwaddr_of(ifname, mac);

	/* The version a program that does not ask gets. */
	ring_open(&r, SOCK_RAW, 0, 4096, 2, 2048, 0);
	EQ(bindll(r.fd, ifi, ETH_P_TEST), 0);
	peer_open(peername);
	for (i = 0; i < 12; i++) {
		mkframe(txbuf, mac, peermac, 64, '1', i);
		PEER_SEND(txbuf, 64);
		h = (void *)ring_frame(&r, i % 4);
		MUST(wait_status(h, 1000));
		EQ(h->len, 64);
		EQ(h->snaplen, 64);
		EQ(h->mac, 66);
		EQ(h->net, 80);
		CHECK(h->sec > 1000000000);
		CHECK(h->usec < 1000000);
		EQ(((u8 *)h + h->mac)[17], i);
		a = (void *)((u8 *)h + 32);
		EQ(a->family, AF_PACKET);
		EQ(a->ifindex, ifi);
		EQ(a->pkttype, PACKET_HOST);
		store(h, TP_STATUS_KERNEL);
	}
	get_stats(r.fd, 0, &st);
	EQ(st.packets, 12);
}

/* Walk a retired block; returns the number after its last frame. */
static u32
block_walk(const u8 *base, int kind, u32 seq, int len, int line)
{
	const struct block *b = (const void *)base;
	const struct hdr3 *h;
	const struct sll *a;
	const u8 *d;
	u32 i, off;

	off = b->offset_to_first_pkt;
	for (i = 0; i < b->num_pkts; i++, seq++) {
		h = (const void *)(base + off);
		a = (const void *)(base + off + sizeof(*h));
		d = (const u8 *)h + h->mac;
		eq_(h->len, len, "tp_len", line);
		eq_(h->snaplen, len, "tp_snaplen", line);
		eq_(h->mac, 82, "tp_mac", line);
		eq_(h->net, 96, "tp_net", line);
		eq_(h->sec > 1000000000, 1, "tp_sec", line);
		eq_(a->family, AF_PACKET, "sll_family", line);
		eq_(a->pkttype, PACKET_HOST, "sll_pkttype", line);
		eq_(d[15], kind, "kind", line);
		eq_(d[16] << 8 | d[17], seq, "seq", line);
		eq_(off % 8, 0, "alignment", line);
		if (i + 1 == b->num_pkts)
			eq_(h->next_offset, 0, "last", line);
		off += h->next_offset;
		eq_(off < b->blk_len + 8, 1, "in the block", line);
	}
	return seq;
}
#define	WALK(base, kind, seq, len)	block_walk(base, kind, seq, len, __LINE__)

static void
sec_ring3(void)
{
	struct ring r;
	struct stats st;
	struct block *b[4];
	u8 mac[6];
	u64 seqnum;
	u32 i, seq, cur;
	int ifi, revents;

	ifi = ifindex_of(ifname);
	MUST(ifi > 0);
	hwaddr_of(ifname, mac);

	{
		int s = psock(SOCK_RAW, 0);
		struct req3 q = { 4096, 4, 2048, 8, 50, 0, 0 };

		EQ(setint(s, SOL_PACKET, PACKET_VERSION, 2), 0);
		EQ(setopt(s, SOL_PACKET, PACKET_RX_RING, &q,
		    sizeof(struct req)), -EINVAL);
		call(NR_close, s);
	}

	ring_open(&r, SOCK_RAW, 2, 4096, 4, 2048, 100);
	for (i = 0; i < 4; i++) {
		b[i] = (void *)(r.map + i * 4096);
		EQ(load(&b[i]->status), TP_STATUS_KERNEL);
	}
	EQ(bindll(r.fd, ifi, ETH_P_TEST), 0);
	peer_open(peername);
	EQ(pollfor(r.fd, POLLIN, 300, 0), 0);

	/* A block that does not fill is handed over in time. */
	for (i = 0; i < 3; i++) {
		mkframe(txbuf, mac, peermac, 64, '3', i);
		PEER_SEND(txbuf, 64);
	}
	EQ(pollfor(r.fd, POLLIN, 2000, &revents), 1);
	EQ(revents, POLLIN);
	MUST(wait_status(&b[0]->status, 1000));
	EQ(b[0]->status, TP_STATUS_USER | TP_STATUS_BLK_TMO);
	EQ(b[0]->num_pkts, 3);
	EQ(b[0]->offset_to_first_pkt, 48);
	EQ(b[0]->version, 2);
	EQ(b[0]->offset_to_priv, 48);
	CHECK(b[0]->first_sec > 1000000000);
	CHECK(b[0]->blk_len > 48 && b[0]->blk_len <= 4096);
	CHECK(b[0]->last_sec >= b[0]->first_sec);
	WALK((u8 *)b[0], '3', 0, 64);
	seqnum = b[0]->seq_num;
	store(&b[0]->status, TP_STATUS_KERNEL);
	EQ(pollfor(r.fd, POLLIN, 300, 0), 0);

	/*
	 * Three frames of 1000 bytes fill a block.  With every block the
	 * program's, frames are lost.
	 */
	for (i = 0; i < 17; i++) {
		mkframe(txbuf, mac, peermac, 1000, '4', i);
		PEER_SEND(txbuf, 1000);
	}
	msleep(400);
	/* The three from before, and these; the lost ones are counted. */
	get_stats(r.fd, 2, &st);
	EQ(st.packets, 20);
	EQ(st.drops, 5);
	CHECK(st.freeze >= 1);
	seq = 0;
	for (i = 0; i < 4; i++) {
		cur = (1 + i) % 4;
		MUST(wait_status(&b[cur]->status, 1000));
		EQ(b[cur]->num_pkts, 3);
		EQ(b[cur]->seq_num, seqnum + 1 + i);
		seq = WALK((u8 *)b[cur], '4', seq, 1000);
		store(&b[cur]->status, TP_STATUS_KERNEL);
	}
	EQ(seq, 12);

	/* Once blocks are free, frames arrive again, around and around. */
	cur = 1;
	for (i = 0; i < 12; i++, cur = (cur + 1) % 4) {
		mkframe(txbuf, mac, peermac, 64 + i * 100, '5', i);
		PEER_SEND(txbuf, 64 + i * 100);
		MUST(wait_status(&b[cur]->status, 2000));
		EQ(b[cur]->num_pkts, 1);
		WALK((u8 *)b[cur], '5', i, 64 + i * 100);
		store(&b[cur]->status, TP_STATUS_KERNEL);
	}
	get_stats(r.fd, 2, &st);
	EQ(st.packets, 12);
	EQ(st.drops, 0);
	call(NR_close, r.fd);
	EQ(call(NR_munmap, r.map, r.size), 0);
}

static void
sec_cooked(void)
{
	struct ring r;
	struct hdr2 *h;
	struct sll *a;
	u8 mac[6];
	int ifi, s;
	long map;

	ifi = ifindex_of(ifname);
	MUST(ifi > 0);
	hwaddr_of(ifname, mac);
	peer_open(peername);

	/* Room in front of the data, as libpcap asks for its own header. */
	memset(&r, 0, sizeof(r));
	r.fd = s = psock(SOCK_DGRAM, 0);
	EQ(setint(s, SOL_PACKET, PACKET_VERSION, 1), 0);
	EQ(setint(s, SOL_PACKET, PACKET_RESERVE, 20), 0);
	r.req.block_size = 4096;
	r.req.block_nr = 2;
	r.req.frame_size = 2048;
	r.req.frame_nr = 4;
	EQ(ring_request(s, 1, &r.req), 0);
	map = ring_mmap(s, 8192);
	MUST(map > 0 || map < -4095);
	r.map = (u8 *)map;
	EQ(bindll(s, ifi, ETH_P_TEST), 0);

	mkframe(txbuf, mac, peermac, 64, 'c', 0);
	PEER_SEND(txbuf, 64);
	h = (void *)ring_frame(&r, 0);
	MUST(wait_status(&h->status, 1000));
	EQ(h->len, 50);
	EQ(h->snaplen, 50);
	EQ(h->mac, 100);
	EQ(h->net, 100);
	EQ(memcmp((u8 *)h + h->mac, txbuf + 14, 50), 0);
	a = (void *)((u8 *)h + sizeof(*h));
	EQ(a->protocol, htons(ETH_P_TEST));
	EQ(a->halen, 6);
	EQ(memcmp(a->addr, peermac, 6), 0);

	/* The same on a raw socket: before the link header. */
	memset(&r, 0, sizeof(r));
	r.fd = s = psock(SOCK_RAW, 0);
	EQ(setint(s, SOL_PACKET, PACKET_VERSION, 1), 0);
	EQ(setint(s, SOL_PACKET, PACKET_RESERVE, 4), 0);
	r.req.block_size = 4096;
	r.req.block_nr = 1;
	r.req.frame_size = 2048;
	r.req.frame_nr = 2;
	EQ(ring_request(s, 1, &r.req), 0);
	map = ring_mmap(s, 4096);
	MUST(map > 0 || map < -4095);
	r.map = (u8 *)map;
	EQ(bindll(s, ifi, ETH_P_TEST), 0);
	PEER_SEND(txbuf, 64);
	h = (void *)ring_frame(&r, 0);
	MUST(wait_status(&h->status, 1000));
	EQ(h->mac, 70);
	EQ(h->net, 84);
	EQ(memcmp((u8 *)h + h->mac, txbuf, 64), 0);
}

static void
sec_limits(void)
{
	static const struct req bad[] = {
		{ 0, 1, 2048, 1 },		/* no block size */
		{ 5000, 1, 2048, 2 },		/* not whole pages */
		{ 4096, 1, 32, 128 },		/* shorter than a header */
		{ 4096, 1, 2047, 2 },		/* not aligned */
		{ 4096, 1, 2048, 3 },		/* numbers that don't agree */
		{ 4096, 1, 8192, 1 },		/* longer than a block */
		{ 4096, 0, 2048, 2 },		/* frames without blocks */
		{ 4096, 1, 0, 0 },		/* no frames */
	};
	/*
	 * Refused for their numbers alone: a system must not be asked to
	 * try to get this much.  See sec_quota for what is merely too much.
	 */
	static const struct req huge[] = {
		{ 1U << 31, 2, 1U << 12, 1U << 20 },
		{ 4096, 0x80000000U, 2048, 0 },
		{ 0xfffff000U, 0xfffff000U, 16384, 0xffffffffU },
		{ 1U << 16, 1U << 16, 16, 0 },
	};
	struct req none = { 0, 0, 0, 0 };
	u32 i;
	long r;
	int s, v;

	s = psock(SOCK_RAW, 0);
	EQ(setint(s, SOL_PACKET, PACKET_VERSION, 1), 0);
	EQ(ring_mmap(s, 4096), -EINVAL);
	EQ(setopt(s, SOL_PACKET, PACKET_RX_RING, &none, sizeof(none)), 0);
	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		r = setopt(s, SOL_PACKET, PACKET_RX_RING, &bad[i],
		    sizeof(bad[i]));
		eq_(r, -EINVAL, "bad ring", 2000 + i);
	}
	for (i = 0; i < sizeof(huge) / sizeof(huge[0]); i++) {
		r = setopt(s, SOL_PACKET, PACKET_RX_RING, &huge[i],
		    sizeof(huge[i]));
		eq_(r == -ENOMEM || r == -EINVAL, 1, "huge ring", 3000 + i);
	}
	EQ(setopt(s, SOL_PACKET, PACKET_RX_RING, &none, 4), -EINVAL);
	r = setopt(s, SOL_PACKET, PACKET_RX_RING, (void *)1, sizeof(none));
	CHECK(r == -EFAULT || r == -EINVAL);
	EQ(ring_mmap(s, 4096), -EINVAL);

	EQ(setint(s, SOL_PACKET, PACKET_VERSION, 3), -EINVAL);
	EQ(setint(s, SOL_PACKET, PACKET_VERSION, -1), -EINVAL);
	EQ(setopt(s, SOL_PACKET, PACKET_VERSION, &i, 2), -EINVAL);
	EQ(setint(s, SOL_PACKET, PACKET_RESERVE, -1), -EINVAL);
	EQ(setint(s, SOL_PACKET, 99, 0), -ENOPROTOOPT);
	EQ(getint(s, SOL_PACKET, 99, &v), -ENOPROTOOPT);

	/* The map is of the whole ring and starts at its start. */
	{
		struct req q = { 8192, 2, 2048, 8 };

		EQ(setopt(s, SOL_PACKET, PACKET_RX_RING, &q, sizeof(q)), 0);
	}
	EQ(ring_mmap(s, 8192), -EINVAL);
	EQ(ring_mmap(s, 32768), -EINVAL);
	r = call(NR_mmap, 0, 16384, 3, 1, s, SYS(16384, 4));
	EQ(r, -EINVAL);
	r = ring_mmap(s, 16384);
	CHECK(r > 0 || r < -4095);
}

/*
 * More ring than a system should hand out.  Not for Linux, which tries to
 * get whatever is asked for.
 */
static void
sec_quota(void)
{
	struct req one = { 1U << 22, 1U << 10, 2048, 1U << 21 };
	struct req big = { 1U << 22, 16, 2048, 1U << 15 };
	int s, i, n;

	s = psock(SOCK_RAW, 0);
	EQ(setint(s, SOL_PACKET, PACKET_VERSION, 1), 0);
	EQ(setopt(s, SOL_PACKET, PACKET_RX_RING, &one, sizeof(one)), -ENOMEM);
	/* All rings together are bounded, too. */
	for (n = 0; n < 512; n++) {
		s = psock(SOCK_RAW, 0);
		if (setopt(s, SOL_PACKET, PACKET_RX_RING, &big, sizeof(big)) !=
		    0)
			break;
	}
	CHECK(n > 0 && n < 512);
	EQ(setopt(s, SOL_PACKET, PACKET_RX_RING, &big, sizeof(big)), -ENOMEM);
	/* What is given back can be had again. */
	for (i = s - 1; i > s - 3; i--)
		call(NR_close, i);
	EQ(setopt(s, SOL_PACKET, PACKET_RX_RING, &big, sizeof(big)), 0);
}

static void
sec_send(void)
{
	struct sll a;
	struct msg m;
	struct iov v[3];
	u8 mac[6];
	long n;
	int s, u, d, all, idx;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	hwaddr_of(ifname, mac);
	peer_open(peername);

	s = bound(SOCK_RAW, idx, ETH_P_ALL);
	mkframe(txbuf, peermac, mac, 100, 'A', 0);
	EQ(sendb(s, txbuf, 100), 100);
	EQ(peer_recv('A', 500), 100);
	EQ(memcmp(peerbuf, txbuf, 100), 0);
	/* Not to its own sender. */
	NOTHING(s, 14, 'A');

	/* An unbound socket sends where the address says. */
	u = psock(SOCK_RAW, 0);
	memset(&a, 0, sizeof(a));
	a.family = AF_PACKET;
	a.ifindex = idx;
	mkframe(txbuf, peermac, mac, 100, 'B', 0);
	EQ(SOCK(S_SENDTO, u, txbuf, 100, 0, &a, sizeof(a)), 100);
	EQ(peer_recv('B', 500), 100);
	EQ(memcmp(peerbuf, txbuf, 100), 0);

	v[0].base = txbuf;
	v[0].len = 7;
	v[1].base = txbuf + 7;
	v[1].len = 13;
	v[2].base = txbuf + 20;
	v[2].len = 280;
	memset(&m, 0, sizeof(m));
	m.iov = v;
	m.iovlen = 3;
	mkframe(txbuf, peermac, mac, 300, 'C', 0);
	EQ(SOCK(S_SENDMSG, s, &m, 0), 300);
	EQ(peer_recv('C', 500), 300);
	EQ(memcmp(peerbuf, txbuf, 300), 0);

	/* A cooked socket's link header is made from the address. */
	d = psock(SOCK_DGRAM, 0);
	all = bound(SOCK_RAW, idx, ETH_P_ALL);
	memset(&a, 0, sizeof(a));
	a.family = AF_PACKET;
	a.ifindex = idx;
	a.protocol = htons(ETH_P_TEST);
	a.halen = 6;
	memcpy(a.addr, peermac, 6);
	mkframe(txbuf, peermac, mac, 100, 'D', 0);
	EQ(SOCK(S_SENDTO, d, txbuf + 14, 86, 0, &a, sizeof(a)), 86);
	EQ(peer_recv('D', 500), 100);
	EQ(memcmp(peerbuf, txbuf, 100), 0);
	n = next_frame(all, 14, 'D', &a, 500);
	EQ(n, 100);
	EQ(a.pkttype, PACKET_OUTGOING);

	/* The longest frames. */
	mkframe(txbuf, peermac, mac, 1514, 'E', 0);
	EQ(sendb(s, txbuf, 1514), 1514);
	EQ(peer_recv('E', 500), 1514);
	/* With a VLAN tag, four bytes more. */
	mkframe(txbuf, peermac, mac, 1518, 'F', 0);
	txbuf[12] = ETH_P_8021Q >> 8;
	txbuf[13] = 0;
	txbuf[14] = 0;
	txbuf[15] = 5;
	txbuf[16] = ETH_P_TEST >> 8;
	txbuf[17] = ETH_P_TEST & 0xff;
	EQ(sendb(s, txbuf, 1518), 1518);
}

static void
sec_senderr(void)
{
	struct sll a;
	u8 mac[6];
	int s, u, d, idx;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	hwaddr_of(ifname, mac);
	mkframe(txbuf, peermac, mac, 2000, 'G', 0);

	u = psock(SOCK_RAW, 0);
	EQ(sendb(u, txbuf, 100), -ENXIO);
	memset(&a, 0, sizeof(a));
	a.family = AF_PACKET;
	a.ifindex = 99999;
	EQ(SOCK(S_SENDTO, u, txbuf, 100, 0, &a, sizeof(a)), -ENXIO);
	a.ifindex = idx;
	EQ(SOCK(S_SENDTO, u, txbuf, 100, 0, &a, 10), -EINVAL);

	s = bound(SOCK_RAW, idx, 0);
	EQ(sendb(s, txbuf, 10), -EINVAL);
	EQ(sendb(s, txbuf, 1515), -EMSGSIZE);
	EQ(sendb(s, txbuf, 1518), -EMSGSIZE);
	EQ(sendb(s, txbuf, 2000), -EMSGSIZE);
	EQ(sendb(s, (void *)1, 100), -EFAULT);

	/* A cooked socket needs to be told whom to send to. */
	d = bound(SOCK_DGRAM, idx, 0);
	EQ(sendb(d, txbuf, 100), -EINVAL);
	a.protocol = htons(ETH_P_TEST);
	a.halen = 6;
	memcpy(a.addr, peermac, 6);
	EQ(SOCK(S_SENDTO, d, txbuf, 1501, 0, &a, sizeof(a)), -EMSGSIZE);
	EQ(SOCK(S_SENDTO, d, txbuf, 100, 0, &a, 14), -EINVAL);
}

static void
sec_down(void)
{
	u8 mac[6];
	int s, t, idx;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	memset(mac, 2, sizeof(mac));
	mkframe(txbuf, peermac, mac, 100, 'H', 0);

	/* Bound all the same, with the news as the socket's error. */
	s = psock(SOCK_RAW, 0);
	EQ(bindll(s, idx, ETH_P_ALL), 0);
	EQ(so_error(s), ENETDOWN);
	EQ(so_error(s), 0);
	EQ(sendb(s, txbuf, 100), -ENETDOWN);
	t = psock(SOCK_RAW, 0);
	EQ(bindll(t, idx, 0), 0);
	EQ(so_error(t), 0);
}

static void
sec_any(void)
{
	struct sll a;
	struct sin to;
	long n;
	int unbound, zero, idx, lo, udp, i;

	idx = ifindex_of(ifname);
	lo = ifindex_of(loopback_name());
	MUST(idx > 0 && lo > 0);
	udp_listener(&udp, &to);
	unbound = psock(SOCK_DGRAM, ETH_P_ALL);
	zero = bound(SOCK_DGRAM, 0, ETH_P_ALL);
	peer_open(peername);

	mkframe(txbuf, broadcast, peermac, 64, 'I', 0);
	PEER_SEND(txbuf, 64);
	n = next_on(unbound, idx, 'I', &a, 500);
	EQ(n, 50);
	EQ(a.ifindex, idx);
	EQ(a.hatype, ARPHRD_ETHER);
	n = next_on(zero, idx, 'I', &a, 500);
	EQ(n, 50);
	EQ(a.ifindex, idx);

	udp_send(&to, "any");
	for (i = 0; i < 2; i++) {
		n = next_udp(zero, 0, to.port, &a);
		EQ(n, 28 + 3);
		EQ(a.ifindex, lo);
		EQ(a.hatype, ARPHRD_LOOPBACK);
		EQ(a.pkttype, i == 0 ? PACKET_OUTGOING : PACKET_HOST);
	}
}

static void
ready(void)
{
	char c;

	say("ready\n");
	call(NR_read, 0, &c, 1);
}

/* An interface that appears after the socket is captured too. */
static void
sec_anynew(void)
{
	struct sll a;
	long n;
	int s, idx;

	s = psock(SOCK_DGRAM, ETH_P_ALL);
	ready();
	idx = ifindex_of(ifname);
	MUST(idx > 0);
	peer_open(peername);
	mkframe(txbuf, broadcast, peermac, 64, 'J', 0);
	PEER_SEND(txbuf, 64);
	n = next_on(s, idx, 'J', &a, 1000);
	EQ(n, 50);
	EQ(a.ifindex, idx);
}

static void
member(int s, int op, int ifindex, int type, const u8 *addr, long want,
    int line)
{
	struct mreq m;

	memset(&m, 0, sizeof(m));
	m.ifindex = ifindex;
	m.type = type;
	if (addr != 0) {
		m.alen = 6;
		memcpy(m.addr, addr, 6);
	}
	eq_(setopt(s, SOL_PACKET, op, &m, sizeof(m)), want, "membership", line);
}
#define	ADD(s, i, t, a, want)						\
	member(s, PACKET_ADD_MEMBERSHIP, i, t, a, want, __LINE__)
#define	DROP(s, i, t, a, want)						\
	member(s, PACKET_DROP_MEMBERSHIP, i, t, a, want, __LINE__)

static void
sec_members(void)
{
	struct mreq m;
	int s, idx;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	s = psock(SOCK_RAW, 0);
	ADD(s, idx, PACKET_MR_PROMISC, 0, 0);
	ADD(s, idx, PACKET_MR_PROMISC, 0, 0);
	DROP(s, idx, PACKET_MR_PROMISC, 0, 0);
	DROP(s, idx, PACKET_MR_PROMISC, 0, 0);
	ADD(s, idx, PACKET_MR_MULTICAST, groupmac, 0);
	DROP(s, idx, PACKET_MR_MULTICAST, groupmac, 0);
	ADD(s, idx, PACKET_MR_ALLMULTI, 0, 0);
	DROP(s, idx, PACKET_MR_ALLMULTI, 0, 0);
	ADD(s, idx, PACKET_MR_UNICAST, othermac, 0);
	DROP(s, idx, PACKET_MR_UNICAST, othermac, 0);
	ADD(s, 99999, PACKET_MR_PROMISC, 0, -ENODEV);
	/* A type that means nothing here does nothing. */
	ADD(s, idx, 9, 0, 0);
	DROP(s, idx, PACKET_MR_PROMISC, 0, 0);
	memset(&m, 0, sizeof(m));
	m.ifindex = idx;
	m.type = PACKET_MR_MULTICAST;
	m.alen = 9;
	EQ(setopt(s, SOL_PACKET, PACKET_ADD_MEMBERSHIP, &m, sizeof(m)),
	    -EINVAL);
	EQ(setopt(s, SOL_PACKET, PACKET_ADD_MEMBERSHIP, &m, 4), -EINVAL);
	/* Left for close to undo. */
	ADD(s, idx, PACKET_MR_PROMISC, 0, 0);
	ADD(s, idx, PACKET_MR_MULTICAST, groupmac, 0);
	ADD(s, idx, PACKET_MR_ALLMULTI, 0, 0);
}

/* The caller looks at the interface between the steps. */
static void
sec_holdpromisc(void)
{
	int s, t, idx;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	s = psock(SOCK_RAW, 0);
	t = psock(SOCK_RAW, 0);
	ADD(s, idx, PACKET_MR_PROMISC, 0, 0);
	ADD(t, idx, PACKET_MR_PROMISC, 0, 0);
	ready();
	DROP(s, idx, PACKET_MR_PROMISC, 0, 0);
	ready();
	call(NR_close, t);
	ready();
}

/* The interface goes away under a mapped ring. */
static void
sec_remove(void)
{
	struct ring r;
	struct sll a;
	u8 mac[6];
	int idx, revents;

	idx = ifindex_of(ifname);
	MUST(idx > 0);
	memset(mac, 2, sizeof(mac));
	ring_open(&r, SOCK_RAW, 2, 4096, 2, 2048, 100);
	/* A protocol nothing sends: only the removal wakes the poll. */
	EQ(bindll(r.fd, idx, ETH_P_TEST), 0);
	ready();
	EQ(pollfor(r.fd, POLLIN, 5000, &revents), 1);
	CHECK((revents & POLLERR) != 0);
	/* Going down comes first, being gone a moment later. */
	msleep(500);
	EQ(so_error(r.fd), ENETDOWN);
	EQ(so_error(r.fd), 0);
	CHECK(getname(r.fd, &a) > 0);
	EQ(a.ifindex, -1);
	EQ(sendb(r.fd, txbuf, 100), -ENXIO);
	CHECK(load(&((struct block *)r.map)->status) <= 0x21);
	EQ(call(NR_close, r.fd), 0);
	(void)*(volatile u8 *)(r.map + 8191);
}

/* A mapping that outlives its socket, and the module. */
static void
sec_holdmap(void)
{
	struct ring r;
	int idx;

	idx = ifindex_of(loopback_name());
	MUST(idx > 0);
	ring_open(&r, SOCK_RAW, 1, 4096, 4, 2048, 0);
	EQ(bindll(r.fd, idx, ETH_P_ALL), 0);
	EQ(call(NR_close, r.fd), 0);
	(void)load(r.map);
	store(r.map + 100, 12345);
	EQ(load(r.map + 100), 12345);
}

/*
 * Sockets and rings come and go while frames arrive, and the caller takes
 * the interface away and brings it back.  Only that the system stands is
 * asked for.
 */
static void
sec_churn(void)
{
	struct sin to;
	struct mreq m;
	int udp, i;

	udp_listener(&udp, &to);
	for (i = 0; i < 300; i++) {
		struct req3 q = { 4096, 2, 2048, 4, 1, 0, 0 };
		int version = i % 3, idx = ifindex_of(ifname);
		long s, map;

		s = psock(i % 2 ? SOCK_DGRAM : SOCK_RAW,
		    i % 4 < 2 ? ETH_P_ALL : 0);
		MUST(s >= 0);
		memset(&m, 0, sizeof(m));
		m.ifindex = idx;
		m.type = PACKET_MR_PROMISC;
		if (idx > 0)
			setopt(s, SOL_PACKET, PACKET_ADD_MEMBERSHIP, &m,
			    sizeof(m));
		setint(s, SOL_PACKET, PACKET_VERSION, version);
		EQ(ring_request(s, version, &q), 0);
		map = ring_mmap(s, 8192);
		MUST(map > 0 || map < -4095);
		bindll(s, idx > 0 && i % 5 != 0 ? idx : 0, ETH_P_ALL);
		udp_send(&to, "churn churn churn");
		pollfor(s, POLLIN, 0, 0);
		if (i % 7 == 0)
			msleep(2);
		if (i % 2) {
			call(NR_close, s);
			udp_send(&to, "after");
			call(NR_munmap, map, 8192);
		} else {
			struct req3 none = { 0, 0, 0, 0, 0, 0, 0 };

			call(NR_munmap, map, 8192);
			EQ(ring_request(s, version, &none), 0);
			call(NR_close, s);
		}
		while (recvll(udp, rxbuf, sizeof(rxbuf), MSG_DONTWAIT, 0) > 0)
			continue;
	}
}

/*
 * Open a socket with a ring, mapped, and become the program given: a
 * native one, which keeps the socket.
 */
static void
sec_exec(char **argv)
{
	static char *envp[] = { 0 };
	struct ring r;
	struct sll a;

	ring_open(&r, SOCK_RAW, 2, 4096, 4, 2048, 20);
	EQ(bindll(r.fd, ifindex_of(loopback_name()), ETH_P_ALL), 0);
	(void)getname(r.fd, &a);
	if (failed)
		quit(failed);
	call(NR_execve, argv[0], argv, envp);
	say("execve failed\n");
	quit(1);
}

static const struct {
	const char *name;
	void (*run)(void);
} sections[] = {
	{ "socket", sec_socket },
	{ "unpriv", sec_unpriv },
	{ "bind", sec_bind },
	{ "loopback", sec_loopback },
	{ "rawip", sec_rawip },
	{ "capture", sec_capture },
	{ "protocol", sec_protocol },
	{ "filter", sec_filter },
	{ "message", sec_message },
	{ "stats", sec_stats },
	{ "poll", sec_poll },
	{ "ring1", sec_ring1 },
	{ "ring2", sec_ring2 },
	{ "ring3", sec_ring3 },
	{ "cooked", sec_cooked },
	{ "limits", sec_limits },
	{ "quota", sec_quota },
	{ "send", sec_send },
	{ "senderr", sec_senderr },
	{ "down", sec_down },
	{ "any", sec_any },
	{ "anynew", sec_anynew },
	{ "members", sec_members },
	{ "holdpromisc", sec_holdpromisc },
	{ "remove", sec_remove },
	{ "holdmap", sec_holdmap },
	{ "churn", sec_churn },
};

void cmain(int, char **) __asm__("cmain") __attribute__((used, noreturn));

void
cmain(int argc, char **argv)
{
	unsigned int i;

	call(NR_alarm, 60);
	if (argc > 2 && streq(argv[1], "exec"))
		sec_exec(argv + 2);
	ifname = argc > 2 ? argv[2] : "";
	peername = argc > 3 ? argv[3] : "";
	for (i = 0; argc > 1 && i < sizeof(sections) / sizeof(sections[0]);
	    i++) {
		if (streq(argv[1], sections[i].name)) {
			sections[i].run();
			quit(failed);
		}
	}
	say("usage: h_packet section [interface [peer]]\n");
	quit(64);
}
