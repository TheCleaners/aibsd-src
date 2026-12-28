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

static char buf[65536];

static int
slurp(const char *name)
{
	int fd, n, got = 0;

	CHECK((fd = open(name, LINUX_O_RDONLY)) != -1);
	while ((n = read(fd, buf + got, sizeof(buf) - 1 - got)) > 0)
		got += n;
	CHECK(n == 0 && got > 0);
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

void __attribute__((__force_align_arg_pointer__))
_start(void)
{

	maps();
	links();
	fds();
	exit(0);
}
