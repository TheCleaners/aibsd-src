/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Each test_*() returns NULL, or what was wrong.  All numbers are those of
 * Linux/x86_64.
 */

#include "h_linux.h"

#define	STR1(x)	#x
#define	STR(x)	STR1(x)
#define	CHECK(e) do {							\
	if (!(e))							\
		return "line " STR(__LINE__) ": " #e;			\
} while (0)

L(int, open, (const char *, int, ...));
L(int, close, (int));
L(int, fcntl, (int, int, ...));
L(long, read, (int, void *, u64));
L(long, write, (int, const void *, u64));
L(int, unlink, (const char *));
L(int, mkdir, (const char *, u32));
L(int, rmdir, (const char *));
L(int, stat, (const char *, void *));
L(int, __xstat, (int, const char *, void *));
L(void *, opendir, (const char *));
L(void *, readdir64, (void *));
L(int, closedir, (void *));
L(void *, mmap, (void *, u64, int, int, int, long));
L(int, munmap, (void *, u64));
L(int, madvise, (void *, u64, int));
L(int, strcmp, (const char *, const char *));
L(int, snprintf, (char *, u64, const char *, ...));
L(int, fprintf, (void *, const char *, ...));
L(int, fflush, (void *));
L(int, kill, (int, int));
L(int, getpid, (void));
L(int, raise, (int));
L(int, sigaction, (int, const void *, void *));
L(int, sigprocmask, (int, const void *, void *));
L(int, sigaddset, (void *, int));
L(int, sigismember, (const void *, int));
L(int, pthread_create, (u64 *, const void *, void *(*)(void *), void *));
L(int, pthread_join, (u64, void **));
L(int, pthread_mutex_lock, (void *));
L(int, pthread_mutex_unlock, (void *));
L(int, pthread_mutex_trylock, (void *));
L(int, pthread_cond_wait, (void *, void *));
L(int, pthread_cond_broadcast, (void *));
L(int, pthread_once, (void *, void (*)(void)));
L(int, pthread_key_create, (u32 *, void (*)(void *)));
L(int, pthread_key_delete, (u32));
L(int, pthread_setspecific, (u32, const void *));
L(void *, pthread_getspecific, (u32));
L(void *, dlsym, (void *, const char *));
L(void *, dlopen, (const char *, int));
L(char *, dlerror, (void));
L(int, socket, (int, int, int));
L(int, bind, (int, const void *, u32));
L(int, connect, (int, const void *, u32));
L(int, listen, (int, int));
L(int, accept, (int, void *, u32 *));
L(int, getsockname, (int, void *, u32 *));
L(int, setsockopt, (int, int, int, const void *, u32));
L(long, sysconf, (int));
L(long, syscall, (long, ...));
L(const u16 **, __ctype_b_loc, (void));
L(double, sin, (double));
L(char *, getenv, (const char *));
L(int, setenv, (const char *, const char *, int));
LV(char **, environ);
LV(void *, stdout);

static int ctor_ok;

static void __attribute__((__constructor__))
ctor(int argc, char **argv, char **envp)
{

	ctor_ok = argc > 0 && argv[0] != NULL && argv[argc] == NULL &&
	    envp == l_environ;
}

const char *
test_start(void)
{
	void *(*sym)(void *, const char *) = l_dlsym;

	CHECK(ctor_ok);
	CHECK(l_stdout != NULL);
	CHECK(l_fprintf(l_stdout, "%s\n", "from the library") == 17);
	CHECK(l_fflush(l_stdout) == 0);
	CHECK(l_setenv("H_LINUX", "1", 1) == 0);
	CHECK(l_strcmp(l_getenv("H_LINUX"), "1") == 0);
	CHECK(l_sin(0) == 0);

	/* RTLD_DEFAULT, RTLD_NEXT, and glibc's library by name. */
	CHECK(sym(NULL, "open") == (void *)l_open);
	CHECK(sym((void *)-1, "open") == (void *)l_open);
	CHECK(sym(l_dlopen("libc.so.6", 2), "open") == (void *)l_open);
	CHECK(sym(NULL, "no_such_function") == NULL);
	CHECK(l_dlerror() != NULL);
	/* Something that only we have. */
	CHECK(sym(NULL, "sysctlbyname") == NULL);
	return NULL;
}

struct lstat {
	u64	dev, ino, nlink;
	u32	mode, uid, gid, pad;
	u64	rdev;
	long	size, blksize, blocks, times[6], unused[3];
};

struct ldirent {
	u64	ino;
	long	off;
	u16	reclen;
	u8	type;
	char	name[256];
};

const char *
test_files(void)
{
	struct lstat st;
	struct ldirent *d;
	struct { short type, whence; long start, len; int pid; } fl;
	void *dir;
	char buf[8];
	int fd, n;

	l_errno = 0;
	CHECK(l_open("none", 0) == -1 && l_errno == 2);
	CHECK(l_mkdir("d", 0755) == 0);
	CHECK(l_open("d", 1) == -1 && l_errno == 21);

	/* O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC */
	fd = l_open("d/file", 02 | 0100 | 0200 | 02000000, 0640);
	CHECK(fd >= 0);
	CHECK(l_open("d/file", 02 | 0100 | 0200, 0640) == -1 &&
	    l_errno == 17);
	CHECK(l_rmdir("d") == -1 && l_errno == 39);	/* ENOTEMPTY */
	CHECK(l_fcntl(fd, 1) == 1);
	CHECK(l_fcntl(fd, 4, 04000 | 02000) == 0);
	CHECK((l_fcntl(fd, 3) & 0777777) == (02 | 04000 | 02000));
	CHECK(l_write(fd, "hello", 5) == 5);

	CHECK(l_stat("d/file", &st) == 0);
	CHECK(st.mode == 0100640 && st.size == 5 && st.nlink == 1);
	__builtin_memset(&st, 0, sizeof(st));
	CHECK(l___xstat(1, "d/file", &st) == 0);
	CHECK(st.mode == 0100640 && st.size == 5 && st.nlink == 1);

	fl.type = 1;				/* F_WRLCK */
	fl.whence = 0;
	fl.start = 1;
	fl.len = 2;
	CHECK(l_fcntl(fd, 6, &fl) == 0);	/* F_SETLK */
	CHECK(l_close(fd) == 0);
	CHECK(l_read(fd, buf, 1) == -1 && l_errno == 9);

	CHECK((dir = l_opendir("d")) != NULL);
	n = 0;
	while ((d = l_readdir64(dir)) != NULL) {
		if (l_strcmp(d->name, "file") != 0)
			continue;
		CHECK(d->type == 8 && d->ino == st.ino);
		n++;
	}
	CHECK(n == 1);
	CHECK(l_closedir(dir) == 0);
	CHECK(l_unlink("d/file") == 0);
	CHECK(l_rmdir("d") == 0);
	return NULL;
}

const char *
test_memory(void)
{
	char *p;

	/* MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE */
	p = l_mmap(NULL, 8192, 3, 0x02 | 0x20 | 0x4000, -1, 0);
	CHECK(p != (void *)-1);
	p[0] = p[4096] = 1;
	CHECK(l_madvise(p, 4096, 4) == 0);	/* MADV_DONTNEED */
	CHECK(p[0] == 0 && p[4096] == 1);
	/* MAP_FIXED_NOREPLACE */
	CHECK(l_mmap(p, 4096, 3, 0x02 | 0x20 | 0x100000, -1, 0) ==
	    (void *)-1 && l_errno == 17);
	CHECK(p[4096] == 1);
	CHECK(l_munmap(p, 8192) == 0);
	return NULL;
}

struct lsiginfo {
	int	signo, err, code, pad;
	int	pid, uid;
	int	rest[26];
};

struct lsigaction {
	void	(*fn)(int, struct lsiginfo *, void *);
	u64	mask[16];
	int	flags;
	void	(*restorer)(void);
};

static volatile int got, got_code, got_pid;

static void
handler(int sig, struct lsiginfo *si, void *ctx)
{

	got = sig;
	got_code = si->code;
	got_pid = si->pid;
}

const char *
test_signals(void)
{
	/* SIGBUS, SIGUSR1, SIGUSR2, SIGCHLD, SIGIO */
	static const int sigs[] = { 7, 10, 12, 17, 29 };
	struct lsigaction sa, old;
	static u64 set[16], was[16];

	CHECK(sizeof(struct lsiginfo) == 128);
	CHECK(sizeof(struct lsigaction) == 152);
	__builtin_memset(&sa, 0, sizeof(sa));
	sa.fn = handler;
	sa.flags = 4 | 0x10000000;		/* SA_SIGINFO | SA_RESTART */
	CHECK(l_sigaddset(sa.mask, 15) == 0);
	CHECK(sa.mask[0] == 1UL << 14);
	for (u32 i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++) {
		CHECK(l_sigaction(sigs[i], &sa, NULL) == 0);
		CHECK(l_sigaction(sigs[i], NULL, &old) == 0);
		CHECK(old.fn == handler);
		CHECK((old.flags & ~0x04000000) == sa.flags);
		CHECK(l_sigismember(old.mask, 15) == 1);
		CHECK(l_sigismember(old.mask, 10) == 0);
		got = 0;
		CHECK(l_kill(l_getpid(), sigs[i]) == 0);
		CHECK(got == sigs[i]);
		CHECK(got_code == 0 && got_pid == l_getpid());
	}
	CHECK(l_sigaddset(set, 10) == 0);
	CHECK(l_sigprocmask(0, set, was) == 0);		/* SIG_BLOCK */
	got = 0;
	CHECK(l_raise(10) == 0);
	CHECK(got == 0);
	CHECK(l_sigprocmask(2, was, NULL) == 0);	/* SIG_SETMASK */
	CHECK(got == 10);
	CHECK(l_kill(l_getpid(), 1000) == -1 && l_errno == 22);
	return NULL;
}

/* As glibc's initializers leave them, in its sizes. */
static struct { long v[5]; } mutex, recursive = { { 0, 0, 1 } };
static struct { long v[6]; } cond;
static struct { long before; int once; int after; } once;
static int turn, count, onces;
static __thread int tls = 5;
static u64 guard;

static u64
get_guard(void)
{
	u64 v;

	/* Where the stack protector looks. */
	__asm__("movq %%fs:0x28, %0" : "=r" (v));
	return v;
}

static void
init(void)
{

	onces++;
}

static void *
thread(void *arg)
{
	const int me = (int)(u64)arg;

	l_pthread_once(&once.once, init);
	if (tls != 5 || get_guard() != guard)
		return (void *)1;
	tls = me;
	l_errno = 100 + me;
	for (int i = 0; i < 1000; i++) {
		l_pthread_mutex_lock(&mutex);
		while (turn % 4 != me)
			l_pthread_cond_wait(&cond, &mutex);
		turn++;
		count++;
		l_pthread_cond_broadcast(&cond);
		l_pthread_mutex_unlock(&mutex);
	}
	return (void *)(u64)(tls != me || l_errno != 100 + me ? 2 : 0);
}

const char *
test_threads(void)
{
	u64 t[4];
	void *res;
	u32 key;

	guard = get_guard();
	CHECK(guard != 0);
	once.before = once.after = 0x55;
	for (u64 i = 0; i < 4; i++)
		CHECK(l_pthread_create(&t[i], NULL, thread, (void *)i) == 0);
	for (int i = 0; i < 4; i++) {
		CHECK(l_pthread_join(t[i], &res) == 0);
		CHECK(res == NULL);
	}
	CHECK(count == 4000 && onces == 1 && tls == 5);
	CHECK(once.before == 0x55 && once.after == 0x55);

	CHECK(l_pthread_mutex_lock(&recursive) == 0);
	CHECK(l_pthread_mutex_lock(&recursive) == 0);
	CHECK(l_pthread_mutex_unlock(&recursive) == 0);
	CHECK(l_pthread_mutex_unlock(&recursive) == 0);
	CHECK(l_pthread_mutex_lock(&mutex) == 0);
	CHECK(l_pthread_mutex_trylock(&mutex) == 16);
	CHECK(l_pthread_mutex_unlock(&mutex) == 0);

	CHECK(l_pthread_key_create(&key, NULL) == 0);
	CHECK(l_pthread_setspecific(key, &key) == 0);
	CHECK(l_pthread_getspecific(key) == &key);
	CHECK(l_pthread_key_delete(key) == 0);
	CHECK(l_pthread_setspecific(key, &key) == 22);	/* EINVAL */
	CHECK(l_pthread_key_delete(key) == 22);
	return NULL;
}

const char *
test_net(void)
{
	static struct { u16 family, port; u32 addr, flow[4]; } sa;
	u32 len = sizeof(sa);
	int s, on = 1;

	s = l_socket(2, 1 | 02000000 | 04000, 0);
	CHECK(s >= 0);
	CHECK(l_fcntl(s, 1) == 1 && (l_fcntl(s, 3) & 04000) != 0);
	CHECK(l_setsockopt(s, 1, 2, &on, 4) == 0);	/* SO_REUSEADDR */
	sa.family = 2;
	sa.addr = 0x0100007f;
	CHECK(l_bind(s, &sa, 16) == 0);
	sa.family = 0;
	CHECK(l_getsockname(s, &sa, &len) == 0);
	CHECK(sa.family == 2 && sa.port != 0 && len == 16);
	CHECK(l_close(s) == 0);
	CHECK(l_socket(250, 1, 0) == -1 && l_errno == 97);
	return NULL;
}

const char *
test_unixname(void)
{
	static struct { u16 family; char path[108]; } sa, sb;
	u32 len, pid = (u32)l_getpid();
	int s, c, a;

	/* The name is all bytes, zeros and the end of the field too. */
	sa.family = 1;
	__builtin_memcpy(sa.path, "\0h_linux\0x", 10);
	__builtin_memcpy(sa.path + 10, &pid, 4);
	sa.path[107] = 'z';
	CHECK((s = l_socket(1, 5 | 02000000, 0)) >= 0);	/* SEQPACKET */
	CHECK(l_bind(s, &sa, 110) == 0);
	CHECK(l_listen(s, 1) == 0);
	len = sizeof(sb);
	CHECK(l_getsockname(s, &sb, &len) == 0);
	CHECK(len == 110 && __builtin_memcmp(&sa, &sb, 110) == 0);

	CHECK((c = l_socket(1, 5, 0)) >= 0);
	CHECK(l_bind(c, &sa, 110) == -1 && l_errno == 98);
	CHECK(l_connect(c, &sa, 109) == -1 && l_errno == 111);
	CHECK(l_connect(c, &sa, 110) == 0);
	len = sizeof(sb);
	CHECK((a = l_accept(s, &sb, &len)) >= 0);
	CHECK(len == 2 && sb.family == 1);
	CHECK(l_close(a) == 0 && l_close(c) == 0 && l_close(s) == 0);

	/* Only the family: a zero and five digits. */
	CHECK((s = l_socket(1, 2, 0)) >= 0);
	CHECK(l_bind(s, &sa, 2) == 0);
	len = sizeof(sb);
	CHECK(l_getsockname(s, &sb, &len) == 0);
	CHECK(len == 8 && sb.path[0] == 0 && sb.path[1] != 0);
	CHECK(l_close(s) == 0);
	return NULL;
}

const char *
test_misc(void)
{
	const u16 *tab = *l___ctype_b_loc();
	char buf[64];

	CHECK(l_sysconf(30) == 4096);			/* _SC_PAGESIZE */
	CHECK(l_sysconf(84) >= 1);			/* NPROCESSORS_ONLN */
	CHECK(l_syscall(39) == l_getpid());
	CHECK(l_syscall(202, buf, 129, 1, NULL, NULL, 0) == 0);
	/* isupper, isalpha, isdigit, isspace */
	CHECK((tab['A'] & 0x100) != 0 && (tab['a'] & 0x100) == 0);
	CHECK((tab['z'] & 0x400) != 0 && (tab['0'] & 0x800) != 0);
	CHECK((tab[' '] & 0x2000) != 0 && tab[-1] == 0);
	l_errno = 11;
	CHECK(l_snprintf(buf, sizeof(buf), "%d %m", 1) > 2);
	CHECK(l_strcmp(buf, "1 Resource temporarily unavailable") == 0);
	return NULL;
}
