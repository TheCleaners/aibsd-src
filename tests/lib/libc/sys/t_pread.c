/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * pread(2), pwrite(2), preadv(2), pwritev(2): the offsets.
 */

#include <sys/param.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/uio.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

#define	OFF_MAX	__type_max(off_t)
#define	OFF_MIN	__type_min(off_t)

static ssize_t
readv1(int fd, void *buf, size_t len, off_t off)
{
	struct iovec iov = { .iov_base = buf, .iov_len = len };

	return preadv(fd, &iov, 1, off);
}

static ssize_t
writev1(int fd, const void *buf, size_t len, off_t off)
{
	struct iovec iov = { .iov_base = __UNCONST(buf), .iov_len = len };

	return pwritev(fd, &iov, 1, off);
}

static const struct {
	const char *name;
	ssize_t (*rd)(int, void *, size_t, off_t);
	ssize_t (*wr)(int, const void *, size_t, off_t);
} calls[] = {
	{ "pread/pwrite", pread, pwrite },
	{ "preadv/pwritev", readv1, writev1 },
};

#define	CHECK_ERRNO(e, call)						      \
	do {								      \
		errno = 0;						      \
		ATF_CHECK_MSG((call) == -1 && errno == (e),		      \
		    "%s: %s: errno %d, expected %d", calls[i].name, #call,    \
		    errno, (e));					      \
	} while (0)

ATF_TC(offsets);
ATF_TC_HEAD(offsets, tc)
{
	atf_tc_set_md_var(tc, "descr", "Offsets that can and cannot be used; "
	    "the offset of the file stays");
}
ATF_TC_BODY(offsets, tc)
{
	static const off_t neg[] = { -1, -4096, OFF_MIN };
	struct stat st;
	char buf[4];
	unsigned i, j;
	int fd;

	for (i = 0; i < __arraycount(calls); i++) {
		RL(fd = open("file", O_RDWR | O_CREAT | O_TRUNC, 0644));
		ATF_REQUIRE_EQ(write(fd, "abcdef", 6), 6);
		ATF_REQUIRE_EQ(lseek(fd, 2, SEEK_SET), 2);

		for (j = 0; j < __arraycount(neg); j++) {
			CHECK_ERRNO(EINVAL, calls[i].rd(fd, buf, 4, neg[j]));
			CHECK_ERRNO(EINVAL, calls[i].wr(fd, "zzzz", 4, neg[j]));
			CHECK_ERRNO(EINVAL, calls[i].rd(fd, buf, 0, neg[j]));
		}
		RL(fstat(fd, &st));
		ATF_CHECK_EQ(st.st_size, 6);

		ATF_CHECK_EQ(calls[i].rd(fd, buf, 4, 0), 4);
		ATF_CHECK_EQ(memcmp(buf, "abcd", 4), 0);
		ATF_CHECK_EQ(calls[i].rd(fd, buf, 4, 4), 2);
		ATF_CHECK_EQ(memcmp(buf, "ef", 2), 0);
		ATF_CHECK_EQ(calls[i].rd(fd, buf, 4, 6), 0);
		ATF_CHECK_EQ(calls[i].rd(fd, buf, 4, OFF_MAX - 4), 0);

		ATF_CHECK_EQ(calls[i].wr(fd, "XY", 2, 1), 2);
		ATF_CHECK_EQ(calls[i].wr(fd, "Z", 1, 9), 1);
		RL(fstat(fd, &st));
		ATF_CHECK_EQ(st.st_size, 10);
		ATF_CHECK_EQ(lseek(fd, 0, SEEK_CUR), 2);
		ATF_CHECK_EQ(read(fd, buf, 2), 2);
		ATF_CHECK_EQ(memcmp(buf, "Yd", 2), 0);
		RL(close(fd));
	}
}

ATF_TC(kinds);
ATF_TC_HEAD(kinds, tc)
{
	atf_tc_set_md_var(tc, "descr", "Files without offsets, directories, "
	    "devices and descriptors for the other direction");
}
ATF_TC_BODY(kinds, tc)
{
	char buf[4];
	unsigned i;
	int fd, p[2], s[2];

	RL(pipe(p));
	RL(socketpair(AF_LOCAL, SOCK_STREAM, 0, s));
	RL(mkfifo("fifo", 0644));
	RL(mkdir("dir", 0755));

	for (i = 0; i < __arraycount(calls); i++) {
		CHECK_ERRNO(ESPIPE, calls[i].rd(p[0], buf, 4, 0));
		CHECK_ERRNO(ESPIPE, calls[i].wr(p[1], buf, 4, 0));
		CHECK_ERRNO(ESPIPE, calls[i].rd(s[0], buf, 4, 0));
		CHECK_ERRNO(ESPIPE, calls[i].wr(s[0], buf, 4, 0));

		RL(fd = open("fifo", O_RDWR | O_NONBLOCK));
		CHECK_ERRNO(ESPIPE, calls[i].rd(fd, buf, 4, 0));
		CHECK_ERRNO(ESPIPE, calls[i].wr(fd, buf, 4, 0));
		RL(close(fd));

		RL(fd = open("dir", O_RDONLY | O_DIRECTORY));
		/* POSIX leaves it to the file system. */
		if (calls[i].rd(fd, buf, 4, 0) == -1)
			ATF_CHECK_EQ(errno, EISDIR);
		RL(close(fd));

		RL(fd = open("/dev/zero", O_RDWR));
		memset(buf, 1, sizeof(buf));
		ATF_CHECK_EQ(calls[i].rd(fd, buf, 4, 100), 4);
		ATF_CHECK_EQ(memcmp(buf, "\0\0\0\0", 4), 0);
		RL(close(fd));

		RL(fd = open("file", O_RDONLY | O_CREAT, 0644));
		CHECK_ERRNO(EBADF, calls[i].wr(fd, buf, 4, 0));
		RL(close(fd));
		RL(fd = open("file", O_WRONLY));
		CHECK_ERRNO(EBADF, calls[i].rd(fd, buf, 4, 0));
		RL(close(fd));
		CHECK_ERRNO(EBADF, calls[i].rd(fd, buf, 4, 0));
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, offsets);
	ATF_TP_ADD_TC(tp, kinds);

	return atf_no_error();
}
