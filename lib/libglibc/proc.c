/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/* Processes, users, and what the system says about itself. */

#include "glibc.h"

#include <sys/param.h>
#include <sys/auxv.h>
#include <sys/exec_elf.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <sys/sched.h>
#include <sys/sysctl.h>
#include <sys/tls.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <uvm/uvm_extern.h>

#include <lwp.h>
#include <malloc.h>
#include <pthread.h>
#include <pwd.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

extern long __stack_chk_guard[];

char *gl_program_invocation_name, *gl_program_invocation_short_name;
GLIBC_NAME(program_invocation_name);
GLIBC_NAME(program_invocation_short_name);

/* The older names of the same two variables. */
extern char *gl___progname_full __attribute__((__alias__(
    "gl_program_invocation_name")));
extern char *gl___progname __attribute__((__alias__(
    "gl_program_invocation_short_name")));
GLIBC_NAME(__progname_full);
GLIBC_NAME(__progname);

static void __attribute__((__constructor__))
init(void)
{
	struct tls_tcb *tcb = _lwp_getprivate();

	/*
	 * No function of a Linux library has run in this thread yet.  New
	 * threads get the guard of the one that makes them.
	 */
	tcb->tcb_guard = (__uintptr_t)__stack_chk_guard[0];

	gl_program_invocation_name = gl_program_invocation_short_name =
	    __UNCONST(getprogname());
}

/*
 * Between vfork() and what comes after it the child returns from here,
 * which it must not do in the parent's memory.
 */
GLIBC(pid_t, fork, (void))
{

	return E(fork());
}
GLIBC_ALIAS(vfork, fork);

GLIBC(pid_t, waitpid, (pid_t pid, int *st, int flags))
{
	pid_t r;
	int s = 0;

	r = E(waitpid(pid, &s, (flags & 1 ? WNOHANG : 0) |
	    (flags & 2 ? WUNTRACED : 0) | (flags & 8 ? WCONTINUED : 0)));
	if (r > 0 && st != NULL)
		*st = gl_from_status(s);
	return r;
}

GLIBC(pid_t, wait, (int *st))
{

	return gl_waitpid(-1, st, 0);
}

struct lrusage;
extern int gl_getrusage(int, struct lrusage *);

GLIBC(pid_t, wait4, (pid_t pid, int *st, int flags, struct rusage *ru))
{
	struct rusage n;
	pid_t r;
	int s = 0;

	if (ru == NULL)
		return gl_waitpid(pid, st, flags);
	r = E(wait4(pid, &s, (flags & 1 ? WNOHANG : 0) |
	    (flags & 2 ? WUNTRACED : 0) | (flags & 8 ? WCONTINUED : 0), &n));
	if (r > 0) {
		if (st != NULL)
			*st = gl_from_status(s);
		/* The padding after tv_usec is a part of it there. */
		memset(ru, 0, sizeof(*ru));
		ru->ru_utime.tv_sec = n.ru_utime.tv_sec;
		ru->ru_utime.tv_usec = n.ru_utime.tv_usec;
		ru->ru_stime.tv_sec = n.ru_stime.tv_sec;
		ru->ru_stime.tv_usec = n.ru_stime.tv_usec;
		memcpy(&ru->ru_first, &n.ru_first,
		    sizeof(n) - offsetof(struct rusage, ru_first));
	}
	return r;
}

GLIBC(int, system, (const char *cmd))
{
	const int r = E(system(cmd));

	return cmd == NULL || r == -1 ? r : gl_from_status(r);
}

GLIBC(int, execve, (const char *path, char *const *argv, char *const *envp))
{

	return E(execve(path, argv, envp));
}

GLIBC(int, execv, (const char *path, char *const *argv))
{

	return E(execv(path, argv));
}

GLIBC(int, execvp, (const char *path, char *const *argv))
{

	return E(execvp(path, argv));
}

/* The arguments of execl() and its like, on the stack. */
#define	ARGS(argv, ap)							\
	size_t n = 1;							\
	va_list ap;							\
	va_start(ap, arg);						\
	while (va_arg(ap, char *) != NULL)				\
		n++;							\
	va_end(ap);							\
	char **argv = __builtin_alloca((n + 1) * sizeof(*argv));	\
	va_start(ap, arg);						\
	argv[0] = __UNCONST(arg);					\
	for (size_t i = 1; i <= n; i++)					\
		argv[i] = va_arg(ap, char *)

GLIBC(int, execl, (const char *path, const char *arg, ...))
{

	ARGS(argv, ap);
	va_end(ap);
	return E(execv(path, argv));
}

GLIBC(int, execlp, (const char *path, const char *arg, ...))
{

	ARGS(argv, ap);
	va_end(ap);
	return E(execvp(path, argv));
}

GLIBC(int, execle, (const char *path, const char *arg, ...))
{

	ARGS(argv, ap);
	char *const *envp = va_arg(ap, char *const *);
	va_end(ap);
	return E(execve(path, argv, envp));
}

/* The list of actions fits where glibc's is. */
__CTASSERT(sizeof(posix_spawn_file_actions_t) <= 80);

GLIBC(int, posix_spawn_file_actions_init, (posix_spawn_file_actions_t *a))
{

	return gl_from_errno(posix_spawn_file_actions_init(a));
}

GLIBC(int, posix_spawn_file_actions_destroy, (posix_spawn_file_actions_t *a))
{

	return gl_from_errno(posix_spawn_file_actions_destroy(a));
}

GLIBC(int, posix_spawn_file_actions_addopen, (posix_spawn_file_actions_t *a,
    int fd, const char *path, int flags, mode_t m))
{

	return gl_from_errno(posix_spawn_file_actions_addopen(a, fd, path,
	    gl_to_oflags(flags), m));
}

GLIBC(int, posix_spawn_file_actions_addclose, (posix_spawn_file_actions_t *a,
    int fd))
{

	return gl_from_errno(posix_spawn_file_actions_addclose(a, fd));
}

GLIBC(int, posix_spawn_file_actions_adddup2, (posix_spawn_file_actions_t *a,
    int fd, int new))
{

	return gl_from_errno(posix_spawn_file_actions_adddup2(a, fd, new));
}

/* There is no posix_spawnattr_init(), and so no attribute. */
GLIBC(int, posix_spawn, (pid_t *pid, const char *path,
    const posix_spawn_file_actions_t *a, const void *attr,
    char *const *argv, char *const *envp))
{

	if (attr != NULL)
		gl_die("posix_spawn: attributes");
	return gl_from_errno(posix_spawn(pid, path, a, NULL, argv, envp));
}

GLIBC(int, posix_spawnp, (pid_t *pid, const char *path,
    const posix_spawn_file_actions_t *a, const void *attr,
    char *const *argv, char *const *envp))
{

	if (attr != NULL)
		gl_die("posix_spawnp: attributes");
	return gl_from_errno(posix_spawnp(pid, path, a, NULL, argv, envp));
}

GLIBC(pid_t, setsid, (void))
{

	return E(setsid());
}

GLIBC1(pid_t, getsid, pid_t)
GLIBC2(int, setpgid, pid_t, pid_t)
GLIBC1(int, setuid, uid_t)
GLIBC1(int, setgid, gid_t)
GLIBC1(int, seteuid, uid_t)
GLIBC1(int, setegid, gid_t)
GLIBC2(int, getgroups, int, gid_t *)
GLIBC1(int, nice, int)
GLIBC1(int, sched_getscheduler, pid_t)
GLIBC1(int, sched_get_priority_max, int)
GLIBC1(int, sched_get_priority_min, int)
GLIBC2(int, sched_getparam, pid_t, struct sched_param *)
GLIBC2(int, sched_setparam, pid_t, const struct sched_param *)
GLIBC3(int, sched_setscheduler, pid_t, int, const struct sched_param *)

GLIBC(int, getpriority, (int which, id_t who))
{

	return E(getpriority(which, who));
}

GLIBC(int, setpriority, (int which, id_t who, int prio))
{

	return E(setpriority(which, who, prio));
}

/* Limits: other numbers, and all bits set for no limit. */
static const int limits[] = {
	RLIMIT_CPU, RLIMIT_FSIZE, RLIMIT_DATA, RLIMIT_STACK, RLIMIT_CORE,
	RLIMIT_RSS, RLIMIT_NPROC, RLIMIT_NOFILE, RLIMIT_MEMLOCK, RLIMIT_AS,
};
#define	L_NLIMITS	16

struct lrlimit {
	uint64_t	cur, max;
};

GLIBC(int, getrlimit, (int l, struct lrlimit *r))
{
	struct rlimit n;

	if (l < 0 || l >= L_NLIMITS)
		return FAIL(EINVAL);
	if ((size_t)l >= __arraycount(limits)) {
		/* Locks, queues and such: nice(2) and real time have 0. */
		r->cur = r->max = l == 13 || l == 14 ? 0 : UINT64_MAX;
		return 0;
	}
	if (E(getrlimit(limits[l], &n)) == -1)
		return -1;
	r->cur = n.rlim_cur == RLIM_INFINITY ? UINT64_MAX : n.rlim_cur;
	r->max = n.rlim_max == RLIM_INFINITY ? UINT64_MAX : n.rlim_max;
	return 0;
}
GLIBC_ALIAS(getrlimit64, getrlimit);

GLIBC(int, setrlimit, (int l, const struct lrlimit *r))
{
	struct rlimit n;

	if (l < 0 || l >= L_NLIMITS)
		return FAIL(EINVAL);
	if ((size_t)l >= __arraycount(limits)) {
		MISSING("setrlimit: resource %d", l);
		return FAIL(EPERM);
	}
	n.rlim_cur = r->cur > RLIM_INFINITY ? RLIM_INFINITY : r->cur;
	n.rlim_max = r->max > RLIM_INFINITY ? RLIM_INFINITY : r->max;
	return E(setrlimit(limits[l], &n));
}
GLIBC_ALIAS(setrlimit64, setrlimit);

/* Users.  struct group is the same. */
struct lpasswd {
	const char	*name, *passwd;
	uid_t		uid;
	gid_t		gid;
	const char	*gecos, *dir, *shell;
};

static struct lpasswd *
to_passwd(const struct passwd *p, struct lpasswd *l)
{

	if (p == NULL)
		return NULL;
	l->name = p->pw_name;
	l->passwd = p->pw_passwd;
	l->uid = p->pw_uid;
	l->gid = p->pw_gid;
	l->gecos = p->pw_gecos;
	l->dir = p->pw_dir;
	l->shell = p->pw_shell;
	return l;
}

static struct lpasswd pw;

GLIBC(struct lpasswd *, getpwnam, (const char *name))
{

	return to_passwd(E(getpwnam(name)), &pw);
}

GLIBC(struct lpasswd *, getpwuid, (uid_t uid))
{

	return to_passwd(E(getpwuid(uid)), &pw);
}

GLIBC(int, getpwnam_r, (const char *name, struct lpasswd *l, char *buf,
    size_t len, struct lpasswd **res))
{
	struct passwd n, *p;
	const int r = getpwnam_r(name, &n, buf, len, &p);

	*res = to_passwd(r == 0 ? p : NULL, l);
	return gl_from_errno(r);
}

GLIBC(int, getpwuid_r, (uid_t uid, struct lpasswd *l, char *buf, size_t len,
    struct lpasswd **res))
{
	struct passwd n, *p;
	const int r = getpwuid_r(uid, &n, buf, len, &p);

	*res = to_passwd(r == 0 ? p : NULL, l);
	return gl_from_errno(r);
}

GLIBC(int, getlogin_r, (char *buf, size_t len))
{

	return gl_from_errno(getlogin_r(buf, len));
}

/* sysconf(3): the names have other numbers. */
static const struct {
	int	l, n;
} confs[] = {
	{ 0, _SC_ARG_MAX },
	{ 1, _SC_CHILD_MAX },
	{ 2, _SC_CLK_TCK },
	{ 3, _SC_NGROUPS_MAX },
	{ 4, _SC_OPEN_MAX },
	{ 5, _SC_STREAM_MAX },
	{ 6, _SC_TZNAME_MAX },
	{ 7, _SC_JOB_CONTROL },
	{ 8, _SC_SAVED_IDS },
	{ 9, _SC_REALTIME_SIGNALS },
	{ 10, _SC_PRIORITY_SCHEDULING },
	{ 11, _SC_TIMERS },
	{ 15, _SC_FSYNC },
	{ 16, _SC_MAPPED_FILES },
	{ 17, _SC_MEMLOCK },
	{ 18, _SC_MEMLOCK_RANGE },
	{ 19, _SC_MEMORY_PROTECTION },
	{ 21, _SC_SEMAPHORES },
	{ 22, _SC_SHARED_MEMORY_OBJECTS },
	{ 29, _SC_VERSION },
	{ 30, _SC_PAGESIZE },
	{ 43, _SC_LINE_MAX },
	{ 60, _SC_IOV_MAX },
	{ 67, _SC_THREADS },
	{ 68, _SC_THREAD_SAFE_FUNCTIONS },
	{ 69, _SC_GETGR_R_SIZE_MAX },
	{ 70, _SC_GETPW_R_SIZE_MAX },
	{ 71, _SC_LOGIN_NAME_MAX },
	{ 72, _SC_TTY_NAME_MAX },
	{ 73, _SC_THREAD_DESTRUCTOR_ITERATIONS },
	{ 74, _SC_THREAD_KEYS_MAX },
	{ 75, _SC_THREAD_STACK_MIN },
	{ 76, _SC_THREAD_THREADS_MAX },
	{ 77, _SC_THREAD_ATTR_STACKADDR },
	{ 78, _SC_THREAD_ATTR_STACKSIZE },
	{ 83, _SC_NPROCESSORS_CONF },
	{ 84, _SC_NPROCESSORS_ONLN },
	{ 85, _SC_PHYS_PAGES },
	{ 86, _SC_AVPHYS_PAGES },
	{ 87, _SC_ATEXIT_MAX },
	{ 133, _SC_BARRIERS },
	{ 149, _SC_MONOTONIC_CLOCK },
	{ 153, _SC_READER_WRITER_LOCKS },
	{ 154, _SC_SPIN_LOCKS },
	{ 173, _SC_SYMLOOP_MAX },
	{ 180, _SC_HOST_NAME_MAX },
};

GLIBC(long, sysconf, (int l))
{

	for (size_t i = 0; i < __arraycount(confs); i++) {
		if (confs[i].l == l)
			return E(sysconf(confs[i].n));
	}
	/* Sizes of caches: 0 stands for unknown, but for a line's. */
	if (l >= 185 && l <= 199)
		return l == 187 || l == 190 || l == 193 || l == 196 ? 64 : 0;
	MISSING("sysconf: name %d", l);
	return FAIL(EINVAL);
}

GLIBC(int, get_nprocs, (void))
{

	return (int)sysconf(_SC_NPROCESSORS_ONLN);
}

GLIBC(int, get_nprocs_conf, (void))
{

	return (int)sysconf(_SC_NPROCESSORS_CONF);
}

GLIBC(int, __sched_cpucount, (size_t len, const void *set))
{
	const uint8_t *p = set;
	int n = 0;

	for (; len > 0; p++, len--)
		n += __builtin_popcount(*p);
	return n;
}

GLIBC(void *, __sched_cpualloc, (size_t n))
{

	return calloc(howmany(n, 64), 8);
}

GLIBC(void, __sched_cpufree, (void *set))
{

	free(set);
}

GLIBC(int, sched_getcpu, (void))
{

	return E(sched_getcpu());
}

/* The kernel's version that Linux programs see. */
GLIBC(int, uname, (char (*l)[65]))
{
	struct utsname u;
	size_t len = 65;

	if (E(uname(&u)) == -1)
		return -1;
	memset(l, 0, 6 * sizeof(*l));
	strlcpy(l[0], "Linux", 65);
	strlcpy(l[1], u.nodename, 65);
	if (sysctlbyname("emul.linux.kern.osrelease", l[2], &len, NULL, 0)
	    == -1)
		strlcpy(l[2], "6.3.10", 65);
	strlcpy(l[3], "#0", 65);
	strlcpy(l[4], "x86_64", 65);
	strlcpy(l[5], "(none)", 65);
	return 0;
}

GLIBC(const char *, gnu_get_libc_version, (void))
{

	return "2.41";
}

struct lsysinfo {
	long		uptime;
	unsigned long	loads[3];
	unsigned long	totalram, freeram, sharedram, bufferram;
	unsigned long	totalswap, freeswap;
	unsigned short	procs;
	unsigned long	totalhigh, freehigh;
	unsigned int	mem_unit;
};

GLIBC(int, sysinfo, (struct lsysinfo *l))
{
	const int mib[] = { CTL_VM, VM_UVMEXP2 };
	struct uvmexp_sysctl u;
	struct timespec ts;
	size_t len = sizeof(u);
	double avg[3];

	if (E(sysctl(mib, __arraycount(mib), &u, &len, NULL, 0)) == -1)
		return -1;
	memset(l, 0, sizeof(*l));
	(void)clock_gettime(CLOCK_MONOTONIC, &ts);
	l->uptime = ts.tv_sec;
	if (getloadavg(avg, 3) == 3) {
		for (int i = 0; i < 3; i++)
			l->loads[i] = (unsigned long)(avg[i] * 65536);
	}
	l->mem_unit = 1;
	l->totalram = (unsigned long)(u.npages * u.pagesize);
	l->freeram = (unsigned long)(u.free * u.pagesize);
	l->bufferram = (unsigned long)(u.filepages * u.pagesize);
	l->totalswap = (unsigned long)(u.swpages * u.pagesize);
	l->freeswap = (unsigned long)((u.swpages - u.swpginuse) * u.pagesize);
	return 0;
}

GLIBC(unsigned long, getauxval, (unsigned long l))
{

	switch (l) {
	case AT_PHDR:
	case AT_PHENT:
	case AT_PHNUM:
	case AT_PAGESZ:
	case AT_BASE:
	case AT_ENTRY:
		return getauxval(l);
	case 11:
		return getuid();
	case 12:
		return geteuid();
	case 13:
		return getgid();
	case 14:
		return getegid();
	case 17:			/* AT_CLKTCK */
		return (unsigned long)sysconf(_SC_CLK_TCK);
	case 23:			/* AT_SECURE */
		return (unsigned long)issetugid();
	default:
		(void)FAIL(ENOENT);
		return 0;
	}
}

GLIBC(int, iopl, (int level))
{

	return level == 0 ? 0 : FAIL(EPERM);
}

GLIBC(int, prctl, (int op, ...))
{
	unsigned long arg;
	va_list ap;
	char name[PTHREAD_MAX_NAMELEN_NP];

	va_start(ap, op);
	arg = va_arg(ap, unsigned long);
	va_end(ap);
	switch (op) {
	case 15:			/* PR_SET_NAME */
		strlcpy(name, (const char *)arg, 16);
		(void)pthread_setname_np(pthread_self(), "%s", name);
		return 0;
	case 16:			/* PR_GET_NAME */
		if (pthread_getname_np(pthread_self(), name, sizeof(name))
		    != 0)
			name[0] = '\0';
		strlcpy((char *)arg, name, 16);
		return 0;
	default:
		MISSING("prctl: operation %d", op);
		return FAIL(EINVAL);
	}
}

/* Environment, and memory: there is one malloc(3), ours. */
GLIBC3(int, setenv, const char *, const char *, int)
GLIBC1(int, unsetenv, const char *)
GLIBC1(int, putenv, char *)
GLIBC1(void *, malloc, size_t)
GLIBC2(void *, calloc, size_t, size_t)
GLIBC2(void *, realloc, void *, size_t)
GLIBC3(void *, reallocarray, void *, size_t, size_t)

GLIBC(int, posix_memalign, (void **p, size_t align, size_t len))
{

	return gl_from_errno(posix_memalign(p, align, len));
}

GLIBC(void *, memalign, (size_t align, size_t len))
{
	void *p;
	int e;

	align = MAX(align, sizeof(void *));
	if (!powerof2(align)) {
		(void)FAIL(EINVAL);
		return NULL;
	}
	if ((e = posix_memalign(&p, align, len)) != 0) {
		gl_errno = gl_from_errno(e);
		return NULL;
	}
	return p;
}
GLIBC_ALIAS(aligned_alloc, memalign);

GLIBC(void *, valloc, (size_t len))
{

	return gl_memalign((size_t)getpagesize(), len);
}

extern size_t __je_malloc_usable_size(const void *);

GLIBC(size_t, malloc_usable_size, (void *p))
{

	return p == NULL ? 0 : __je_malloc_usable_size(p);
}

GLIBC(int, malloc_trim, (size_t pad))
{

	return 0;
}

GLIBC(int, mallopt, (int param, int v))
{

	return 1;
}

/* The allocator doesn't count these. */
struct lmallinfo {
	int	v[10];
};

GLIBC(struct lmallinfo, mallinfo, (void))
{

	return (struct lmallinfo){ .v = { 0 } };
}

GLIBC(void, vsyslog, (int prio, const char *fmt, va_list ap))
{
	char *mem;

	/* Ours knows %m too, but it is another errno. */
	vsyslog(prio, gl_format(fmt, &mem), ap);
	free(mem);
}

GLIBC(void, syslog, (int prio, const char *fmt, ...))
{
	va_list ap;

	va_start(ap, fmt);
	gl_vsyslog(prio, fmt, ap);
	va_end(ap);
}

GLIBC(void, __syslog_chk, (int prio, int flag, const char *fmt, ...))
{
	va_list ap;

	va_start(ap, fmt);
	gl_vsyslog(prio, fmt, ap);
	va_end(ap);
}

GLIBC(int, getentropy, (void *p, size_t len))
{

	return E(getentropy(p, len));
}

GLIBC(ssize_t, getrandom, (void *p, size_t len, unsigned int flags))
{

	/* GRND_NONBLOCK, GRND_RANDOM and GRND_INSECURE are the same. */
	return E(getrandom(p, len, flags));
}
