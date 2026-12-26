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

void __attribute__((__force_align_arg_pointer__))
_start(void)
{

	maps();
	links();
	exit(0);
}
