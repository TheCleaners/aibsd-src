/*
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What a Linux program is handed, and what it hands in, must be in Linux's
 * terms: numbers, flag words and layouts.  One section per subject.  The
 * program needs no library and no headers and builds both for x86_64 and
 * for i386; it passes on Linux itself, where "h_abi section" can be run to
 * check what it expects.
 */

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
"restorer:\n"
"	movq	$15, %rax\n"
"	syscall\n"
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
"restorer:\n"
"	movl	$173, %eax\n"
"	int	$0x80\n"
);
#define	SYS(x64, x32)	(x32)
#endif

long sys6(long, long, long, long, long, long, long);
void restorer(void) __asm__("restorer");

#define	call(n, ...)	call_(n, ## __VA_ARGS__, 0, 0, 0, 0, 0, 0)
#define	call_(n, a, b, c, d, e, f, ...)					\
	sys6(n, (long)(a), (long)(b), (long)(c), (long)(d), (long)(e),	\
	    (long)(f))

#define	NR_read			SYS(0, 3)
#define	NR_write		SYS(1, 4)
#define	NR_open			SYS(2, 5)
#define	NR_close		SYS(3, 6)
#define	NR_exit_group		SYS(231, 252)
#define	NR_getpid		SYS(39, 20)
#define	NR_getuid		SYS(102, 199)
#define	NR_kill			SYS(62, 37)
#define	NR_tgkill		SYS(234, 270)
#define	NR_alarm		SYS(37, 27)
#define	NR_fork			SYS(57, 2)
#define	NR_wait4		SYS(61, 114)
#define	NR_pause		SYS(34, 29)
#define	NR_nanosleep		SYS(35, 162)
#define	NR_rt_sigaction		SYS(13, 174)
#define	NR_rt_sigprocmask	SYS(14, 175)
#define	NR_rt_sigtimedwait	SYS(128, 177)
#define	NR_rt_sigqueueinfo	SYS(129, 178)
#define	NR_timer_create		SYS(222, 259)
#define	NR_timer_settime	SYS(223, 260)
#define	NR_timer_gettime	SYS(224, 261)
#define	NR_timerfd_create	SYS(283, 322)
#define	NR_timerfd_settime	SYS(286, 325)
#define	NR_timerfd_gettime	SYS(287, 326)
#define	NR_pipe2		SYS(293, 331)
#define	NR_ioctl		SYS(16, 54)
#define	NR_fcntl		SYS(72, 55)
#define	NR_poll			SYS(7, 168)
#define	NR_linkat		SYS(265, 303)
#define	NR_unlinkat		SYS(263, 301)
#define	NR_utimensat		SYS(280, 320)
#define	NR_faccessat2		439
#define	NR_getrlimit		SYS(97, 191)	/* i386: ugetrlimit */
#define	NR_setrlimit		SYS(160, 75)
#define	NR_statfs		SYS(137, 268)	/* i386: statfs64 */
#define	NR_epoll_create1	SYS(291, 329)
#define	NR_epoll_ctl		SYS(233, 255)
#define	NR_epoll_wait		SYS(232, 256)

#define	EPERM		1
#define	EAGAIN		11
#define	ENODEV		19
#define	EINVAL		22
#define	EINPROGRESS	115
#define	ECONNREFUSED	111

#define	SIGKILL		9
#define	SIGUSR1		10
#define	SIGSEGV		11
#define	SIGPIPE		13
#define	SIGCONT		18
#define	SIGSTOP		19

#define	SI_USER		0
#define	SI_QUEUE	(-1)
#define	SI_TIMER	(-2)
#define	SI_TKILL	(-6)

static int failed;

static void
say(const char *s)
{
	const char *e = s;

	while (*e != '\0')
		e++;
	call(NR_write, 1, s, e - s);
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

/* Both sides are evaluated once. */
#define	EQ(got, want)	eq_((got), (want), #got, __LINE__)
#define	CHECK(cond)	eq_((cond) != 0, 1, #cond, __LINE__)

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

static __attribute__((noreturn)) void
quit(int status)
{

	for (;;)
		call(NR_exit_group, status);
}

void *
memset(void *p, int c, __SIZE_TYPE__ n)
{
	volatile unsigned char *d = p;

	while (n-- > 0)
		*d++ = c;
	return p;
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

/* Signals. */

struct ksigaction {
	void *handler;
	ulong flags;
	void (*restorer)(void);
	unsigned long long mask;
};

struct ksiginfo {
	int signo, errnum, code;
#ifdef __x86_64__
	int pad0;
#endif
	union {
		int pad[28];
		struct {
			int pid, uid;
			long value;
		} rt;
		struct {
			int tid, overrun;
			long value;
		} timer;
	} u;
};

static volatile struct {
	int signo, code, pid;
} got;

static void
handler(int signo, struct ksiginfo *si, void *uc)
{

	got.signo = signo;
	got.code = si->code;
	got.pid = si->u.rt.pid;
}

static void
catch(int signo)
{
	struct ksigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.handler = (void *)handler;
	sa.flags = 0x04000000 /* SA_RESTORER */ | 4 /* SA_SIGINFO */;
	sa.restorer = restorer;
	call(NR_rt_sigaction, signo, &sa, 0, 8);
}

static void
block(unsigned long long set)
{

	call(NR_rt_sigprocmask, 0 /* SIG_BLOCK */, &set, 0, 8);
}

static long
sigwait_now(unsigned long long set, struct ksiginfo *si, long sec)
{
	long ts[2] = { sec, 0 };

	memset(si, 0, sizeof(*si));
	return call(NR_rt_sigtimedwait, &set, si, ts, 8);
}

#define	BIT(sig)	(1ULL << ((sig) - 1))

static void
sec_siginfo(void)
{
	const int pid = call(NR_getpid);
	struct ksiginfo si;
	unsigned long long set;
	int p[2], i;
	long n;

	/* Sent by the kernel with nothing to tell. */
	catch(SIGPIPE);
	EQ(call(NR_pipe2, p, 0), 0);
	call(NR_close, p[0]);
	got.code = 12345;
	call(NR_write, p[1], "x", 1);
	EQ(got.signo, SIGPIPE);
	EQ(got.code, SI_USER);

	/* A signal that looks like a fault but was sent by a process. */
	catch(SIGSEGV);
	call(NR_kill, pid, SIGSEGV);
	EQ(got.code, SI_USER);
	EQ(got.pid, pid);

	catch(SIGUSR1);
	call(NR_tgkill, pid, pid, SIGUSR1);
	EQ(got.code, SI_TKILL);
	EQ(got.pid, pid);

	/* More signals than there is room to remember. */
	set = 0;
	for (i = 34; i <= 62; i++)
		set |= BIT(i);
	block(set);
	for (i = 34; i <= 62; i++)
		call(NR_kill, pid, i);
	for (i = 34; i <= 62; i++) {
		n = sigwait_now(set, &si, 0);
		if (!CHECK(n >= 34 && n <= 62))
			break;
		EQ(si.signo, n);
		if (!EQ(si.code, SI_USER))
			break;
	}

	block(BIT(37));
	memset(&si, 0, sizeof(si));
	si.signo = 37;
	si.code = SI_QUEUE;
	si.u.rt.pid = pid;
	si.u.rt.value = 43;
	EQ(call(NR_rt_sigqueueinfo, pid, 37, &si), 0);
	EQ(sigwait_now(BIT(37), &si, 2), 37);
	EQ(si.code, SI_QUEUE);
	EQ(si.u.rt.pid, pid);
	EQ(si.u.rt.value, 43);

	block(BIT(SIGUSR1));
	call(NR_tgkill, pid, pid, SIGUSR1);
	EQ(sigwait_now(BIT(SIGUSR1), &si, 2), SIGUSR1);
	EQ(si.code, SI_TKILL);
	EQ(si.u.rt.pid, pid);
}

/* POSIX timers and timer descriptors. */

static void
sec_timers(void)
{
	struct {
		long value;
		int signo, notify;
		int pad[12];
	} sev;
	struct { long isec, insec, sec, nsec; } its, old;
	struct ksiginfo si;
	unsigned long long count;
	int id = -1;
	long fd;

	block(BIT(SIGUSR1));
	memset(&sev, 0, sizeof(sev));
	sev.value = 44;
	sev.signo = SIGUSR1;
	EQ(call(NR_timer_create, 1 /* CLOCK_MONOTONIC */, &sev, &id), 0);
	memset(&its, 0, sizeof(its));
	its.nsec = 1000000;
	EQ(call(NR_timer_settime, id, 0, &its, &old), 0);
	EQ(call(NR_timer_gettime, id, &old), 0);
	EQ(sigwait_now(BIT(SIGUSR1), &si, 5), SIGUSR1);
	EQ(si.code, SI_TIMER);
	EQ(si.u.timer.value, 44);

	fd = call(NR_timerfd_create, 1, 04000 /* TFD_NONBLOCK */);
	CHECK(fd >= 0);
	EQ(call(NR_timerfd_create, 1, 0x40000000), -EINVAL);
	CHECK(call(NR_fcntl, fd, 3 /* F_GETFL */) & 04000);
	EQ(call(NR_timerfd_settime, fd, 0, &its, &old), 0);
	memset(&old, 0x5a, sizeof(old));
	EQ(call(NR_timerfd_gettime, fd, &old), 0);
	EQ(old.sec, 0);
	CHECK(old.nsec >= 0 && old.nsec <= 1000000);
	msleep(20);
	count = 0;
	EQ(call(NR_read, fd, &count, 8), 8);
	EQ((long)count, 1);
}

static void
sec_wait(void)
{
	long ru[36], pid;
	int st;

	pid = call(NR_fork);
	if (pid == 0) {
		call(NR_alarm, 30);
		for (;;)
			call(NR_pause);
	}
	call(NR_kill, pid, SIGSTOP);
	st = 0;
	EQ(call(NR_wait4, pid, &st, 2 /* WUNTRACED */, 0), pid);
	EQ(st, 0x137f);
	call(NR_kill, pid, SIGCONT);
	st = 0;
	EQ(call(NR_wait4, pid, &st, 8 /* WCONTINUED */, 0), pid);
	EQ(st, 0xffff);
	call(NR_kill, pid, SIGKILL);
	memset(ru, 0xff, sizeof(ru));
	EQ(call(NR_wait4, pid, &st, 0, ru), pid);
	EQ(st, SIGKILL);
	/* ru_utime.tv_usec and ru_stime.tv_usec */
	CHECK((ulong)ru[1] < 1000000 && (ulong)ru[3] < 1000000);
}

/* Sockets.  i386 programs of the C library go through socketcall(2). */

enum {
	S_SOCKET = 1, S_BIND = 2, S_CONNECT = 3, S_LISTEN = 4,
	S_GETSOCKNAME = 6, S_SOCKETPAIR = 8, S_SEND = 9, S_RECV = 10,
	S_SETSOCKOPT = 14, S_GETSOCKOPT = 15, S_ACCEPT4 = 18,
};

static long
sock(int op, long a, long b, long c, long d, long e)
{
#ifdef __x86_64__
	static const short nr[] = {
		[S_SOCKET] = 41, [S_BIND] = 49, [S_CONNECT] = 42,
		[S_LISTEN] = 50, [S_GETSOCKNAME] = 51, [S_SOCKETPAIR] = 53,
		[S_SEND] = 44, [S_RECV] = 45, [S_SETSOCKOPT] = 54,
		[S_GETSOCKOPT] = 55, [S_ACCEPT4] = 288,
	};

	return sys6(nr[op], a, b, c, d, e, 0);
#else
	long args[6] = { a, b, c, d, e, 0 };

	return call(102, op, args);
#endif
}

#define	SOCK(op, a, b, c, d, e)					\
	sock(op, (long)(a), (long)(b), (long)(c), (long)(d), (long)(e))

struct sin {
	unsigned short family, port;
	unsigned int addr;
	char zero[8];
};

#define	LOOPBACK_ADDR	0x0100007f

static long
listener(struct sin *a)
{
	unsigned int len = sizeof(*a);
	long s;

	memset(a, 0, sizeof(*a));
	a->family = 2;
	a->addr = LOOPBACK_ADDR;
	s = SOCK(S_SOCKET, 2, 1, 0, 0, 0);
	EQ(SOCK(S_BIND, s, a, sizeof(*a), 0, 0), 0);
	EQ(SOCK(S_LISTEN, s, 4, 0, 0, 0), 0);
	EQ(SOCK(S_GETSOCKNAME, s, a, &len, 0, 0), 0);
	return s;
}

static void
sec_msgflags(void)
{
	struct sin a;
	int sp[2];
	long s, c;
	char b[8];

	EQ(SOCK(S_SOCKETPAIR, 1, 2 /* SOCK_DGRAM */, 0, sp, 0), 0);
	EQ(SOCK(S_RECV, sp[0], b, 1, 0x40 /* MSG_DONTWAIT */, 0), -EAGAIN);
	EQ(SOCK(S_SEND, sp[1], "x", 1, 0x4000 /* MSG_NOSIGNAL */, 0), 1);
	EQ(SOCK(S_RECV, sp[0], b, 1, 0x40, 0), 1);

	/* MSG_MORE is a hint on a stream. */
	EQ(SOCK(S_SOCKETPAIR, 1, 1 /* SOCK_STREAM */, 0, sp, 0), 0);
	EQ(SOCK(S_SEND, sp[0], "abc", 3, 0x8000 /* MSG_MORE */, 0), 3);
	s = listener(&a);
	c = SOCK(S_SOCKET, 2, 1, 0, 0, 0);
	EQ(SOCK(S_CONNECT, c, &a, sizeof(a), 0, 0), 0);
	EQ(SOCK(S_SEND, c, "abc", 3, 0x8000, 0), 3);
	call(NR_close, s);
}

static void
sec_accept4(void)
{
	struct sin a;
	long s, c, n;

	s = listener(&a);
	c = SOCK(S_SOCKET, 2, 1, 0, 0, 0);
	EQ(SOCK(S_CONNECT, c, &a, sizeof(a), 0, 0), 0);
	EQ(SOCK(S_ACCEPT4, s, 0, 0, 0x40000000, 0), -EINVAL);
	n = SOCK(S_ACCEPT4, s, 0, 0, 04000 /* SOCK_NONBLOCK */, 0);
	CHECK(n >= 0);
	CHECK(call(NR_fcntl, n, 3) & 04000);
}

static void
sec_soerror(void)
{
	struct { int fd; short events, revents; } pf;
	struct sin a;
	unsigned int len;
	int val;
	long s, e;

	/* A port that nobody listens on. */
	s = listener(&a);
	call(NR_close, s);
	s = SOCK(S_SOCKET, 2, 1 | 04000, 0, 0, 0);
	e = SOCK(S_CONNECT, s, &a, sizeof(a), 0, 0);
	if (e == -ECONNREFUSED)
		return;
	EQ(e, -EINPROGRESS);
	pf.fd = s;
	pf.events = 4 /* POLLOUT */;
	EQ(call(NR_poll, &pf, 1, 5000), 1);
	val = 0;
	len = sizeof(val);
	EQ(SOCK(S_GETSOCKOPT, s, 1, 4 /* SO_ERROR */, &val, &len), 0);
	EQ(val, ECONNREFUSED);
}

static void
sec_socktimeo(void)
{
	struct { long sec, usec; } tv;
	unsigned int len;
	char b[1];
	long s;
	int opt;

	s = SOCK(S_SOCKET, 2, 2, 0, 0, 0);
	for (opt = 20 /* SO_RCVTIMEO */; opt <= 21; opt++) {
		tv.sec = 2;
		tv.usec = 500000;
		EQ(SOCK(S_SETSOCKOPT, s, 1, opt, &tv, sizeof(tv)), 0);
		memset(&tv, 0x5a, sizeof(tv));
		len = sizeof(tv);
		EQ(SOCK(S_GETSOCKOPT, s, 1, opt, &tv, &len), 0);
		EQ(len, sizeof(tv));
		EQ(tv.sec, 2);
		/* Rounded up to clock ticks. */
		CHECK(tv.usec >= 500000 && tv.usec <= 510000);
	}
	tv.sec = 0;
	tv.usec = 20000;
	EQ(SOCK(S_SETSOCKOPT, s, 1, 20, &tv, sizeof(tv)), 0);
	{
		struct sin a;

		memset(&a, 0, sizeof(a));
		a.family = 2;
		a.addr = LOOPBACK_ADDR;
		EQ(SOCK(S_BIND, s, &a, sizeof(a), 0, 0), 0);
	}
	EQ(SOCK(S_RECV, s, b, 1, 0, 0), -EAGAIN);
}

/* Any buffer size is taken, and the nearest allowed one used. */
static void
sec_sockbuf(void)
{
	static const int sizes[] = { 0x7fffffff, -1, 0, 1, 64 << 20 };
	static const struct {
		int domain, type;
	} socks[] = { { 2, 1 }, { 2, 2 }, { 1, 1 }, { 1, 2 } };
	unsigned int i, j;
	int opt, v;
	long s;

	for (i = 0; i < sizeof(socks) / sizeof(socks[0]); i++) {
		s = SOCK(S_SOCKET, socks[i].domain, socks[i].type, 0, 0, 0);
		for (opt = 7 /* SO_SNDBUF */; opt <= 8; opt++) {
			for (j = 0; j < sizeof(sizes) / sizeof(sizes[0]);
			    j++) {
				v = sizes[j];
				EQ(SOCK(S_SETSOCKOPT, s, 1, opt, &v,
				    sizeof(v)), 0);
			}
		}
		call(NR_close, s);
	}
}

static void
sec_multicast(void)
{
	unsigned char byte;
	unsigned int len;
	int val, opt;
	long s;

	s = SOCK(S_SOCKET, 2, 2, 0, 0, 0);
	for (opt = 33 /* IP_MULTICAST_TTL */; opt <= 34; opt++) {
		val = -1;
		len = sizeof(val);
		EQ(SOCK(S_GETSOCKOPT, s, 0, opt, &val, &len), 0);
		EQ(len, sizeof(val));
		EQ(val, 1);
	}
	val = 5;
	EQ(SOCK(S_SETSOCKOPT, s, 0, 33, &val, sizeof(val)), 0);
	byte = 0;
	len = 1;
	EQ(SOCK(S_GETSOCKOPT, s, 0, 33, &byte, &len), 0);
	EQ(len, 1);
	EQ(byte, 5);
	byte = 7;
	EQ(SOCK(S_SETSOCKOPT, s, 0, 33, &byte, 1), 0);
	val = -1;
	len = sizeof(val);
	EQ(SOCK(S_GETSOCKOPT, s, 0, 33, &val, &len), 0);
	EQ(val, 7);
}

static void
sec_keepalive(void)
{
	static const struct { int opt, dflt; } t[] = {
		{ 4 /* TCP_KEEPIDLE */, 7200 }, { 5 /* TCP_KEEPINTVL */, 75 },
	};
	unsigned int len;
	int i, val;
	long s;

	s = SOCK(S_SOCKET, 2, 1, 0, 0, 0);
	for (i = 0; i < 2; i++) {
		val = 0;
		len = sizeof(val);
		EQ(SOCK(S_GETSOCKOPT, s, 6, t[i].opt, &val, &len), 0);
		EQ(val, t[i].dflt);
		val = 60;
		EQ(SOCK(S_SETSOCKOPT, s, 6, t[i].opt, &val, sizeof(val)), 0);
		val = 0;
		EQ(SOCK(S_GETSOCKOPT, s, 6, t[i].opt, &val, &len), 0);
		EQ(val, 60);
		val = 0;
		EQ(SOCK(S_SETSOCKOPT, s, 6, t[i].opt, &val, sizeof(val)),
		    -EINVAL);
		val = 32768;
		EQ(SOCK(S_SETSOCKOPT, s, 6, t[i].opt, &val, sizeof(val)),
		    -EINVAL);
	}
}

/* Interfaces. */

struct ifreq {
	char name[16];
	union {
		short flags;
		struct {
			unsigned short family;
			unsigned char data[14];
		} addr;
		char pad[sizeof(long) == 8 ? 24 : 16];
	} u;
};

static int
find_loopback(long s, struct ifreq *out)
{
	static struct ifreq list[64];
	struct { int len; struct ifreq *buf; } ifc;
	unsigned int i;

	ifc.len = sizeof(list);
	ifc.buf = list;
	if (!EQ(call(NR_ioctl, s, 0x8912 /* SIOCGIFCONF */, &ifc), 0))
		return 0;
	for (i = 0; i < ifc.len / sizeof(list[0]); i++) {
		const unsigned char *d = list[i].u.addr.data;

		if (d[2] == 127 && d[5] == 1) {
			memset(out, 0, sizeof(*out));
			for (int j = 0; j < 16; j++)
				out->name[j] = list[i].name[j];
			return 1;
		}
	}
	return CHECK(!"a loopback interface");
}

static void
sec_ifflags(void)
{
	struct ifreq r;
	long s, f, e;

	s = SOCK(S_SOCKET, 2, 2, 0, 0, 0);
	if (!find_loopback(s, &r))
		return;
	EQ(call(NR_ioctl, s, 0x8913 /* SIOCGIFFLAGS */, &r), 0);
	f = (unsigned short)r.u.flags;
	EQ(f & (0x1 | 0x8 | 0x40), 0x1 | 0x8 | 0x40); /* UP LOOPBACK RUNNING */
	EQ(f & (0x400 | 0x800 | 0x8000), 0);	/* MASTER SLAVE DYNAMIC */

	/* Writing back what was read changes nothing. */
	e = call(NR_ioctl, s, 0x8914 /* SIOCSIFFLAGS */, &r);
	if (call(NR_getuid) != 0)
		EQ(e, -EPERM);
	else
		EQ(e, 0);
	EQ(call(NR_ioctl, s, 0x8913, &r), 0);
	EQ((unsigned short)r.u.flags, f);

	memset(&r.u, 0x5a, sizeof(r.u));
	EQ(call(NR_ioctl, s, 0x8927 /* SIOCGIFHWADDR */, &r), 0);
	EQ(r.u.addr.family, 772);	/* ARPHRD_LOOPBACK */
	EQ(r.u.addr.data[0] | r.u.addr.data[5], 0);

	memset(&r, 0, sizeof(r));
	r.name[0] = 'q';
	r.name[1] = 'z';
	r.name[2] = '9';
	EQ(call(NR_ioctl, s, 0x8913, &r), -ENODEV);
	EQ(call(NR_ioctl, s, 0x8927, &r), -ENODEV);
}

static void
sec_statfs(void)
{
	unsigned char buf[160];
#ifdef __x86_64__
	const int size = 120;
#else
	const int size = 84;
#endif
	int i;

	memset(buf, 0xa5, sizeof(buf));
#ifdef __x86_64__
	EQ(call(NR_statfs, "/", buf), 0);
#else
	EQ(call(NR_statfs, "/", size, buf), 0);
#endif
	for (i = size; i < (int)sizeof(buf); i++) {
		if (!EQ(buf[i], 0xa5))
			break;
	}
#ifndef __x86_64__
	EQ(call(NR_statfs, "/", size + 4, buf), -EINVAL);
#endif
}

struct termios {
	unsigned int iflag, oflag, cflag, lflag;
	unsigned char line, cc[19];
};

static void
sec_termios(void)
{
	struct termios t;
	long fd;

	fd = call(NR_open, "/dev/ptmx", 2 /* O_RDWR */ | 0400);
	CHECK(fd >= 0);
	memset(&t, 0x5a, sizeof(t));
	EQ(call(NR_ioctl, fd, 0x5401 /* TCGETS */, &t), 0);
	/* A character that is switched off is 0. */
	EQ(t.cc[11], 0);	/* VEOL */
	EQ(t.cc[16], 0);	/* VEOL2 */
	t.cc[0] = 0;		/* VINTR */
	t.cflag = (t.cflag & ~010017U) | 010007;	/* B921600 */
	EQ(call(NR_ioctl, fd, 0x5402 /* TCSETS */, &t), 0);
	memset(&t, 0x5a, sizeof(t));
	EQ(call(NR_ioctl, fd, 0x5401, &t), 0);
	EQ(t.cc[0], 0);
	EQ(t.cflag & 010017, 010007);
}

static void
sec_badflags(void)
{
	const long at = -100;	/* AT_FDCWD */
	const long bad = 0x40000000;
	int p[2];

	EQ(call(NR_pipe2, p, bad), -EINVAL);
	EQ(call(NR_pipe2, p, 02000000 | 04000), 0);
	EQ(call(NR_unlinkat, at, "/h_abi.none", bad), -EINVAL);
	EQ(call(NR_linkat, at, "/h_abi.none", at, "/h_abi.other", bad),
	    -EINVAL);
	EQ(call(NR_utimensat, at, "/h_abi.none", 0, bad), -EINVAL);
#ifdef __x86_64__
	EQ(call(NR_faccessat2, at, "/", 0, bad), -EINVAL);
	EQ(call(NR_faccessat2, at, "/", 0, 0x200 /* AT_EACCESS */), 0);
#endif
}

static void
sec_rlimit(void)
{
	long rl[2];
	int i;

	/* LOCKS, SIGPENDING, MSGQUEUE, NICE, RTPRIO, RTTIME */
	for (i = 10; i <= 15; i++) {
		EQ(call(NR_getrlimit, i, rl), 0);
		EQ(call(NR_setrlimit, i, rl), 0);
	}
}

static void
sec_epoll(void)
{
	struct {
		unsigned int events;
		unsigned long long data;
	} __attribute__((packed)) ev, out;
	int p[2];
	long ep;

	ep = call(NR_epoll_create1, 0);
	if (ep == -38 /* ENOSYS */)
		quit(2);
	EQ(call(NR_pipe2, p, 0), 0);
	memset(&ev, 0, sizeof(ev));
	/* IN and all the other names for what can be done */
	ev.events = 0x001 | 0x040 | 0x080 | 0x100 | 0x200 | 0x400;
	ev.data = 7;
	EQ(call(NR_epoll_ctl, ep, 1 /* ADD */, p[0], &ev), 0);
	EQ(call(NR_write, p[1], "x", 1), 1);
	memset(&out, 0, sizeof(out));
	EQ(call(NR_epoll_wait, ep, &out, 1, 1000), 1);
	EQ(out.events & 1, 1);
}

static const struct {
	const char *name;
	void (*run)(void);
} sections[] = {
	{ "siginfo", sec_siginfo },
	{ "timers", sec_timers },
	{ "wait", sec_wait },
	{ "msgflags", sec_msgflags },
	{ "accept4", sec_accept4 },
	{ "soerror", sec_soerror },
	{ "socktimeo", sec_socktimeo },
	{ "sockbuf", sec_sockbuf },
	{ "multicast", sec_multicast },
	{ "keepalive", sec_keepalive },
	{ "ifflags", sec_ifflags },
	{ "statfs", sec_statfs },
	{ "termios", sec_termios },
	{ "badflags", sec_badflags },
	{ "rlimit", sec_rlimit },
	{ "epoll", sec_epoll },
};

void cmain(int, char **) __asm__("cmain") __attribute__((used, noreturn));

void
cmain(int argc, char **argv)
{
	unsigned int i;

	call(NR_alarm, 20);
	for (i = 0; argc > 1 && i < sizeof(sections) / sizeof(sections[0]);
	    i++) {
		if (streq(argv[1], sections[i].name)) {
			sections[i].run();
			quit(failed);
		}
	}
	say("usage: h_abi section\n");
	quit(64);
}
