/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What Linux programs find in a process file system for them, mounted on
 * "proc".
 * Exits with the line of the first check that fails.
 */

#include <sys/cdefs.h>
#include <sys/null.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>
#include <compat/linux/common/linux_errno.h>
#include <compat/linux/common/linux_fcntl.h>

#define	CHECK(x)	do {						\
	if (!(x))							\
		failed(__LINE__);					\
} while (0)
#define	OK(x)		CHECK((x) == 0)
#define	FAILS(e, x)	CHECK((x) == -1 && errno == (e))
#define	P(x)		((register_t)(x))

static char buf[1 << 20];

/* Says which check failed; the exit status holds only eight bits. */
static void __attribute__((__noreturn__))
failed(int at)
{
	char text[32] = "h_procfs: failed at line 00000\n";

	for (char *p = text + 29; at != 0; at /= 10)
		*p-- = '0' + at % 10;
	write(2, text, strlen(text));
	exit(1);
	__builtin_unreachable();
}

static int
slurp(const char *name)
{
	int fd, n, got = 0;

	CHECK((fd = open(name, LINUX_O_RDONLY)) != -1);
	while ((n = read(fd, buf + got, sizeof(buf) - 1 - got)) > 0)
		got += n;
	CHECK(n == 0 && got > 0 && got < (int)sizeof(buf) - 1);
	OK(close(fd));
	buf[got] = '\0';
	return got;
}

static const char *
hex(const char *s, unsigned long *v)
{
	int d;

	for (*v = 0;; s++) {
		if (*s >= '0' && *s <= '9')
			d = *s - '0';
		else if (*s >= 'a' && *s <= 'f')
			d = *s - 'a' + 10;
		else
			return s;
		*v = *v << 4 | d;
	}
}

static bool
ends(const char *start, const char *end, const char *tail)
{
	size_t n = strlen(tail);

	if ((size_t)(end - start) < n)
		return false;
	for (end -= n; *tail != '\0';)
		if (*end++ != *tail++)
			return false;
	return true;
}

/*
 * The C library finds the size of the stack here, and takes it that the
 * mapping that it is in is one.
 */
static void
maps(void)
{
	const unsigned long sp = (unsigned long)__builtin_frame_address(0);
	unsigned long brk, start, end, last = 0;
	const char *s, *e;
	int stacks = 0, heaps = 0;

	CHECK((brk = syscall(LINUX_SYS_brk, 0)) != 0);
	CHECK(syscall(LINUX_SYS_brk, brk + 65536) == (long)(brk + 65536));
	*(volatile char *)brk = 1;

	slurp("proc/self/maps");
	for (s = buf; *s != '\0'; s = e + 1) {
		for (e = s; *e != '\n'; e++)
			CHECK(*e != '\0');
		const char *p = hex(s, &start);
		CHECK(*p == '-');
		p = hex(p + 1, &end);
		CHECK(p[0] == ' ' && (p[1] == 'r' || p[1] == '-'));
		CHECK((p[4] == 'p' || p[4] == 's') && p[5] == ' ');
		CHECK(start >= last && end > start);
		last = end;
		CHECK((sp >= start && sp < end) == ends(s, e, " [stack]"));
		stacks += ends(s, e, " [stack]");
		if (brk >= start && brk < end) {
			CHECK(end >= brk + 65536);
			CHECK(ends(s, e, " [heap]"));
		}
		heaps += ends(s, e, " [heap]");
	}
	CHECK(stacks == 1 && heaps == 1);
}

static void
links(void)
{
	int n;

	n = syscall(LINUX_SYS_readlink, P("proc/self/exe"), P(buf),
	    sizeof(buf));
	CHECK(n > 0 && ends(buf, buf + n, "/h_procfs"));
}


/* proc/self/fd/N, and what is below it */
static const char *
fdpath(int fd, const char *below)
{
	static char path[64];
	const char *s = "proc/self/fd/";
	char *p = path;

	CHECK(fd >= 0 && fd < 100);
	while (*s != '\0')
		*p++ = *s++;
	if (fd >= 10)
		*p++ = '0' + fd / 10;
	*p++ = '0' + fd % 10;
	while (*below != '\0')
		*p++ = *below++;
	*p = '\0';
	return path;
}

/*
 * A program can run itself again.  The file "again" tells the new image
 * that it is the second one.
 */
static void
runs(const char *name)
{
	static const char *const none[] = { NULL };
	int child, status;

	CHECK((child = syscall(LINUX_SYS_fork)) >= 0);
	if (child == 0) {
		(void)syscall(LINUX_SYS_execve, P(name), P(none), P(none));
		failed(__LINE__);
	}
	CHECK(syscall(LINUX_SYS_wait4, child, P(&status), 0, 0) == child);
	CHECK(status == 23 << 8);
}

static void
again(void)
{
	int fd, exe;

	CHECK((fd = open("again", LINUX_O_CREAT | LINUX_O_RDWR, 0600)) != -1);
	OK(close(fd));
	runs("proc/self/exe");
	/* As programs run a file that they have only a descriptor of. */
	CHECK((exe = open("proc/self/exe", LINUX_O_RDONLY)) != -1);
	runs(fdpath(exe, ""));
	OK(close(exe));
	OK(unlink("again"));
}

static bool
is3(int fd, const char *s)
{
	char b[4];

	return read(fd, b, sizeof(b)) == 3 && b[0] == s[0] && b[1] == s[1] &&
	    b[2] == s[2];
}

/*
 * The links in proc/self/fd lead to the open file itself, by no name.
 */
static void
fds(void)
{
	int fd, fd2, n;

	/* a file without a name: opened again, it starts at its beginning */
	CHECK((fd = open("noname", LINUX_O_CREAT | LINUX_O_RDWR, 0600)) != -1);
	CHECK(write(fd, "abc", 3) == 3);
	OK(unlink("noname"));
	CHECK((fd2 = open(fdpath(fd, ""), LINUX_O_RDONLY)) != -1);
	CHECK(is3(fd2, "abc"));
	OK(close(fd2));
	OK(close(fd));

	/* O_PATH: the file can be opened that way after all */
	CHECK((fd = open("name", LINUX_O_CREAT | LINUX_O_RDWR, 0600)) != -1);
	CHECK(write(fd, "def", 3) == 3);
	OK(close(fd));
	CHECK((fd = open("name", LINUX_O_PATH)) != -1);
	FAILS(LINUX_EBADF, read(fd, buf, 1));
	CHECK((fcntl(fd, LINUX_F_GETFL) & LINUX_O_PATH) != 0);
	CHECK((fd2 = open(fdpath(fd, ""), LINUX_O_RDONLY)) != -1);
	CHECK(is3(fd2, "def"));
	OK(close(fd2));
	/* the link itself is still one, and has the name */
	FAILS(LINUX_ELOOP, open(fdpath(fd, ""),
	    LINUX_O_RDONLY | LINUX_O_NOFOLLOW));
	n = syscall(LINUX_SYS_readlink, P(fdpath(fd, "")), P(buf),
	    sizeof(buf));
	CHECK(n > 0 && ends(buf, buf + n, "/name"));
	OK(close(fd));

	/* through a directory */
	CHECK((fd = open(".", LINUX_O_PATH | LINUX_O_DIRECTORY)) != -1);
	CHECK((fd2 = open(fdpath(fd, "/name"), LINUX_O_RDONLY)) != -1);
	CHECK(is3(fd2, "def"));
	OK(close(fd2));
	OK(close(fd));

	/* a symbolic link that is open is not followed */
	OK(syscall(LINUX_SYS_symlink, P("name"), P("link")));
	CHECK((fd = open("link", LINUX_O_PATH | LINUX_O_NOFOLLOW)) != -1);
	n = syscall(LINUX_SYS_readlinkat, fd, P(""), P(buf), sizeof(buf));
	CHECK(n == 4 && ends(buf, buf + n, "name"));
	FAILS(LINUX_ELOOP, open(fdpath(fd, ""), LINUX_O_RDONLY));
	OK(close(fd));
	FAILS(LINUX_ENOENT, open(fdpath(fd, ""), LINUX_O_RDONLY));
	OK(unlink("link"));
	OK(unlink("name"));
}

/* The value of the line of buf that starts with key, and its end. */
static const char *
line(const char *key)
{
	const size_t n = strlen(key);
	const char *s = buf;

	while (*s != '\0') {
		size_t i;

		for (i = 0; i < n && s[i] == key[i]; i++)
			continue;
		if (i == n) {
			for (s += n; *s == ' ' || *s == '\t'; s++)
				continue;
			return s;
		}
		while (*s != '\0' && *s++ != '\n')
			continue;
	}
	return NULL;
}

static const char *
num(const char *s, long long *v)
{
	bool neg = false;

	while (*s == ' ' || *s == '\t')
		s++;
	if (*s == '-') {
		neg = true;
		s++;
	}
	CHECK(*s >= '0' && *s <= '9');
	for (*v = 0; *s >= '0' && *s <= '9'; s++)
		*v = *v * 10 + *s - '0';
	if (neg)
		*v = -*v;
	return s;
}

/* Up to max numbers from s to the end of its line; returns how many. */
static int
nums(const char *s, long long *v, int max)
{
	int n;

	for (n = 0; n < max; n++) {
		while (*s == ' ' || *s == '\t')
			s++;
		if (*s == '\n' || *s == '\0')
			break;
		s = num(s, &v[n]);
	}
	return n;
}

static long long
value(const char *key)
{
	const char *s = line(key);
	long long v;

	CHECK(s != NULL);
	num(s, &v);
	return v;
}

/* "name" followed by the decimal number n */
static const char *
numbered(const char *name, long long n, const char *tail)
{
	static char path[128];
	char digits[24], *p = path, *d = digits;

	while (*name != '\0')
		*p++ = *name++;
	do {
		*d++ = '0' + n % 10;
	} while ((n /= 10) != 0);
	while (d > digits)
		*p++ = *--d;
	while (*tail != '\0')
		*p++ = *tail++;
	*p = '\0';
	return path;
}

static long long
uptime_ticks(void)
{
	long long s, cs;
	const char *p;

	slurp("proc/uptime");
	p = num(buf, &s);
	CHECK(*p == '.');
	num(p + 1, &cs);
	return s * 100 + cs;
}

#define	NCOL	10

static void
cpustat(void)
{
	long long all[NCOL], one[NCOL], sum[NCOL] = { 0 }, now[2], t;
	int ncpu = 0, i;
	const char *s;

	slurp("proc/cpuinfo");
	for (s = buf; (s = __builtin_strstr(s, "processor")) != NULL; s++)
		ncpu += s == buf || s[-1] == '\n';
	CHECK(ncpu > 0);

	slurp("proc/stat");
	CHECK(line("cpu ") == buf + 4 || line("cpu ") == buf + 5);
	CHECK(nums(line("cpu "), all, NCOL) == NCOL);
	for (i = 0; i < ncpu; i++) {
		s = line(numbered("cpu", i, " "));
		CHECK(s != NULL);
		CHECK(nums(s, one, NCOL) == NCOL);
		for (int c = 0; c < NCOL; c++)
			sum[c] += one[c];
	}
	CHECK(line(numbered("cpu", ncpu, " ")) == NULL);
	/* the counters run while the file is made */
	for (i = 0; i < NCOL; i++) {
		t = all[i] - sum[i];
		CHECK((t < 0 ? -t : t) <= all[i] / 100 + 100);
	}
	CHECK(all[3] > 0);

	CHECK(value("intr ") > 0);
	CHECK(value("ctxt ") > 0);
	CHECK(value("processes ") > 0);
	CHECK(value("procs_running ") >= 1);
	CHECK(value("procs_blocked ") >= 0);
	CHECK(line("softirq ") != NULL);

	t = value("btime ");
	OK(syscall(LINUX_SYS_clock_gettime, 0 /* CLOCK_REALTIME */, P(now)));
	t = now[0] - t - uptime_ticks() / 100;
	CHECK(t >= -2 && t <= 2);
}

static void
meminfo(void)
{
	long long total, v, w;
	const char *s;

	slurp("proc/meminfo");
	/* every line is "Name: value", with or without "kB" */
	for (s = buf; *s != '\0'; s++) {
		while (*s != ':' && *s != '\n' && *s != '\0' && *s != ' ')
			s++;
		CHECK(*s == ':');
		s = num(s + 1, &v);
		CHECK(*s == '\n' || (s[0] == ' ' && s[1] == 'k' &&
		    s[2] == 'B' && s[3] == '\n'));
		while (*s != '\n')
			s++;
	}
	CHECK(line("MemTotal:") < buf + 32);
	CHECK((total = value("MemTotal:")) > 0);
	CHECK((v = value("MemFree:")) > 0 && v <= total);
	CHECK((v = value("MemAvailable:")) > 0 && v <= total);
	CHECK(value("Buffers:") + value("Cached:") + value("MemFree:") <=
	    total);
	CHECK((w = value("SwapTotal:")) >= 0);
	CHECK(value("SwapFree:") <= w);
}

static void
loadavg(void)
{
	long long v, running, total;
	const char *s;

	slurp("proc/loadavg");
	s = buf;
	for (int i = 0; i < 3; i++) {
		s = num(s, &v);
		CHECK(*s == '.');
		s = num(s + 1, &v);
		CHECK(*s++ == ' ');
	}
	s = num(s, &running);
	CHECK(*s == '/');
	s = num(s + 1, &total);
	num(s, &v);
	CHECK(running >= 1 && total >= running && v > 0);
}

#define	BIG	(64L << 20)

/* The fields of a "stat" file, numbered as in proc(5). */
static char state;
static long long
statfields(const char *name, long long *f, int max)
{
	const char *s;
	int n;

	slurp(name);
	num(buf, &f[1]);
	for (s = buf + strlen(buf); *s != ')'; s--)
		CHECK(s > buf);
	CHECK(s[1] == ' ');
	state = s[2];
	for (n = 4, s += 3; n < max && *s == ' '; n++) {
		unsigned long long u = 0;
		bool neg = s[1] == '-';

		for (s += neg ? 2 : 1; *s >= '0' && *s <= '9'; s++)
			u = u * 10 + *s - '0';
		f[n] = neg ? -(long long)u : (long long)u;
	}
	return n - 1;
}

static void
self(void)
{
	static unsigned long blocked = 1UL << (12 - 1);	/* SIGUSR2 */
	static struct { long handler, flags, restorer, mask; } ign = { 1 };
	long long f[64], m[7], v[4], pid, ppid, pagekb, total, vsize, rss;
	long long start, up;
	unsigned long x;
	volatile char *p;
	const char *s;

	pid = syscall(LINUX_SYS_getpid);
	ppid = syscall(LINUX_SYS_getppid);
	OK(syscall(LINUX_SYS_rt_sigaction, 10 /* SIGUSR1 */, P(&ign), 0, 8));
	OK(syscall(LINUX_SYS_rt_sigprocmask, 0 /* SIG_BLOCK */, P(&blocked),
	    0, 8));
	OK(syscall(LINUX_SYS_setpriority, 0, 0, 5));
	x = syscall(LINUX_SYS_mmap, 0, BIG, 3, 0x22 /* PRIVATE|ANON */, -1, 0);
	CHECK((long)x > 0);
	p = (volatile char *)x;
	for (long i = 0; i < BIG; i += 4096)
		p[i] = 1;
	/* use some processor time */
	up = uptime_ticks();
	while (uptime_ticks() < up + 30)
		continue;

	slurp("proc/meminfo");
	total = value("MemTotal:");
	up = uptime_ticks();

	CHECK(statfields("proc/self/stat", f, 64) >= 44);
	CHECK(f[1] == pid);
	CHECK(__builtin_strstr(buf, " (h_procfs) ") != NULL);
	CHECK(state == 'R');
	CHECK(f[4] == ppid);
	CHECK(f[5] == syscall(LINUX_SYS_getpgid, 0));
	CHECK(f[6] == syscall(LINUX_SYS_getsid, 0));
	CHECK(f[14] + f[15] > 0 && f[14] + f[15] < 6000);
	CHECK(f[18] == 25 && f[19] == 5);
	CHECK(f[20] == 1);
	CHECK(f[21] == 0);
	start = f[22];
	CHECK(start > 0 && start <= up + 1 && start > up - 6000);
	vsize = f[23];
	rss = f[24];
	CHECK(vsize >= BIG && vsize < total * 1024);
	CHECK(f[39] >= 0 && f[39] < 4096);
	CHECK(f[41] == 0);

	slurp("proc/self/statm");
	CHECK(nums(buf, m, 7) == 7);
	CHECK(m[1] > 0);
	pagekb = 4;
	CHECK(m[0] * pagekb * 1024 >= vsize - (1 << 20) &&
	    m[0] * pagekb * 1024 <= vsize + (1 << 20));
	CHECK(m[1] * pagekb >= BIG / 1024 && m[1] * pagekb < total / 2);
	CHECK(rss >= m[1] - 256 && rss <= m[1] + 256);
	CHECK(m[2] >= 0 && m[2] <= m[1]);
	CHECK(m[3] > 0 && m[5] > 0);

	slurp("proc/self/status");
	CHECK((s = line("Name:")) != NULL && ends(s, s + 9, "h_procfs\n"));
	CHECK((s = line("State:")) != NULL && *s == 'R');
	CHECK(value("Tgid:") == pid);
	CHECK(value("Pid:") == pid);
	CHECK(value("PPid:") == ppid);
	CHECK(value("TracerPid:") == 0);
	CHECK(nums(line("Uid:"), v, 4) == 4);
	CHECK(v[0] == syscall(LINUX_SYS_getuid));
	CHECK(v[1] == syscall(LINUX_SYS_geteuid));
	CHECK(nums(line("Gid:"), v, 4) == 4);
	CHECK(v[0] == syscall(LINUX_SYS_getgid));
	CHECK(v[1] == syscall(LINUX_SYS_getegid));
	CHECK(value("FDSize:") >= 3);
	CHECK(line("Groups:") != NULL);
	CHECK(value("VmRSS:") >= BIG / 1024 && value("VmRSS:") < total / 2);
	CHECK(value("VmSize:") >= value("VmRSS:"));
	CHECK(value("VmSize:") * 1024 >= vsize - (1 << 20) &&
	    value("VmSize:") * 1024 <= vsize + (1 << 20));
	CHECK(value("VmData:") > 0 && value("VmStk:") > 0 &&
	    value("VmExe:") > 0);
	CHECK(value("Threads:") == 1);
	CHECK((s = line("SigBlk:")) != NULL);
	CHECK(hex(s, &x) == s + 16 && (x & blocked) != 0);
	CHECK((s = line("SigIgn:")) != NULL);
	CHECK(hex(s, &x) == s + 16 && (x & (1UL << 9)) != 0 &&
	    (x & blocked) == 0);
	CHECK((s = line("SigCgt:")) != NULL);
	CHECK(hex(s, &x) == s + 16 && (x & (1UL << 9)) == 0);
	CHECK(value("voluntary_ctxt_switches:") >= 0);
	CHECK(value("nonvoluntary_ctxt_switches:") >= 0);

	OK(syscall(LINUX_SYS_munmap, P((void *)p), BIG));
}

/* What vmstat(8) reads besides stat and meminfo. */
static void
vmstat(void)
{
	long long nfree, memfree;

	slurp("proc/vmstat");
	CHECK(value("pgpgin ") >= 0);
	CHECK(value("pgpgout ") >= 0);
	CHECK(value("pswpin ") >= 0);
	CHECK(value("pswpout ") >= 0);
	CHECK((nfree = value("nr_free_pages ")) > 0);

	/* Pages of 4 kB here; the two files are read a moment apart. */
	slurp("proc/meminfo");
	memfree = value("MemFree:");
	CHECK(nfree * 4 > memfree / 2 && nfree * 4 < memfree * 2);
}

struct linux_dirent64 {
	unsigned long long ino, off;
	unsigned short reclen;
	unsigned char type;
	char name[];
};

/* Whether the directory lists the name. */
static bool
lists(const char *dir, const char *name)
{
	const struct linux_dirent64 *d;
	bool found = false;
	int fd, n;

	CHECK((fd = open(dir, LINUX_O_RDONLY | LINUX_O_DIRECTORY)) != -1);
	while ((n = syscall(LINUX_SYS_getdents64, fd, P(buf),
	    sizeof(buf))) > 0) {
		for (int at = 0; at < n; at += d->reclen) {
			d = (const void *)(buf + at);
			found = found || strcmp(d->name, name) == 0;
		}
	}
	CHECK(n == 0);
	OK(close(fd));
	return found;
}

/* A child that sleeps, and (h_procfs_zombie) then one that has exited. */
static void
others(void)
{
	static long long ts[2] = { 30, 0 }, tick[2] = { 0, 10000000 };
	long long f[64], made, n;
	int child, status;

	slurp("proc/stat");
	made = value("processes ");

	CHECK((child = syscall(LINUX_SYS_fork)) >= 0);
	if (child == 0) {
		syscall(LINUX_SYS_nanosleep, P(ts), 0);
		exit(0);
	}
	slurp("proc/stat");
	CHECK(value("processes ") > made);

	for (n = 0;; n++) {
		CHECK(n < 500);
		statfields(numbered("proc/", child, "/stat"), f, 64);
		if (state == 'S')
			break;
		syscall(LINUX_SYS_nanosleep, P(tick), 0);
	}
	CHECK(f[1] == child && f[4] == syscall(LINUX_SYS_getpid));
	slurp(numbered("proc/", child, "/status"));
	CHECK(*line("State:") == 'S');
	CHECK(value("Pid:") == child);

	OK(syscall(LINUX_SYS_kill, child, 9));
	CHECK(syscall(LINUX_SYS_wait4, child, P(&status), 0, 0) == child);
}

#ifdef ZOMBIE
/* Linux has these files for an exited process, with nothing in them. */
static void
empty(const char *name)
{
	int fd;

	if ((fd = open(name, LINUX_O_RDONLY)) == -1) {
		CHECK(errno == LINUX_EACCES);	/* Linux, but for root */
		return;
	}
	CHECK(read(fd, buf, sizeof(buf)) == 0);
	OK(close(fd));
}

/* Wait for the child to have exited, without waiting for it. */
static void
exited(int child, long long *f)
{
	static long long tick[2] = { 0, 10000000 };

	for (int n = 0;; n++) {
		CHECK(n < 500);
		statfields(numbered("proc/", child, "/stat"), f, 64);
		if (state == 'Z')
			return;
		syscall(LINUX_SYS_nanosleep, P(tick), 0);
	}
}

/*
 * All that is left of an exited process is who it was and how it ended,
 * until its parent waits for it.
 */
static void
zombie(void)
{
	/* How the child ends, and the status that stat and wait4 give. */
	static const struct { int signal, code, status; } end[] = {
		{ 0, 7, 7 << 8 },
		{ 9, 0, 9 },
		{ 10 /* SIGUSR1, 30 here */, 0, 10 },
	};
	static char nr[24];
	long long f[64], v[7];
	int child, fd, status;

	for (int i = 0; i < 3; i++) {
		CHECK((child = syscall(LINUX_SYS_fork)) >= 0);
		if (child == 0) {
			const int self = syscall(LINUX_SYS_getpid);

			if (end[i].signal != 0)
				syscall(LINUX_SYS_kill, self, end[i].signal);
			exit(end[i].code);
		}
		exited(child, f);
		CHECK(f[1] == child && f[4] == syscall(LINUX_SYS_getpid));
		CHECK(f[5] == syscall(LINUX_SYS_getpgid, 0));
		CHECK(f[6] == syscall(LINUX_SYS_getsid, 0));
		CHECK(f[20] == 1 && f[23] == 0 && f[24] == 0);
		CHECK(f[52] == end[i].status);

		const char *s = numbered("", child, "");
		for (int j = 0; (nr[j] = s[j]) != '\0'; j++)
			continue;
		CHECK(lists("proc", nr));

		slurp(numbered("proc/", child, "/status"));
		CHECK(*line("State:") == 'Z');
		CHECK(value("Pid:") == child);
		CHECK(value("PPid:") == syscall(LINUX_SYS_getpid));
		CHECK(value("Threads:") == 1);
		CHECK(line("VmSize:") == NULL && line("VmRSS:") == NULL);

		slurp(numbered("proc/", child, "/statm"));
		CHECK(nums(buf, v, 7) == 7);
		for (int j = 0; j < 7; j++)
			CHECK(v[j] == 0);

		empty(numbered("proc/", child, "/cmdline"));
		empty(numbered("proc/", child, "/maps"));
		slurp(numbered("proc/", child, "/limits"));
		CHECK(line("Max open files") != NULL);
		CHECK(lists(numbered("proc/", child, "/task"), nr));

		/* No files and no directories are left. */
		if ((fd = open(numbered("proc/", child, "/fd"),
		    LINUX_O_RDONLY | LINUX_O_DIRECTORY)) != -1) {
			OK(close(fd));
			CHECK(!lists(numbered("proc/", child, "/fd"), "0"));
		} else
			CHECK(errno == LINUX_EACCES);
		CHECK(open(numbered("proc/", child, "/fd/0"),
		    LINUX_O_RDONLY) == -1);
		CHECK(errno == LINUX_ENOENT || errno == LINUX_EACCES);
		CHECK(syscall(LINUX_SYS_readlink,
		    P(numbered("proc/", child, "/exe")), P(buf),
		    sizeof(buf)) == -1);
		CHECK(errno == LINUX_ENOENT || errno == LINUX_EACCES);

		/* A file that is open goes with the process. */
		CHECK((fd = open(numbered("proc/", child, "/stat"),
		    LINUX_O_RDONLY)) != -1);
		CHECK(syscall(LINUX_SYS_wait4, child, P(&status), 0, 0) ==
		    child);
		CHECK(status == end[i].status);
		FAILS(LINUX_ESRCH, read(fd, buf, sizeof(buf)));
		OK(close(fd));
		FAILS(LINUX_ENOENT, open(numbered("proc/", child, "/stat"),
		    LINUX_O_RDONLY));
		CHECK(!lists("proc", nr));
	}
}

/* Read what there is about a process that may go at any moment. */
static void
glance(const char *pid)
{
	/* not pointers: nothing relocates these programs */
	static const char files[][10] = {
		"/stat", "/status", "/statm", "/cmdline", "/maps", "/limits",
	};
	static char path[64];
	int fd;

	for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
		const char *s;
		char *p = path;

		for (s = "proc/"; *s != '\0'; s++)
			*p++ = *s;
		for (s = pid; *s != '\0'; s++)
			*p++ = *s;
		for (s = files[i]; *s != '\0'; s++)
			*p++ = *s;
		*p = '\0';
		if ((fd = open(path, LINUX_O_RDONLY)) == -1)
			continue;
		while (read(fd, buf, 4096) > 0)
			continue;
		(void)close(fd);
	}
}

/* Processes are waited for while another one reads about them. */
static void
reaping(void)
{
	static char ids[4096];
	const struct linux_dirent64 *d;
	int reader, child, fd, n, status;

	CHECK((reader = syscall(LINUX_SYS_fork)) >= 0);
	if (reader == 0) {
		CHECK((fd = open("proc",
		    LINUX_O_RDONLY | LINUX_O_DIRECTORY)) != -1);
		for (;;) {
			CHECK(lseek(fd, 0, 0) == 0);
			while ((n = syscall(LINUX_SYS_getdents64, fd, P(ids),
			    sizeof(ids))) > 0) {
				for (int at = 0; at < n; at += d->reclen) {
					d = (const void *)(ids + at);
					if (d->name[0] >= '1' &&
					    d->name[0] <= '9')
						glance(d->name);
				}
			}
		}
	}
	for (int i = 0; i < 3000; i++) {
		CHECK((child = syscall(LINUX_SYS_fork)) >= 0);
		if (child == 0)
			exit(0);
		/* Read it ourselves too, and let the reader catch some. */
		if (i % 2 == 0)
			glance(numbered("", child, ""));
		CHECK(syscall(LINUX_SYS_wait4, child, P(&status), 0, 0) ==
		    child);
	}
	OK(syscall(LINUX_SYS_kill, reader, 9));
	CHECK(syscall(LINUX_SYS_wait4, reader, P(&status), 0, 0) == reader);
	CHECK(status == 9);
}

/*
 * An old descriptor never shows the process that got the ID later.  Where
 * IDs go back to the start soon, fork until one comes round again.
 */
static void
reuse(void)
{
	int child, pid, fd, status, highest = 0;
	bool reused = false;

	CHECK((child = syscall(LINUX_SYS_fork)) >= 0);
	if (child == 0)
		exit(0);
	CHECK((fd = open(numbered("proc/", child, "/stat"),
	    LINUX_O_RDONLY)) != -1);
	CHECK(syscall(LINUX_SYS_wait4, child, P(&status), 0, 0) == child);
	FAILS(LINUX_ESRCH, read(fd, buf, sizeof(buf)));
	for (int i = 0; i < 40000 && !reused; i++) {
		CHECK((pid = syscall(LINUX_SYS_fork)) >= 0);
		if (pid == 0)
			exit(0);
		if (pid > highest)
			highest = pid;
		if (pid == child) {
			FAILS(LINUX_ESRCH, read(fd, buf, sizeof(buf)));
			reused = true;
		}
		CHECK(syscall(LINUX_SYS_wait4, pid, P(&status), 0, 0) == pid);
	}
	CHECK(reused || highest > 30000);
	OK(close(fd));
}
#endif

/* Reads it a byte at a time, as a shell's read does. */
static void
byte_by_byte(const char *name, int len)
{
	int fd, got = 0;

	CHECK((fd = open(name, LINUX_O_RDONLY)) != -1);
	while (got < len && read(fd, buf + got, 1) == 1)
		got++;
	buf[got] = '\0';
	CHECK(got == len);
	OK(close(fd));
}

/* A random UUID (version 4) and a newline. */
static void
uuid(const char *s)
{

	for (int i = 0; i < 36; i++) {
		if (i == 8 || i == 13 || i == 18 || i == 23)
			CHECK(s[i] == '-');
		else
			CHECK((s[i] >= '0' && s[i] <= '9') ||
			    (s[i] >= 'a' && s[i] <= 'f'));
	}
	CHECK(s[14] == '4');
	CHECK(s[19] == '8' || s[19] == '9' || s[19] == 'a' || s[19] == 'b');
	CHECK(s[36] == '\n' && s[37] == '\0');
}

static unsigned long
number(const char *name)
{
	unsigned long v = 0;
	const char *s = buf;

	slurp(name);
	CHECK(*s >= '0' && *s <= '9');
	while (*s >= '0' && *s <= '9')
		v = v * 10 + *s++ - '0';
	CHECK(strcmp(s, "\n") == 0);
	return v;
}

/* The file holds the string and a newline. */
static void
holds(const char *name, const char *want)
{
	size_t n = strlen(want);

	CHECK(slurp(name) == (int)n + 1);
	CHECK(__builtin_memcmp(buf, want, n) == 0 && buf[n] == '\n');
}

/* What is asked of /proc/sys/kernel, by systemd's shell setup and others. */
static void
sysfiles(void)
{
	static struct {
		char sysname[65], nodename[65], release[65], version[65],
		    machine[65], domainname[65];
	} u;
	static char id[64];
	unsigned long v;

	OK(syscall(LINUX_SYS_uname, P(&u)));

	CHECK(lists("proc/sys", "kernel"));
	CHECK(lists("proc/sys/kernel", "random"));
	CHECK(lists("proc/sys/kernel", "osrelease"));
	CHECK(lists("proc/sys/kernel/random", "uuid"));
	CHECK(lists("proc/sys/kernel/random", "boot_id"));
	CHECK(lists("proc/sys/kernel/random", ".."));
	FAILS(LINUX_ENOENT, open("proc/sys/kernel/nothing", LINUX_O_RDONLY));
	FAILS(LINUX_ENOENT, open("proc/sys/kernel/random/nothing",
	    LINUX_O_RDONLY));

	holds("proc/sys/kernel/ostype", u.sysname);
	holds("proc/sys/kernel/osrelease", u.release);
	holds("proc/sys/kernel/hostname", u.nodename);
	holds("proc/sys/kernel/domainname", u.domainname);
	CHECK(number("proc/sys/kernel/pid_max") >
	    (unsigned long)syscall(LINUX_SYS_getpid));
	CHECK(number("proc/sys/kernel/threads-max") > 100);
	CHECK(number("proc/sys/kernel/ngroups_max") >= 16);

	/* The last capability is the last that prctl(2) knows. */
	v = number("proc/sys/kernel/cap_last_cap");
	CHECK(syscall(LINUX_SYS___prctl, 23, v, 0, 0, 0) >= 0);
	FAILS(LINUX_EINVAL, syscall(LINUX_SYS___prctl, 23, v + 1, 0, 0, 0));

	/* One id for this boot, a new one at each reading. */
	CHECK(slurp("proc/sys/kernel/random/boot_id") == 37);
	uuid(buf);
	__builtin_memcpy(id, buf, 38);
	slurp("proc/sys/kernel/random/boot_id");
	CHECK(__builtin_memcmp(id, buf, 38) == 0);
	CHECK(slurp("proc/sys/kernel/random/uuid") == 37);
	uuid(buf);
	CHECK(__builtin_memcmp(id, buf, 38) != 0);
	__builtin_memcpy(id, buf, 38);
	slurp("proc/sys/kernel/random/uuid");
	uuid(buf);
	CHECK(__builtin_memcmp(id, buf, 38) != 0);
	byte_by_byte("proc/sys/kernel/random/uuid", 37);
	uuid(buf);

	CHECK(number("proc/sys/kernel/random/entropy_avail") == 256);
	CHECK(number("proc/sys/kernel/random/poolsize") == 256);
}

void __attribute__((__force_align_arg_pointer__))
_start(void)
{
	int fd;

	if ((fd = open("again", LINUX_O_RDONLY)) != -1)
		exit(23);

#ifdef ZOMBIE
	others();
	zombie();
	reuse();
	reaping();
#else
	maps();
	links();
	again();
	fds();
	cpustat();
	meminfo();
	loadavg();
	vmstat();
	self();
	others();
	sysfiles();
#endif
	exit(0);
}
