/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * openat2(2): limits on where a path may lead.  Runs in an empty directory
 * with proc on "proc".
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

#define	AT_FDCWD_	(-100)
#define	mkdir_(p)	syscall(LINUX_SYS_mkdirat, AT_FDCWD_, P(p), 0755)
#define	link_(t, p)	syscall(LINUX_SYS_symlinkat, P(t), AT_FDCWD_, P(p))

#define	NO_XDEV		LINUX_RESOLVE_NO_XDEV
#define	NO_MAGIC	LINUX_RESOLVE_NO_MAGICLINKS
#define	NO_LINKS	LINUX_RESOLVE_NO_SYMLINKS
#define	BENEATH		LINUX_RESOLVE_BENEATH
#define	IN_ROOT		LINUX_RESOLVE_IN_ROOT

struct big {
	struct linux_open_how how;
	char more[100];
};

static int
open2(int fd, const char *path, uint64_t flags, uint64_t mode,
    uint64_t resolve)
{
	struct linux_open_how how;

	how.flags = flags;
	how.mode = mode;
	how.resolve = resolve;
	return syscall(LINUX_SYS_openat2, fd, P(path), P(&how), sizeof(how));
}

/* Opens for reading, and closes: 0, or -1 with errno. */
static int
try(int fd, const char *path, uint64_t resolve)
{
	int n;

	n = open2(fd, path, 0, 0, resolve);
	if (n == -1)
		return -1;
	OK(close(n));
	return 0;
}

/* What the file says, or -1. */
static int
says(int fd, const char *path, uint64_t resolve)
{
	char c;
	int n;

	n = open2(fd, path, 0, 0, resolve);
	if (n == -1)
		return -1;
	CHECK(read(n, &c, 1) == 1);
	OK(close(n));
	return c;
}

static void
make(const char *path, char c)
{
	int fd;

	fd = open2(AT_FDCWD_, path, LINUX_O_WRONLY | LINUX_O_CREAT |
	    LINUX_O_EXCL, 0644, 0);
	CHECK(fd != -1);
	CHECK(write(fd, &c, 1) == 1);
	OK(close(fd));
}

static void
arguments(void)
{
	static struct big b;
	int fd;

	b.how.flags = b.how.mode = b.how.resolve = 0;
#define	SIZE(n)	syscall(LINUX_SYS_openat2, AT_FDCWD_, P("f"), P(&b), n)
	FAILS(LINUX_EINVAL, SIZE(0));
	FAILS(LINUX_EINVAL, SIZE(sizeof(b.how) - 1));
	FAILS(LINUX_E2BIG, SIZE(100000));
	fd = SIZE(sizeof(b));
	CHECK(fd != -1);
	OK(close(fd));
	b.more[99] = 1;
	FAILS(LINUX_E2BIG, SIZE(sizeof(b)));
	FAILS(LINUX_EFAULT, syscall(LINUX_SYS_openat2, AT_FDCWD_, P("f"), 1,
	    sizeof(b.how)));

	FAILS(LINUX_EINVAL, open2(AT_FDCWD_, "f", 0x80000000, 0, 0));
	FAILS(LINUX_EINVAL, open2(AT_FDCWD_, "f", 1ULL << 40, 0, 0));
	FAILS(LINUX_EINVAL, open2(AT_FDCWD_, "f", 0, 0644, 0));
	FAILS(LINUX_EINVAL, open2(AT_FDCWD_, "f", LINUX_O_CREAT, 010000, 0));
	FAILS(LINUX_EINVAL, open2(AT_FDCWD_, "f", 0, 0, 0x40));
	FAILS(LINUX_EINVAL, open2(AT_FDCWD_, "f", 0, 0, BENEATH | IN_ROOT));
	FAILS(LINUX_EINVAL, open2(AT_FDCWD_, "f", LINUX_O_PATH |
	    LINUX_O_APPEND, 0, 0));
	FAILS(LINUX_EAGAIN, open2(AT_FDCWD_, "f", LINUX_O_CREAT, 0644,
	    LINUX_RESOLVE_CACHED));
	OK(try(AT_FDCWD_, "f", 0));
	FAILS(LINUX_ENOENT, try(AT_FDCWD_, "none", 0));
}

static void
beneath(int top)
{

	CHECK(says(top, "f", BENEATH) == '1');
	CHECK(says(top, "a/b/f", BENEATH) == '3');
	CHECK(says(top, "a/b/../f", BENEATH) == '2');
	CHECK(says(top, "a/b/../../f", BENEATH) == '1');
	CHECK(says(top, "a/b/./.././../a/../f", BENEATH) == '1');
	CHECK(says(top, "a/up", BENEATH) == '1');
	CHECK(says(top, "adir/f", BENEATH) == '2');
	OK(try(top, ".", BENEATH));
	OK(try(top, "a/..", BENEATH));

	FAILS(LINUX_EXDEV, try(top, "..", BENEATH));
	FAILS(LINUX_EXDEV, try(top, "../f", BENEATH));
	FAILS(LINUX_EXDEV, try(top, "../top/f", BENEATH));
	FAILS(LINUX_EXDEV, try(top, "a/../..", BENEATH));
	FAILS(LINUX_EXDEV, try(top, "a/../../f", BENEATH));
	FAILS(LINUX_EXDEV, try(top, "a/out", BENEATH));
	FAILS(LINUX_EXDEV, try(top, "/", BENEATH));
	FAILS(LINUX_EXDEV, try(top, "/none", BENEATH));
	FAILS(LINUX_EXDEV, try(top, "abs", BENEATH));
	FAILS(LINUX_EXDEV, try(top, "a/absf", BENEATH));
	FAILS(LINUX_EXDEV, try(top, "absdir/x", BENEATH));
	FAILS(LINUX_ENOENT, try(top, "a/none", BENEATH));
	FAILS(LINUX_ENOTDIR, try(top, "f/..", BENEATH));

	/* Nor does it make anything there. */
	FAILS(LINUX_EXDEV, open2(top, "../new", LINUX_O_CREAT |
	    LINUX_O_WRONLY, 0644, BENEATH));
	FAILS(LINUX_EXDEV, open2(top, "a/outnew", LINUX_O_CREAT |
	    LINUX_O_WRONLY, 0644, BENEATH));
	FAILS(LINUX_ENOENT, try(AT_FDCWD_, "new", 0));

	/* Without a directory, it's the current one. */
	CHECK(says(AT_FDCWD_, "top/../f", BENEATH) == '0');
	FAILS(LINUX_EXDEV, try(AT_FDCWD_, "top/../..", BENEATH));
}

static void
inroot(int top)
{

	CHECK(says(top, "f", IN_ROOT) == '1');
	CHECK(says(top, "/f", IN_ROOT) == '1');
	CHECK(says(top, "//a/f", IN_ROOT) == '2');
	CHECK(says(top, "../f", IN_ROOT) == '1');
	CHECK(says(top, "/../../f", IN_ROOT) == '1');
	CHECK(says(top, "a/b/../../../../f", IN_ROOT) == '1');
	CHECK(says(top, "a/out", IN_ROOT) == '1');
	CHECK(says(top, "a/absf", IN_ROOT) == '1');
	CHECK(says(top, "/a/b/../../../a/f", IN_ROOT) == '2');
	FAILS(LINUX_ENOENT, try(top, "/top/f", IN_ROOT));
	OK(try(top, "/", IN_ROOT));
	OK(try(top, "abs", IN_ROOT));

	/* It lasts for one lookup. */
	CHECK(says(top, "../f", 0) == '0');
}

static void
links(int top)
{

	CHECK(says(top, "a/b/f", NO_LINKS) == '3');
	CHECK(says(top, "../f", NO_LINKS) == '0');
	FAILS(LINUX_ELOOP, try(top, "a/up", NO_LINKS));
	FAILS(LINUX_ELOOP, try(top, "adir/f", NO_LINKS));
	FAILS(LINUX_ELOOP, try(top, "abs", NO_LINKS));

	CHECK(says(top, "a/up", NO_MAGIC) == '1');
	OK(try(top, "abs", NO_MAGIC));
	OK(try(AT_FDCWD_, "proc/self/exe", 0));
	OK(try(AT_FDCWD_, "proc/self/maps", NO_MAGIC));
	FAILS(LINUX_ELOOP, try(AT_FDCWD_, "proc/self/exe", NO_MAGIC));
	FAILS(LINUX_ELOOP, try(AT_FDCWD_, "proc/self/cwd/f", NO_MAGIC));
	FAILS(LINUX_ELOOP, try(AT_FDCWD_, "proc/self/exe", NO_LINKS));
	FAILS(LINUX_EXDEV, try(AT_FDCWD_, "proc/self/cwd/f", BENEATH));
	FAILS(LINUX_EXDEV, try(AT_FDCWD_, "proc/self/cwd/f", IN_ROOT));
}

static void
mounts(int top)
{
	int fd;

	CHECK(says(top, "a/b/../../f", NO_XDEV) == '1');
	OK(try(AT_FDCWD_, "proc/self/maps", BENEATH));
	OK(try(AT_FDCWD_, "/", NO_XDEV));
	FAILS(LINUX_EXDEV, try(AT_FDCWD_, "proc", NO_XDEV));
	FAILS(LINUX_EXDEV, try(AT_FDCWD_, "proc/self/maps", NO_XDEV));

	fd = open2(AT_FDCWD_, "proc", LINUX_O_DIRECTORY, 0, 0);
	CHECK(fd != -1);
	OK(try(fd, "self/maps", NO_XDEV));
	OK(try(fd, "self/..", NO_XDEV));
	FAILS(LINUX_EXDEV, try(fd, "..", NO_XDEV));
	FAILS(LINUX_EXDEV, try(fd, "../f", NO_XDEV));
	FAILS(LINUX_EXDEV, try(fd, "..", BENEATH));
	CHECK(says(fd, "../f", 0) == '0');
	OK(close(fd));
}

void __attribute__((__force_align_arg_pointer__))
_start(void)
{
	int top;

	OK(mkdir_("top"));
	OK(mkdir_("top/a"));
	OK(mkdir_("top/a/b"));
	make("f", '0');
	make("top/f", '1');
	make("top/a/f", '2');
	make("top/a/b/f", '3');
	OK(link_("../f", "top/a/up"));
	OK(link_("a", "top/adir"));
	OK(link_("../../f", "top/a/out"));
	OK(link_("../../new", "top/a/outnew"));
	OK(link_("/", "top/abs"));
	OK(link_("/", "top/absdir"));
	OK(link_("/f", "top/a/absf"));

	top = open2(AT_FDCWD_, "top", LINUX_O_DIRECTORY, 0, 0);
	CHECK(top != -1);

	arguments();
	beneath(top);
	inroot(top);
	links(top);
	mounts(top);
	exit(0);
}
