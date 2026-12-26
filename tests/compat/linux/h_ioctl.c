/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * An ioctl(2) that nobody knows must fail.  cp(1), for example, asks to
 * clone a file before it copies it, and does no more if that succeeds.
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

#define	ioctl(fd, com, arg)	(int)syscall(LINUX_SYS_ioctl, fd, com, \
				    (register_t)(arg))

#define	FICLONE		0x40049409UL	/* _IOW(0x94, 9, int) */
#define	FS_IOC_FIEMAP	0xc020660bUL	/* _IOWR('f', 11, struct fiemap) */
#define	TCGETS		0x5401UL
#define	T_NONE		0x54feUL
#define	NONE		0x0000fe01UL

static void
requests(int fd)
{
	static unsigned char buf[256];

	FAILS(LINUX_ENOTTY, ioctl(fd, NONE, buf));
	FAILS(LINUX_ENOTTY, ioctl(fd, T_NONE, buf));
	FAILS(LINUX_ENOTTY, ioctl(fd, TCGETS, buf));
	CHECK(ioctl(fd, FS_IOC_FIEMAP, buf) == -1);
}

void
_start(void)
{
	int fd, fd2, p[2];

	CHECK((fd = open("ioctl.1", LINUX_O_RDWR | LINUX_O_CREAT, 0600))
	    != -1);
	CHECK(write(fd, "data", 4) == 4);
	CHECK((fd2 = open("ioctl.2", LINUX_O_RDWR | LINUX_O_CREAT, 0600))
	    != -1);
	OK(syscall(LINUX_SYS_pipe, (register_t)p));

	/* No file system here clones files; Linux has two ways to say so. */
	CHECK(ioctl(fd2, FICLONE, fd) == -1);
	CHECK(errno == LINUX_EOPNOTSUPP || errno == LINUX_ENOTTY);
	requests(fd);
	requests(p[0]);

	OK(close(fd2));
	FAILS(LINUX_EBADF, ioctl(fd2, FICLONE, fd));
	FAILS(LINUX_EBADF, ioctl(fd2, NONE, 0));
	FAILS(LINUX_EBADF, ioctl(fd2, TCGETS, 0));

	OK(unlink("ioctl.1"));
	OK(unlink("ioctl.2"));
	exit(0);
}
