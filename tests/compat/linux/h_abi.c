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
/* spawn(fn, stack top): a thread that runs fn, then ends. */
"	.globl	spawn\n"
"spawn:\n"
"	andq	$-16, %rsi\n"
"	subq	$16, %rsi\n"
"	movq	%rdi, (%rsi)\n"
"	movq	$0x50f00, %rdi\n"	/* a thread of this process */
"	xorl	%edx, %edx\n"
"	xorl	%r10d, %r10d\n"
"	xorl	%r8d, %r8d\n"
"	movl	$56, %eax\n"
"	syscall\n"
"	testq	%rax, %rax\n"
"	jnz	1f\n"
"	popq	%rax\n"
"	addq	$8, %rsp\n"
"	call	*%rax\n"
"	xorl	%edi, %edi\n"
"	movl	$60, %eax\n"
"	syscall\n"
"1:	ret\n"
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
"	.globl	spawn\n"
"spawn:\n"
"	pushl	%ebx\n"
"	pushl	%esi\n"
"	pushl	%edi\n"
"	movl	16(%esp), %eax\n"
"	movl	20(%esp), %ecx\n"
"	andl	$-16, %ecx\n"
"	subl	$16, %ecx\n"
"	movl	%eax, (%ecx)\n"
"	movl	$0x50f00, %ebx\n"
"	xorl	%edx, %edx\n"
"	xorl	%esi, %esi\n"
"	xorl	%edi, %edi\n"
"	movl	$120, %eax\n"
"	int	$0x80\n"
"	testl	%eax, %eax\n"
"	jnz	1f\n"
"	popl	%eax\n"
"	addl	$12, %esp\n"
"	call	*%eax\n"
"	xorl	%ebx, %ebx\n"
"	movl	$1, %eax\n"
"	int	$0x80\n"
"1:	popl	%edi\n"
"	popl	%esi\n"
"	popl	%ebx\n"
"	ret\n"
);
#define	SYS(x64, x32)	(x32)
#endif

long sys6(long, long, long, long, long, long, long);
void restorer(void) __asm__("restorer");
long spawn(void (*)(void), void *);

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
#define	NR_getgid		SYS(104, 200)
#define	NR_getppid		SYS(110, 64)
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
#define	NR_timer_getoverrun	SYS(225, 262)
#define	NR_timer_delete		SYS(226, 263)
#define	NR_gettid		SYS(186, 224)
#define	NR_timerfd_create	SYS(283, 322)
#define	NR_timerfd_settime	SYS(286, 325)
#define	NR_timerfd_gettime	SYS(287, 326)
#define	NR_pipe2		SYS(293, 331)
#define	NR_socketpair		SYS(53, 199)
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
#define	NR_tee			SYS(276, 315)
#define	NR_mknodat		SYS(259, 297)
#define	NR_setsid		SYS(112, 66)
#define	NR_newfstatat		SYS(262, 300)	/* i386: fstatat64 */
#define	NR_openat		SYS(257, 295)
#define	NR_symlinkat		SYS(266, 304)
#define	NR_fchownat		SYS(260, 298)
#define	NR_fchmodat2		452
#define	NR_statx		SYS(332, 383)
#define	NR_prctl		SYS(157, 172)
#define	NR_setresuid		SYS(117, 208)	/* i386: setresuid32 */
#define	NR_execve		SYS(59, 11)
#define	NR_ptrace		SYS(101, 26)

#define	EPERM		1
#define	EAGAIN		11
#define	EFAULT		14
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

/*
 * Timer notification, as C libraries and language runtimes use it: a
 * signal to one thread (SIGEV_THREAD_ID), which SIGEV_THREAD is built on.
 */

#define	SIGALRM		14
#define	SIGRT		40

struct sigev {
	long value;
	int signo, notify, tid;
	int pad[12];
};

static volatile struct {
	int tid, go, done;
	long got, code, value, timerid, overrun, more;
} th, gone;

static void
waiter(void)
{
	struct ksiginfo si;

	th.tid = call(NR_gettid);
	while (!th.go)
		msleep(1);
	th.got = sigwait_now(BIT(SIGRT), &si, 5);
	th.code = si.code;
	th.value = si.u.timer.value;
	th.timerid = si.u.timer.tid;
	th.overrun = si.u.timer.overrun;
	th.more = sigwait_now(BIT(SIGRT), &si, 0);
	th.done = 1;
}

static void
quitter(void)
{

	gone.tid = call(NR_gettid);
	while (!gone.go)
		msleep(1);
}

static void
arm(int id, long first, long period)
{
	struct { long isec, insec, sec, nsec; } its;

	its.isec = 0;
	its.insec = period * 1000000;
	its.sec = 0;
	its.nsec = first * 1000000;
	EQ(call(NR_timer_settime, id, 0, &its, 0), 0);
}

static void
sec_sigevent(void)
{
	static char stack[2][16384] __attribute__((aligned(16)));
	static char buf[1024 * 1024];
	const int pid = call(NR_getpid);
	struct ksiginfo si;
	struct sigev sev;
	int i, id, fd;

	block(BIT(SIGRT));
	EQ(call(NR_gettid), pid);
	CHECK(spawn(waiter, stack[0] + sizeof(stack[0])) > 0);
	CHECK(spawn(quitter, stack[1] + sizeof(stack[1])) > 0);
	for (i = 0; i < 5000 && (th.tid == 0 || gone.tid == 0); i++)
		msleep(1);
	CHECK(th.tid != 0 && gone.tid != 0);

	/* What cannot be asked for. */
	memset(&sev, 0, sizeof(sev));
	sev.signo = SIGRT;
	sev.notify = 4;		/* SIGEV_THREAD_ID */
	sev.tid = 1;		/* not ours */
	EQ(call(NR_timer_create, 1, &sev, &id), -EINVAL);
	sev.tid = 0;
	EQ(call(NR_timer_create, 1, &sev, &id), -EINVAL);
	sev.tid = -1;
	EQ(call(NR_timer_create, 1, &sev, &id), -EINVAL);
	sev.notify = 3;
	EQ(call(NR_timer_create, 1, &sev, &id), -EINVAL);
	sev.notify = 0;		/* SIGEV_SIGNAL */
	sev.signo = 0;
	EQ(call(NR_timer_create, 1, &sev, &id), -EINVAL);
	sev.signo = 65;
	EQ(call(NR_timer_create, 1, &sev, &id), -EINVAL);

	/* To one thread, one signal however often the timer expired. */
	sev.signo = SIGRT;
	sev.notify = 4;
	sev.tid = th.tid;
	sev.value = 44;
	id = -1;
	if (EQ(call(NR_timer_create, 1, &sev, &id), 0)) {
		arm(id, 10, 10);
		msleep(1000);
		EQ(sigwait_now(BIT(SIGRT), &si, 0), -EAGAIN);
		th.go = 1;
		for (i = 0; i < 6000 && !th.done; i++)
			msleep(1);
		EQ(th.got, SIGRT);
		EQ(th.code, SI_TIMER);
		EQ(th.value, 44);
		EQ(th.timerid, id);
		CHECK(th.overrun >= 40);
		/*
		 * The thread has ended and the timer runs on: the count
		 * stays that of the signal that was accepted.
		 */
		msleep(50);
		CHECK(call(NR_timer_getoverrun, id) >= 40);
		EQ(th.more, -EAGAIN);
		arm(id, 0, 0);
		EQ(call(NR_timer_delete, id), 0);
	}
	th.go = 1;

	/* A thread that has ended gets nothing, and nobody else does. */
	sev.tid = gone.tid;
	if (EQ(call(NR_timer_create, 1, &sev, &id), 0)) {
		gone.go = 1;
		msleep(50);
		arm(id, 5, 0);
		msleep(50);
		EQ(sigwait_now(BIT(SIGRT), &si, 0), -EAGAIN);
		EQ(call(NR_timer_delete, id), 0);
	}
	gone.go = 1;

	/* The overruns are those of the signal that is taken. */
	sev.notify = 2;		/* SIGEV_THREAD: to the process */
	sev.tid = 0;
	if (EQ(call(NR_timer_create, 7 /* CLOCK_BOOTTIME */, &sev, &id), 0)) {
		arm(id, 50, 50);
		msleep(400);
		EQ(sigwait_now(BIT(SIGRT), &si, 0), SIGRT);
		EQ(si.code, SI_TIMER);
		EQ(si.u.timer.tid, id);
		CHECK(si.u.timer.overrun >= 5);
		EQ(call(NR_timer_getoverrun, id), si.u.timer.overrun);
		EQ(sigwait_now(BIT(SIGRT), &si, 0), -EAGAIN);
		EQ(call(NR_timer_delete, id), 0);
	}

	/* The first realtime signal, which C libraries keep to themselves. */
	block(BIT(32));
	sev.signo = 32;
	sev.notify = 4;
	sev.tid = pid;
	sev.value = 45;
	if (EQ(call(NR_timer_create, 0 /* CLOCK_REALTIME */, &sev, &id), 0)) {
		arm(id, 5, 0);
		EQ(sigwait_now(BIT(32), &si, 5), 32);
		EQ(si.code, SI_TIMER);
		EQ(si.u.timer.value, 45);
		EQ(si.u.timer.overrun, 0);
		EQ(call(NR_timer_delete, id), 0);
	}

	/*
	 * Without a sigevent it is SIGALRM, and the process's CPU time
	 * includes what the kernel does for it.
	 */
	catch(SIGALRM);
	fd = call(NR_open, "/dev/zero", 0);
	CHECK(fd >= 0);
	if (EQ(call(NR_timer_create, 2 /* CLOCK_PROCESS_CPUTIME_ID */, 0,
	    &id), 0)) {
		got.signo = 0;
		arm(id, 100, 0);
		for (i = 0; i < 20000 && got.signo == 0; i++)
			call(NR_read, fd, buf, sizeof(buf));
		EQ(got.signo, SIGALRM);
		EQ(got.code, SI_TIMER);
		EQ(call(NR_timer_delete, id), 0);
	}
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

/* tee(2): copy what one pipe holds into another, without taking it out. */

#define	NONBLOCK_	04000		/* O_NONBLOCK */
#define	SPLICE_NONBLOCK	2

/* A child that does its part after the parent has gone to sleep. */
static long
later(void)
{
	const long pid = call(NR_fork);

	if (pid == 0) {
		call(NR_alarm, 20);
		msleep(100);
	}
	return pid;
}

static void
reap(long pid)
{
	int st = 0;

	EQ(call(NR_wait4, pid, &st, 0, 0), pid);
	EQ(st, 0);
}

static void
sec_tee(void)
{
	static char big[4096], buf[64];
	int a[2], b[2], c[2];
	long fd, pid, n, filled;

	EQ(call(NR_pipe2, a, 0), 0);
	EQ(call(NR_pipe2, b, 0), 0);
	if (call(NR_tee, a[0], b[1], 0, 0) == -38 /* ENOSYS */) {
		EQ(-38, 0);
		return;
	}

	/* The copy is made, and the original stays. */
	EQ(call(NR_write, a[1], "hello\nworld\n", 12), 12);
	EQ(call(NR_tee, a[0], b[1], 6, 0), 6);
	EQ(call(NR_read, b[0], buf, sizeof(buf)), 6);
	CHECK(buf[0] == 'h' && buf[5] == '\n');
	EQ(call(NR_tee, a[0], b[1], 8192, 0), 12);
	EQ(call(NR_read, b[0], buf, sizeof(buf)), 12);
	CHECK(buf[6] == 'w');
	EQ(call(NR_read, a[0], buf, sizeof(buf)), 12);
	CHECK(buf[0] == 'h' && buf[11] == '\n');

	/* Nothing to copy. */
	EQ(call(NR_tee, a[0], b[1], 0, 0), 0);
	EQ(call(NR_tee, a[0], b[1], 10, SPLICE_NONBLOCK), -EAGAIN);

	/* What is refused. */
	EQ(call(NR_tee, a[0], b[1], 10, 0x100), -EINVAL);
	EQ(call(NR_tee, a[1], b[1], 10, 0), -9 /* EBADF */);
	EQ(call(NR_tee, a[0], b[0], 10, 0), -9);
	EQ(call(NR_tee, 999, b[1], 10, 0), -9);
	EQ(call(NR_tee, a[0], 999, 10, 0), -9);
	EQ(call(NR_tee, a[0], a[1], 10, 0), -EINVAL);
	fd = call(NR_openat, -100, "tee_file", 0100 | 2 /* O_CREAT|O_RDWR */,
	    0600);
	CHECK(fd >= 0);
	EQ(call(NR_tee, fd, b[1], 10, 0), -EINVAL);
	EQ(call(NR_tee, a[0], fd, 10, 0), -EINVAL);
	call(NR_close, fd);
	/* Sockets are no pipes, even a pair of them. */
	EQ(call(NR_socketpair, 1 /* AF_UNIX */, 1 /* SOCK_STREAM */, 0, c), 0);
	EQ(call(NR_write, c[1], "pair", 4), 4);
	EQ(call(NR_tee, c[0], b[1], 10, 0), -EINVAL);
	EQ(call(NR_tee, a[0], c[1], 10, 0), -EINVAL);
	call(NR_close, c[0]);
	call(NR_close, c[1]);

	/* It waits for something to copy. */
	pid = later();
	if (pid == 0) {
		call(NR_write, a[1], "late", 4);
		quit(0);
	}
	EQ(call(NR_tee, a[0], b[1], 100, 0), 4);
	reap(pid);
	EQ(call(NR_read, a[0], buf, sizeof(buf)), 4);
	EQ(call(NR_read, b[0], buf, sizeof(buf)), 4);

	/* A full pipe takes nothing... */
	EQ(call(NR_pipe2, c, NONBLOCK_), 0);
	for (filled = 0; (n = call(NR_write, c[1], big, sizeof(big))) > 0;)
		filled += n;
	while (call(NR_write, c[1], big, 1) == 1)	/* to the last byte */
		filled++;
	EQ(call(NR_write, a[1], "x", 1), 1);
	EQ(call(NR_tee, a[0], c[1], 1, SPLICE_NONBLOCK), -EAGAIN);
	EQ(call(NR_tee, a[0], c[1], 1, 0), -EAGAIN);	/* by O_NONBLOCK */
	/* ...until it is read from.  (b is empty and blocking.) */
	for (n = 0; n < filled;) {
		const long r = call(NR_read, c[0], big, sizeof(big));

		if (r <= 0)
			break;
		n += r;
	}
	EQ(n, filled);
	EQ(call(NR_tee, a[0], c[1], 100, 0), 1);
	EQ(call(NR_read, c[0], buf, sizeof(buf)), 1);

	/* It waits for room, too. */
	EQ(call(NR_fcntl, c[1], 4 /* F_SETFL */, 0), 0);
	EQ(call(NR_fcntl, c[1], 4, NONBLOCK_), 0);
	for (filled = 0; (n = call(NR_write, c[1], big, sizeof(big))) > 0;)
		filled += n;
	EQ(call(NR_fcntl, c[1], 4, 0), 0);
	pid = later();
	if (pid == 0) {
		for (n = 0; n < filled;) {
			const long r = call(NR_read, c[0], big, sizeof(big));

			if (r <= 0)
				break;
			n += r;
		}
		quit(0);
	}
	EQ(call(NR_tee, a[0], c[1], 1, 0), 1);
	reap(pid);

	/* A signal ends the wait. */
	EQ(call(NR_read, a[0], buf, sizeof(buf)), 1);
	catch(SIGUSR1);
	pid = later();
	if (pid == 0) {
		const long parent = call(NR_getppid);

		call(NR_kill, parent, SIGUSR1);
		quit(0);
	}
	EQ(call(NR_tee, a[0], b[1], 10, 0), -4 /* EINTR */);
	EQ(got.signo, SIGUSR1);
	reap(pid);

	/* The end of the input. */
	call(NR_write, a[1], "end", 3);
	call(NR_close, a[1]);
	EQ(call(NR_tee, a[0], b[1], 10, 0), 3);
	EQ(call(NR_read, b[0], buf, sizeof(buf)), 3);
	EQ(call(NR_read, a[0], buf, sizeof(buf)), 3);
	EQ(call(NR_tee, a[0], b[1], 10, 0), 0);

	/* Nobody reads the output. */
	EQ(call(NR_pipe2, a, 0), 0);
	EQ(call(NR_write, a[1], "x", 1), 1);
	call(NR_close, b[0]);
	block(1ULL << (SIGPIPE - 1));
	EQ(call(NR_tee, a[0], b[1], 1, 0), -32 /* EPIPE */);
}

/* The *at calls on the file itself: an empty path with AT_EMPTY_PATH. */

#define	AT_CWD		(-100)
#define	AT_NOFOLLOW	0x100
#define	AT_EMPTY	0x1000
#define	O_PATH_		010000000

static struct {
	unsigned int mask, blksize;
	unsigned long long attributes;
	unsigned int nlink, uid, gid;
	unsigned short mode, spare0;
	unsigned long long ino, size, blocks, attributes_mask;
	struct { long long sec; unsigned int nsec; int pad; }
	    atime, btime, ctime, mtime;
	unsigned long long rest[16];
} stx;

static void
statof(long fd)
{

	memset(&stx, 0, sizeof(stx));
	EQ(call(NR_statx, fd, "", AT_EMPTY, 0x7ff, &stx), 0);
}

static void
sec_emptypath(void)
{
	long fd, path, uid = call(NR_getuid), gid = call(NR_getgid);
	/* struct timespec[2] of the program's own width */
	long times[4] = { 1000, 0, 2000, 0 };
	int p[2];

	call(NR_unlinkat, AT_CWD, "ep_file", 0);
	call(NR_unlinkat, AT_CWD, "ep_link", 0);
	call(NR_unlinkat, AT_CWD, "ep_sym", 0);
	fd = call(NR_openat, AT_CWD, "ep_file", 0100 | 2, 0644);
	CHECK(fd >= 0);

	/* Owner.  Only root can give a file away. */
	if (uid == 0)
		uid = 1234, gid = 1235;
	EQ(call(NR_fchownat, fd, "", uid, gid, AT_EMPTY), 0);
	statof(fd);
	EQ(stx.uid, uid);
	EQ(stx.gid, gid);
	EQ(call(NR_fchownat, fd, "", -1, -1, 0), -2 /* ENOENT */);
	EQ(call(NR_fchownat, AT_CWD, "", -1, -1, AT_EMPTY), 0);
	EQ(call(NR_fchownat, 999, "", -1, -1, AT_EMPTY), -9);
	EQ(call(NR_fchownat, AT_CWD, "ep_file", -1, -1, 0x4), -EINVAL);

	/* Mode. */
	EQ(call(NR_fchmodat2, fd, "", 0600, AT_EMPTY), 0);
	statof(fd);
	EQ(stx.mode & 07777, 0600);
	EQ(call(NR_fchmodat2, AT_CWD, "ep_file", 0640, 0), 0);
	statof(fd);
	EQ(stx.mode & 07777, 0640);
	EQ(call(NR_fchmodat2, fd, "", 0600, 0), -2);
	EQ(call(NR_fchmodat2, AT_CWD, "ep_file", 0640, 0x40000000), -EINVAL);
	EQ(call(NR_symlinkat, "ep_file", AT_CWD, "ep_sym"), 0);
	EQ(call(NR_fchmodat2, AT_CWD, "ep_sym", 0600, AT_NOFOLLOW),
	    -95 /* EOPNOTSUPP */);
	statof(fd);
	EQ(stx.mode & 07777, 0640);

	/* Access. */
	EQ(call(NR_faccessat2, fd, "", 0, AT_EMPTY), 0);
	EQ(call(NR_faccessat2, fd, "", 4 /* R_OK */, AT_EMPTY), 0);
	EQ(call(NR_faccessat2, fd, "", 1 /* X_OK */, AT_EMPTY),
	    -13 /* EACCES */);
	EQ(call(NR_faccessat2, AT_CWD, "", 1, AT_EMPTY), 0);
	EQ(call(NR_faccessat2, fd, "", 0, 0), -2);

	/* Times. */
	EQ(call(NR_utimensat, fd, "", times, AT_EMPTY), 0);
	statof(fd);
	EQ(stx.mtime.sec, 2000);
	EQ(call(NR_utimensat, fd, "", times, 0), -2);

	/* A name for the file. */
	EQ(call(NR_linkat, fd, "", AT_CWD, "ep_link", 0), -2);
	EQ(call(NR_linkat, fd, "", AT_CWD, "ep_link", AT_EMPTY), 0);
	statof(fd);
	EQ(stx.nlink, 2);
	EQ(call(NR_linkat, fd, "", AT_CWD, "ep_link", AT_EMPTY),
	    -17 /* EEXIST */);

	/* The same with a descriptor that is only a name for the file. */
	path = call(NR_openat, AT_CWD, "ep_file", O_PATH_);
	CHECK(path >= 0);
	EQ(call(NR_fchownat, path, "", -1, -1, AT_EMPTY), 0);
	EQ(call(NR_fchmodat2, path, "", 0604, AT_EMPTY), 0);
	statof(path);
	EQ(stx.mode & 07777, 0604);
	EQ(call(NR_faccessat2, path, "", 4, AT_EMPTY), 0);
	times[2] = 3000;
	EQ(call(NR_utimensat, path, "", times, AT_EMPTY), 0);
	statof(path);
	EQ(stx.mtime.sec, 3000);

	/* Not every descriptor is of a file in the tree. */
	EQ(call(NR_pipe2, p, 0), 0);
	EQ(call(NR_faccessat2, p[0], "", 0, AT_EMPTY), 0);

	call(NR_unlinkat, AT_CWD, "ep_file", 0);
	call(NR_unlinkat, AT_CWD, "ep_link", 0);
	call(NR_unlinkat, AT_CWD, "ep_sym", 0);
}

/*
 * The devices that Linux numbers by decree, and that programs check:
 * daemon(3) of the GNU C library refuses a /dev/null that is not 1,3.
 */
static void
devnum(const char *path, unsigned int major, unsigned int minor)
{
	/* struct stat, or struct stat64 for i386 */
	static unsigned long long st[32];
	unsigned long long want = major << 8 | minor;

	memset(st, 0, sizeof(st));
	EQ(call(NR_newfstatat, AT_CWD, path, st, 0), 0);
	EQ(st[SYS(5, 4)], want);

	memset(&stx, 0, sizeof(stx));
	EQ(call(NR_statx, AT_CWD, path, 0, 0x7ff, &stx), 0);
	EQ((unsigned int)stx.rest[0], major);
	EQ((unsigned int)(stx.rest[0] >> 32), minor);
}

static void
sec_devnum(void)
{
	long fd, error;
	char buf[4];

	devnum("/dev/null", 1, 3);
	devnum("/dev/zero", 1, 5);
	devnum("/dev/full", 1, 7);
	devnum("/dev/random", 1, 8);
	devnum("/dev/urandom", 1, 9);
	devnum("/dev/tty", 5, 0);
	devnum("/dev/console", 5, 1);
	devnum("/dev/ptmx", 5, 2);

	/* mknod(2) takes the same numbers.  Only root may. */
	call(NR_unlinkat, AT_CWD, "dn_null", 0);
	call(NR_unlinkat, AT_CWD, "dn_zero", 0);
	error = call(NR_mknodat, AT_CWD, "dn_null", 0020600, 1 << 8 | 3);
	if (error == -1 /* EPERM */)
		return;
	EQ(error, 0);
	EQ(call(NR_mknodat, AT_CWD, "dn_zero", 0020600, 1 << 8 | 5), 0);
	devnum("dn_null", 1, 3);
	devnum("dn_zero", 1, 5);

	fd = call(NR_openat, AT_CWD, "dn_null", 2);
	CHECK(fd >= 0);
	EQ(call(NR_write, fd, "full", 4), 4);
	EQ(call(NR_read, fd, buf, 4), 0);
	call(NR_close, fd);

	fd = call(NR_openat, AT_CWD, "dn_zero", 0);
	CHECK(fd >= 0);
	memset(buf, 'x', sizeof(buf));
	EQ(call(NR_read, fd, buf, 4), 4);
	CHECK(buf[0] == 0 && buf[3] == 0);
	call(NR_close, fd);

	call(NR_unlinkat, AT_CWD, "dn_null", 0);
	call(NR_unlinkat, AT_CWD, "dn_zero", 0);
}

/*
 * Which open(2) of a terminal gives a session its controlling terminal:
 * never that of a pseudoterminal's master side.
 */
static int
ptypair(char *name, int slaveflags, int *slave)
{
	int master, n = -1, unlock = 0;
	unsigned int i;

	master = call(NR_openat, AT_CWD, "/dev/ptmx", 2);
	CHECK(master >= 0);
	EQ(call(NR_ioctl, master, 0x40045431 /* TIOCSPTLCK */, &unlock), 0);
	EQ(call(NR_ioctl, master, 0x80045430 /* TIOCGPTN */, &n), 0);
	CHECK(n >= 0 && n < 100);

	for (i = 0; i < 12; i++)
		name[i] = "/dev/pts/\0\0"[i];
	i = 9;
	if (n >= 10)
		name[i++] = '0' + n / 10;
	name[i] = '0' + n % 10;
	*slave = call(NR_openat, AT_CWD, name, slaveflags);
	return master;
}

static void
inchild(void (*fn)(void))
{
	long pid = call(NR_fork);
	int status = -1;

	if (pid == 0) {
		fn();
		quit(failed);
	}
	CHECK(pid > 0);
	EQ(call(NR_wait4, pid, &status, 0, 0), pid);
	EQ(status, 0);
}

static int ctty_slave;

static void
ctty_claim(void)
{

	CHECK(call(NR_setsid) > 0);
	EQ(call(NR_openat, AT_CWD, "/dev/tty", 2), -6 /* ENXIO */);
	EQ(call(NR_ioctl, ctty_slave, 0x540e /* TIOCSCTTY */, 0), 0);
	CHECK(call(NR_openat, AT_CWD, "/dev/tty", 2) >= 0);
}

/* As a terminal multiplexer does it: forkpty(3) from a session leader. */
static void
ctty_server(void)
{
	char name[12];
	int master;

	CHECK(call(NR_setsid) > 0);
	master = ptypair(name, 2 | 0400 /* O_NOCTTY */, &ctty_slave);
	CHECK(ctty_slave >= 0);
	EQ(call(NR_openat, AT_CWD, "/dev/tty", 2), -6);
	inchild(ctty_claim);
	call(NR_close, ctty_slave);
	call(NR_close, master);
}

/* The slave side without O_NOCTTY does become the session's terminal. */
static void
ctty_open(void)
{
	char name[12];
	int master, slave;

	CHECK(call(NR_setsid) > 0);
	master = ptypair(name, 2, &slave);
	CHECK(slave >= 0);
	CHECK(call(NR_openat, AT_CWD, "/dev/tty", 2) >= 0);
	/* Closing the master would hang up our own terminal. */
	(void)master;
}

static void
sec_ctty(void)
{

	inchild(ctty_server);
	inchild(ctty_open);
}

/* The signal a process asks for when its parent is gone. */

#define	PR_SET_PDEATHSIG	1
#define	PR_GET_PDEATHSIG	2

static const char *self;

static int
pdeathsig(void)
{
	int sig = -1;

	EQ(call(NR_prctl, PR_GET_PDEATHSIG, &sig), 0);
	return sig;
}

static void
exec_self(const char *path, const char *section)
{
	const char *av[3] = { path, section, 0 };
	const char *ev[1] = { 0 };

	call(NR_execve, path, av, ev);
	CHECK(!"execve");
}

static void
sec_pdeathsig_kept(void)
{

	EQ(pdeathsig(), SIGUSR1);
}

static void
sec_pdeathsig_cleared(void)
{

	EQ(pdeathsig(), 0);
}

static void
pdeathsig_none(void)
{

	EQ(pdeathsig(), 0);
}

/* For a child, which starts with none. */
static void
pdeathsig_want(void)
{

	EQ(call(NR_prctl, PR_SET_PDEATHSIG, SIGUSR1), 0);
	EQ(pdeathsig(), SIGUSR1);
}

static void
pdeathsig_exec(void)
{

	pdeathsig_want();
	exec_self(self, "pdeathsig-kept");
}

static void
pdeathsig_setid(void)
{

	pdeathsig_want();
	exec_self("./h_abi.setid", "pdeathsig-cleared");
}

static void
pdeathsig_setuid(void)
{

	pdeathsig_want();

	/* Nothing changes: the signal stays. */
	EQ(call(NR_setresuid, -1, -1, -1), 0);
	EQ(pdeathsig(), SIGUSR1);
	EQ(call(NR_setresuid, 29999, 29999, 29999), 0);
	EQ(pdeathsig(), 0);
}

static void
pdeathsig_delivery(void)
{
	struct ksiginfo si;
	int result[2], ready[2];
	long mid, child;
	char c = 0;

	EQ(call(NR_pipe2, result, 0), 0);
	mid = call(NR_fork);
	if (mid == 0) {
		EQ(call(NR_pipe2, ready, 0), 0);
		child = call(NR_fork);
		if (child == 0) {
			const long parent = call(NR_getppid);

			call(NR_alarm, 20);
			block(BIT(SIGUSR1));
			EQ(call(NR_prctl, PR_SET_PDEATHSIG, SIGUSR1), 0);
			EQ(call(NR_write, ready[1], "r", 1), 1);
			EQ(sigwait_now(BIT(SIGUSR1), &si, 5), SIGUSR1);
			EQ(si.code, SI_USER);
			EQ(si.u.rt.pid, parent);
			CHECK(call(NR_getppid) != parent);
			c = failed ? 'n' : 'y';
			call(NR_write, result[1], &c, 1);
			quit(failed);
		}
		EQ(call(NR_read, ready[0], &c, 1), 1);
		quit(failed);
	}
	CHECK(mid > 0);
	call(NR_close, result[1]);
	EQ(call(NR_wait4, mid, 0, 0, 0), mid);
	EQ(call(NR_read, result[0], &c, 1), 1);
	EQ(c, 'y');
	call(NR_close, result[0]);
}

/* The same while somebody else traces the child. */
static void
pdeathsig_traced(void)
{
	struct ksiginfo si;
	int result[2], ready[2], go[2];
	long mid, child = -1;
	int status = -1;
	char c = 0;

	EQ(call(NR_pipe2, result, 0), 0);
	EQ(call(NR_pipe2, ready, 0), 0);
	EQ(call(NR_pipe2, go, 0), 0);
	mid = call(NR_fork);
	if (mid == 0) {
		child = call(NR_fork);
		if (child == 0) {
			int me;

			call(NR_alarm, 20);
			block(BIT(SIGUSR1));
			pdeathsig_want();
			me = call(NR_getpid);
			EQ(call(NR_write, ready[1], &me, sizeof(me)),
			    sizeof(me));
			EQ(sigwait_now(BIT(SIGUSR1), &si, 5), SIGUSR1);
			c = failed ? 'n' : 'y';
			call(NR_write, result[1], &c, 1);
			quit(failed);
		}
		EQ(call(NR_read, go[0], &c, 1), 1);
		quit(failed);
	}
	CHECK(mid > 0);
	{
		int pid = 0;

		EQ(call(NR_read, ready[0], &pid, sizeof(pid)), sizeof(pid));
		child = pid;
	}
	EQ(call(NR_ptrace, 16 /* PTRACE_ATTACH */, child, 0, 0), 0);
	EQ(call(NR_wait4, child, &status, 0, 0), child);
	EQ(status, 0x137f /* stopped by SIGSTOP */);
	EQ(call(NR_ptrace, 7 /* PTRACE_CONT */, child, 0, 0), 0);
	EQ(call(NR_write, go[1], "g", 1), 1);
	EQ(call(NR_wait4, mid, 0, 0, 0), mid);
	call(NR_close, result[1]);
	EQ(call(NR_read, result[0], &c, 1), 1);
	EQ(c, 'y');
	EQ(call(NR_wait4, child, &status, 0, 0), child);
	call(NR_close, result[0]);
	call(NR_close, ready[0]);
	call(NR_close, ready[1]);
	call(NR_close, go[0]);
	call(NR_close, go[1]);
}

static void
sec_pdeathsig(void)
{

	EQ(pdeathsig(), 0);
	EQ(call(NR_prctl, PR_SET_PDEATHSIG, 65), -EINVAL);
	EQ(call(NR_prctl, PR_SET_PDEATHSIG, -1), -EINVAL);
	EQ(call(NR_prctl, PR_SET_PDEATHSIG, SIGUSR1), 0);
	EQ(pdeathsig(), SIGUSR1);
	EQ(call(NR_prctl, PR_GET_PDEATHSIG, 1), -EFAULT);

	/* A child does not inherit it, a new program keeps it. */
	inchild(pdeathsig_none);
	inchild(pdeathsig_exec);

	/* It goes with a change of the effective user. */
	if (call(NR_getuid) == 0) {
		inchild(pdeathsig_setuid);
		inchild(pdeathsig_setid);
		inchild(pdeathsig_traced);
	}

	EQ(call(NR_prctl, PR_SET_PDEATHSIG, 0), 0);
	EQ(pdeathsig(), 0);

	pdeathsig_delivery();
}

/* kill(-1) is success although nobody may be signalled. */

static void
killall_refused(void)
{

	EQ(call(NR_setresuid, 29999, 29999, 29999), 0);
	EQ(call(NR_kill, 1, 0), -EPERM);
	EQ(call(NR_kill, -1, 0), 0);
}

static void
sec_killall(void)
{

	EQ(call(NR_kill, -1, 0), 0);
	if (call(NR_getuid) == 0)
		inchild(killall_refused);
}

static const struct {
	const char *name;
	void (*run)(void);
} sections[] = {
	{ "pdeathsig", sec_pdeathsig },
	{ "pdeathsig-kept", sec_pdeathsig_kept },
	{ "pdeathsig-cleared", sec_pdeathsig_cleared },
	{ "killall", sec_killall },
	{ "siginfo", sec_siginfo },
	{ "timers", sec_timers },
	{ "sigevent", sec_sigevent },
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
	{ "tee", sec_tee },
	{ "emptypath", sec_emptypath },
	{ "devnum", sec_devnum },
	{ "ctty", sec_ctty },
};

void cmain(int, char **) __asm__("cmain") __attribute__((used, noreturn));

void
cmain(int argc, char **argv)
{
	unsigned int i;

	self = argv[0];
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
