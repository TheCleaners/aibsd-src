/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Copies from file to file in the kernel, reads and writes with flags, and
 * locks of open files.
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

#define	copy_file_range(i, io, o, oo, n, f) \
	syscall(LINUX_SYS_copy_file_range, i, P(io), o, P(oo), n, f)
#define	sendfile(o, i, off, n)	syscall(LINUX_SYS_sendfile, o, i, P(off), n)

struct iov { void *base; size_t len; };
struct lk { short type, whence; off_t start, len; int pid; };

static char buf[300000], buf2[300000];

static bool
same(const char *a, const char *b, size_t n)
{

	while (n-- > 0)
		if (*a++ != *b++)
			return false;
	return true;
}

static off_t
tell(int fd)
{

	return lseek(fd, 0, 1);
}

static void
ranges(int in, int out)
{
	off_t i, o;

	/* With both offsets, neither file's own moves. */
	i = 1000;
	o = 10;
	CHECK(copy_file_range(in, &i, out, &o, 200000, 0) == 200000);
	CHECK(i == 201000 && o == 200010);
	CHECK(tell(in) == 0 && tell(out) == 0);
	CHECK(lseek(out, 10, 0) == 10);
	CHECK(read(out, buf2, 200000) == 200000);
	CHECK(same(buf + 1000, buf2, 200000));

	/* With one, the other's moves. */
	i = (off_t)sizeof(buf) - 5;
	CHECK(lseek(out, 0, 0) == 0);
	CHECK(copy_file_range(in, &i, out, 0, 100, 0) == 5);
	CHECK(i == (off_t)sizeof(buf) && tell(out) == 5 && tell(in) == 0);
	o = 0;
	CHECK(copy_file_range(in, 0, out, &o, 100, 0) == 100);
	CHECK(o == 100 && tell(out) == 5 && tell(in) == 100);

	/* At the end there is nothing to copy. */
	i = sizeof(buf);
	CHECK(copy_file_range(in, &i, out, 0, 100, 0) == 0);

	i = 0;
	o = 50;
	FAILS(LINUX_EINVAL, copy_file_range(in, &i, in, &o, 100, 0));
	FAILS(LINUX_EINVAL, copy_file_range(in, &i, out, &o, 100, 1));
	i = -1;
	FAILS(LINUX_EOVERFLOW, copy_file_range(in, &i, out, &o, 100, 0));
	i = -1000;
	FAILS(LINUX_EINVAL, copy_file_range(in, &i, out, &o, 100, 0));
}

static void
files(int in, int out)
{
	off_t off;
	int p[2];

	CHECK(lseek(in, 0, 0) == 0 && lseek(out, 0, 0) == 0);
	CHECK(sendfile(out, in, 0, sizeof(buf) + 1) == sizeof(buf));
	CHECK(tell(in) == sizeof(buf) && tell(out) == sizeof(buf));
	CHECK(lseek(out, 0, 0) == 0);
	CHECK(read(out, buf2, sizeof(buf)) == sizeof(buf));
	CHECK(same(buf, buf2, sizeof(buf)));

	/* What doesn't fit isn't lost. */
	OK(syscall(LINUX_SYS_pipe2, P(p), LINUX_O_NONBLOCK));
	off = 7;
	long n = sendfile(p[1], in, &off, sizeof(buf) - 7);
	CHECK(n > 0 && n < (long)sizeof(buf) - 7 && off == 7 + n);
	FAILS(LINUX_EAGAIN, sendfile(p[1], in, &off, 100));
	CHECK(off == 7 + n);
	long r = 0, m;
	while (r < n) {
		CHECK((m = read(p[0], buf2 + r, n - r)) > 0);
		r += m;
	}
	CHECK(same(buf + 7, buf2, n));

	FAILS(LINUX_EINVAL, sendfile(out, p[0], 0, 1));
	FAILS(LINUX_EBADF, sendfile(p[0], in, 0, 1));
	FAILS(LINUX_EBADF, sendfile(99, in, 0, 1));
	OK(close(p[0]));
	OK(close(p[1]));
}

static void
flags(int fd)
{
	struct iov iov = { buf2, 4 };

	CHECK(lseek(fd, 100, 0) == 100);
	CHECK(syscall(LINUX_SYS_preadv2, fd, P(&iov), 1, -1, 0, 0) == 4);
	CHECK(tell(fd) == 104 && same(buf + 100, buf2, 4));
	CHECK(syscall(LINUX_SYS_preadv2, fd, P(&iov), 1, 9, 0, 1) == 4);
	CHECK(tell(fd) == 104 && same(buf + 9, buf2, 4));
	CHECK(syscall(LINUX_SYS_pwritev2, fd, P(&iov), 1, 9, 0, 2) == 4);
	CHECK(syscall(LINUX_SYS_pwritev2, fd, P(&iov), 1, 9, 0, 4) == 4);
	FAILS(LINUX_EOPNOTSUPP,
	    syscall(LINUX_SYS_preadv2, fd, P(&iov), 1, 9, 0, 0x4000));
	FAILS(LINUX_EINVAL,
	    syscall(LINUX_SYS_preadv2, fd, P(&iov), 1, -2, 0, 0));
	OK(syscall(LINUX_SYS_sync_file_range, fd, 0, 0, 7));
	OK(syscall(LINUX_SYS_sync_file_range, fd, 5, 100, 2));
	FAILS(LINUX_EINVAL, syscall(LINUX_SYS_sync_file_range, fd, 0, 0, 8));
}

/*
 * Programs find out with stat(2) and statx(2) whether two files are the
 * same one.
 */
static void
devices(int fd)
{
	static const char *const names[] = { "copy.1", ".", "/dev/null" };
	static union { unsigned char b[512]; unsigned long l[64];
	    unsigned i[128]; } st, stx;
	int i;

	for (i = 0; i < 3; i++) {
		OK(syscall(LINUX_SYS_stat64, P(names[i]), P(&st)));
		OK(syscall(LINUX_SYS_statx, -100, P(names[i]), 0, 0x7ff,
		    P(&stx)));
		const unsigned long dev = st.l[0], rdev = st.l[5];
		CHECK(stx.l[4] == st.l[1]);			/* inode */
		CHECK(stx.i[34] == ((dev >> 8) & 0xfff));	/* major */
		CHECK(stx.i[35] == ((dev & 0xff) | ((dev >> 12) & 0xfff00)));
		if (i < 2)
			continue;
		CHECK(stx.i[32] == ((rdev >> 8) & 0xfff));
		CHECK(stx.i[33] == ((rdev & 0xff) |
		    ((rdev >> 12) & 0xfff00)));
	}
	OK(syscall(LINUX_SYS_fstat64, fd, P(&st)));
	OK(syscall(LINUX_SYS_statx, fd, P(""), 0x1000, 0x7ff, P(&stx)));
	CHECK(stx.l[4] == st.l[1]);
}

static void
locks(const char *name, int fd)
{
	struct lk lk = { .type = LINUX_F_WRLCK };
	int fd2;

	CHECK((fd2 = open(name, LINUX_O_RDWR)) != -1);
	OK(fcntl(fd, LINUX_F_OFD_SETLK, P(&lk)));
	FAILS(LINUX_EAGAIN, fcntl(fd2, LINUX_F_OFD_SETLK, P(&lk)));
	OK(fcntl(fd2, LINUX_F_OFD_GETLK, P(&lk)));
	CHECK(lk.type == LINUX_F_WRLCK && lk.pid == -1);
	lk.pid = 1;
	FAILS(LINUX_EINVAL, fcntl(fd, LINUX_F_OFD_SETLK, P(&lk)));
	lk.pid = 0;
	lk.type = LINUX_F_UNLCK;
	OK(fcntl(fd, LINUX_F_OFD_SETLK, P(&lk)));
	lk.type = LINUX_F_WRLCK;
	OK(fcntl(fd2, LINUX_F_OFD_SETLKW, P(&lk)));
	OK(close(fd2));
	FAILS(LINUX_EINVAL, fcntl(fd, 9999, 0));
}

void __attribute__((__force_align_arg_pointer__))
_start(void)
{
	size_t i;
	int in, out, p[2], n;

	for (i = 0; i < sizeof(buf); i++)
		buf[i] = (char)(i * 7 + i / 251);
	CHECK((in = open("copy.1", LINUX_O_RDWR | LINUX_O_CREAT, 0600)) != -1);
	CHECK((out = open("copy.2", LINUX_O_RDWR | LINUX_O_CREAT, 0600))
	    != -1);
	CHECK(write(in, buf, sizeof(buf)) == sizeof(buf));
	CHECK(lseek(in, 0, 0) == 0);

	ranges(in, out);
	files(in, out);
	flags(in);
	devices(in);
	locks("copy.1", in);

	OK(syscall(LINUX_SYS_pipe, P(p)));
	CHECK((n = fcntl(p[0], LINUX_F_GETPIPE_SZ, 0)) > 0);
	CHECK(fcntl(p[1], LINUX_F_GETPIPE_SZ, 0) == n);
	CHECK(fcntl(p[1], LINUX_F_SETPIPE_SZ, 1) > 0);
	FAILS(LINUX_EBADF, fcntl(in, LINUX_F_GETPIPE_SZ, 0));

	OK(unlink("copy.1"));
	OK(unlink("copy.2"));
	exit(0);
}
