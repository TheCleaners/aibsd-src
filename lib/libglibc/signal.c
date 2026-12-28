/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/* Signals: other numbers, sets of 128 bytes, and handlers' arguments. */

#include "glibc.h"

#include <sys/types.h>
#include <sys/wait.h>

#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>

#define	L_NSIG	64		/* the last one; it has no counterpart */

/* From sys/compat/linux. */
extern const int native_to_linux_signo[];
extern const int linux_to_native_signo[];

int
gl_to_signo(int l)
{

	if (l == L_NSIG)
		return 0;
	return l >= 0 && l < L_NSIG ? linux_to_native_signo[l] : -1;
}

int
gl_from_signo(int n)
{

	return n >= 0 && n < NSIG ? native_to_linux_signo[n] : 0;
}

/* wait(2)'s status: only the signal's number is another. */
int
gl_from_status(int st)
{

	if (WIFSTOPPED(st))
		return (st & 0xff) | gl_from_signo(WSTOPSIG(st)) << 8;
	if (WIFSIGNALED(st))
		return (st & ~0x7f) | gl_from_signo(WTERMSIG(st));
	return st;
}

void
gl_to_sigset(const lsigset_t *l, sigset_t *n)
{

	sigemptyset(n);
	for (int i = 1; i < L_NSIG; i++) {
		if ((l->bits[0] & (uint64_t)1 << (i - 1)) != 0 &&
		    linux_to_native_signo[i] != 0)
			sigaddset(n, linux_to_native_signo[i]);
	}
}

static void
from_sigset(const sigset_t *n, lsigset_t *l)
{

	memset(l, 0, sizeof(*l));
	for (int i = 1; i < NSIG; i++) {
		if (native_to_linux_signo[i] != 0 && sigismember(n, i))
			l->bits[0] |= (uint64_t)1 <<
			    (native_to_linux_signo[i] - 1);
	}
}

GLIBC(int, sigemptyset, (lsigset_t *s))
{

	memset(s, 0, sizeof(*s));
	return 0;
}

GLIBC(int, sigfillset, (lsigset_t *s))
{

	memset(s, 0xff, sizeof(*s));
	return 0;
}

GLIBC(int, sigaddset, (lsigset_t *s, int sig))
{

	if (sig < 1 || sig > L_NSIG)
		return FAIL(EINVAL);
	s->bits[0] |= (uint64_t)1 << (sig - 1);
	return 0;
}

GLIBC(int, sigdelset, (lsigset_t *s, int sig))
{

	if (sig < 1 || sig > L_NSIG)
		return FAIL(EINVAL);
	s->bits[0] &= ~((uint64_t)1 << (sig - 1));
	return 0;
}

GLIBC(int, sigismember, (const lsigset_t *s, int sig))
{

	if (sig < 1 || sig > L_NSIG)
		return FAIL(EINVAL);
	return (int)(s->bits[0] >> (sig - 1) & 1);
}

static int
mask(int (*fn)(int, const sigset_t *, sigset_t *), int how,
    const lsigset_t *l, lsigset_t *lo)
{
	static const int hows[] = { SIG_BLOCK, SIG_UNBLOCK, SIG_SETMASK };
	sigset_t n, o;
	int r;

	if (l != NULL) {
		if (how < 0 || how > 2) {
			errno = EINVAL;
			return fn == sigprocmask ? -1 : EINVAL;
		}
		how = hows[how];
		gl_to_sigset(l, &n);
	}
	r = fn(how, l != NULL ? &n : NULL, &o);
	if (r == 0 && lo != NULL)
		from_sigset(&o, lo);
	return r;
}

GLIBC(int, sigprocmask, (int how, const lsigset_t *l, lsigset_t *lo))
{

	return E(mask(sigprocmask, how, l, lo));
}

GLIBC(int, pthread_sigmask, (int how, const lsigset_t *l, lsigset_t *lo))
{

	return gl_from_errno(mask(pthread_sigmask, how, l, lo));
}

GLIBC(int, sigpending, (lsigset_t *l))
{
	sigset_t n;
	int r;

	if ((r = E(sigpending(&n))) == 0)
		from_sigset(&n, l);
	return r;
}

GLIBC(int, sigsuspend, (const lsigset_t *l))
{
	sigset_t n;

	gl_to_sigset(l, &n);
	return E(sigsuspend(&n));
}

GLIBC(int, sigwait, (const lsigset_t *l, int *sig))
{
	sigset_t n;
	int r, s;

	gl_to_sigset(l, &n);
	if ((r = sigwait(&n, &s)) == 0)
		*sig = gl_from_signo(s);
	return gl_from_errno(r);
}

struct lsiginfo {
	int	signo, err, code, pad1;
	union {
		struct {
			pid_t		pid;
			uid_t		uid;
			union {
				int	status;
				void	*value;
			};
			long		utime, stime;
		};
		void		*addr;
		struct {
			long		band;
			int		fd;
		};
		char		pad[112];
	};
};
__CTASSERT(sizeof(struct lsiginfo) == 128);

struct lucontext {
	uint64_t	uc_flags;
	void		*uc_link;
	void		*ss_sp;
	int		ss_flags, pad;
	size_t		ss_size;
	int64_t		gregs[23];
	void		*fpregs;
	uint64_t	spare[8];
	lsigset_t	uc_sigmask;
	char		fpmem[512];
	uint64_t	ssp[4];
};

static void
from_siginfo(const siginfo_t *n, struct lsiginfo *l)
{

	memset(l, 0, sizeof(*l));
	l->signo = gl_from_signo(n->si_signo);
	l->err = gl_from_errno(n->si_errno);
	l->code = n->si_code;
	if (n->si_code <= 0) {
		switch (n->si_code) {
		case SI_ASYNCIO:
			l->code = -4;
			break;
		case SI_MESGQ:
			l->code = -3;
			break;
		case SI_LWP:
			l->code = -6;
			break;
		}
		l->pid = n->si_pid;
		l->uid = n->si_uid;
		l->value = n->si_value.sival_ptr;
		return;
	}
	switch (n->si_signo) {
	case SIGCHLD:
		l->pid = n->si_pid;
		l->uid = n->si_uid;
		/* Not a status as from wait(2), but one half of it. */
		l->status = n->si_code == CLD_EXITED ? n->si_status :
		    gl_from_signo(n->si_status);
		l->utime = (long)n->si_utime;
		l->stime = (long)n->si_stime;
		break;
	case SIGIO:
		l->band = n->si_band;
		l->fd = n->si_fd;
		break;
	default:
		l->addr = n->si_addr;
		break;
	}
}

/* In the order of Linux. */
static const int regs[] = {
	_REG_R8, _REG_R9, _REG_R10, _REG_R11, _REG_R12, _REG_R13, _REG_R14,
	_REG_R15, _REG_RDI, _REG_RSI, _REG_RBP, _REG_RBX, _REG_RDX, _REG_RAX,
	_REG_RCX, _REG_RSP, _REG_RIP, _REG_RFLAGS, -1, _REG_ERR, _REG_TRAPNO,
};

static void
from_ucontext(ucontext_t *n, const siginfo_t *si, struct lucontext *l)
{
	const __greg_t *g = n->uc_mcontext.__gregs;

	memset(l, 0, sizeof(*l));
	l->uc_link = n->uc_link;
	l->ss_sp = n->uc_stack.ss_sp;
	l->ss_size = n->uc_stack.ss_size;
	l->ss_flags = (n->uc_stack.ss_flags & SS_ONSTACK ? 1 : 0) |
	    (n->uc_stack.ss_flags & SS_DISABLE ? 2 : 0);
	for (size_t i = 0; i < __arraycount(regs); i++) {
		if (regs[i] != -1)
			l->gregs[i] = (int64_t)g[regs[i]];
	}
	l->gregs[18] = (int64_t)((g[_REG_CS] & 0xffff) |
	    (g[_REG_SS] & 0xffff) << 48);
	if (si->si_signo == SIGSEGV || si->si_signo == SIGBUS)
		l->gregs[22] = (int64_t)(uintptr_t)si->si_addr;
	/* The same 512 bytes as the CPU stores them. */
	l->fpregs = &n->uc_mcontext.__fpregs;
	from_sigset(&n->uc_sigmask, &l->uc_sigmask);
}

/* What a handler may have changed. */
static void
to_ucontext(const struct lucontext *l, ucontext_t *n)
{
	__greg_t *g = n->uc_mcontext.__gregs;

	for (size_t i = 0; i < __arraycount(regs); i++) {
		if (regs[i] != -1 && regs[i] != _REG_ERR &&
		    regs[i] != _REG_TRAPNO)
			g[regs[i]] = (__greg_t)l->gregs[i];
	}
	gl_to_sigset(&l->uc_sigmask, &n->uc_sigmask);
}

/*
 * Handlers.  handler() is what the kernel calls for one of a library's,
 * and native() what the library is told there was for one of the program's:
 * it may be called, and it may be put back.
 */
typedef void (*handler_t)(int, struct lsiginfo *, void *);
struct lsigaction {
	handler_t	fn;
	lsigset_t	mask;
	int		flags;
	void		(*restorer)(void);
};

static struct {
	handler_t		fn;		/* the library's */
	struct sigaction	native;		/* the program's */
} actions[L_NSIG + 1];
static pthread_mutex_t action_lock = PTHREAD_MUTEX_INITIALIZER;

static _Thread_local struct {
	siginfo_t	*si;
	void		*uc;
} args [[gnu::tls_model("initial-exec")]];

static const struct gl_bits saflags[] = {
	{ 0x00000001, SA_NOCLDSTOP },
	{ 0x00000002, SA_NOCLDWAIT },
	{ 0x08000000, SA_ONSTACK },
	{ 0x10000000, SA_RESTART },
	{ 0x40000000, SA_NODEFER },
	{ 0x80000000, SA_RESETHAND },
};
#define	L_SA_SIGINFO	0x4

static void
handler(int sig, siginfo_t *si, void *uc)
{
	const __typeof(args) o = args;
	const int e = errno, le = gl_errno, l = gl_from_signo(sig);
	struct lsiginfo lsi;
	struct lucontext luc;

	args.si = si;
	args.uc = uc;
	from_siginfo(si, &lsi);
	from_ucontext(uc, si, &luc);
	actions[l].fn(l, &lsi, &luc);
	to_ucontext(&luc, uc);
	args = o;
	gl_errno = le;
	errno = e;
}

static void
native(int l, struct lsiginfo *lsi, void *luc)
{
	const struct sigaction *sa = &actions[l].native;
	const int sig = gl_to_signo(l);

	if (sa->sa_flags & SA_SIGINFO) {
		if (args.si == NULL)
			gl_die("a program's signal handler was called, but "
			    "not from another one");
		sa->sa_sigaction(sig, args.si, args.uc);
	} else
		sa->sa_handler(sig);
}

GLIBC(int, sigaction, (int l, const struct lsigaction *la,
    struct lsigaction *lo))
{
	const int sig = gl_to_signo(l);
	struct sigaction n, o;
	handler_t ofn;
	int r;

	if (sig <= 0)
		return FAIL(EINVAL);
	if (la != NULL) {
		gl_to_sigset(&la->mask, &n.sa_mask);
		n.sa_flags = (int)gl_to_bits(saflags, __arraycount(saflags),
		    (unsigned int)la->flags, NULL);
	}

	pthread_mutex_lock(&action_lock);
	ofn = actions[l].fn;
	if (la == NULL)
		;
	else if (la->fn == (handler_t)(void *)SIG_DFL)
		n.sa_handler = SIG_DFL;
	else if (la->fn == (handler_t)(void *)SIG_IGN)
		n.sa_handler = SIG_IGN;
	else if (la->fn == native)
		n = actions[l].native;
	else {
		n.sa_sigaction = handler;
		n.sa_flags |= SA_SIGINFO;
		actions[l].fn = la->fn;
	}
	r = E(sigaction(sig, la != NULL ? &n : NULL, &o));
	if (r == -1) {
		actions[l].fn = ofn;
	} else {
		const bool ours = (o.sa_flags & SA_SIGINFO) != 0 &&
		    o.sa_sigaction == handler;
		const bool none = (o.sa_flags & SA_SIGINFO) == 0 &&
		    (o.sa_handler == SIG_DFL || o.sa_handler == SIG_IGN);

		if (!ours && !none)
			actions[l].native = o;
		if (lo != NULL) {
			memset(lo, 0, sizeof(*lo));
			lo->fn = ours ? ofn : !none ? native :
			    (handler_t)(void *)o.sa_handler;
			lo->flags = (int)gl_from_bits(saflags,
			    __arraycount(saflags), (unsigned int)o.sa_flags);
			if (!none && (o.sa_flags & SA_SIGINFO))
				lo->flags |= L_SA_SIGINFO;
			/* The kernel has added the signal itself. */
			if (!none && (o.sa_flags & SA_NODEFER) == 0)
				(void)sigdelset(&o.sa_mask, sig);
			from_sigset(&o.sa_mask, &lo->mask);
		}
	}
	pthread_mutex_unlock(&action_lock);
	return r;
}
GLIBC_ALIAS(__sigaction, sigaction);

GLIBC(handler_t, signal, (int l, handler_t fn))
{
	struct lsigaction a = { .fn = fn, .flags = 0x10000000 };
	struct lsigaction o;

	if (gl_sigaction(l, &a, &o) == -1)
		return (handler_t)(void *)SIG_ERR;
	return o.fn;
}

struct lstack {
	void	*ss_sp;
	int	ss_flags;
	size_t	ss_size;
};

GLIBC(int, sigaltstack, (const struct lstack *l, struct lstack *lo))
{
	stack_t n, o;
	int r;

	if (l != NULL) {
		n.ss_sp = l->ss_sp;
		n.ss_size = l->ss_size;
		n.ss_flags = l->ss_flags & 2 ? SS_DISABLE : 0;
	}
	r = E(sigaltstack(l != NULL ? &n : NULL, &o));
	if (r == 0 && lo != NULL) {
		lo->ss_sp = o.ss_sp;
		lo->ss_size = o.ss_size;
		lo->ss_flags = (o.ss_flags & SS_ONSTACK ? 1 : 0) |
		    (o.ss_flags & SS_DISABLE ? 2 : 0);
	}
	return r;
}

#define	SIG(call) do {							\
	const int sig = gl_to_signo(l);					\
	if (sig < 0 || (sig == 0 && l != 0))				\
		return FAIL(EINVAL);					\
	return E(call);							\
} while (0)

GLIBC(int, kill, (pid_t pid, int l))
{

	SIG(kill(pid, sig));
}

GLIBC(int, killpg, (pid_t pg, int l))
{

	SIG(killpg(pg, sig));
}

GLIBC(int, raise, (int l))
{

	SIG(raise(sig));
}

GLIBC(int, pthread_kill, (pthread_t t, int l))
{
	const int sig = gl_to_signo(l);

	if (sig < 0 || (sig == 0 && l != 0))
		return LINUX_EINVAL;
	return gl_from_errno(pthread_kill(t, sig));
}

GLIBC(char *, strsignal, (int l))
{

	return __UNCONST(strsignal(gl_to_signo(l)));
}

GLIBC(int, __libc_current_sigrtmin, (void))
{

	/* The first two are glibc's own. */
	return gl_from_signo(SIGRTMIN + 2);
}

GLIBC(int, __libc_current_sigrtmax, (void))
{

	return gl_from_signo(SIGRTMAX);
}
