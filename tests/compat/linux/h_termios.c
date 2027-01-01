/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The terminal calls that C libraries of Linux make: tcgetattr(3) and
 * tcsetattr(3) with speeds as numbers (struct termios2) or codes, and
 * those for the controlling terminal.
 * Exits with the line of the first check that fails, modulo 256.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>
#include <compat/linux/common/linux_errno.h>
#include <compat/linux/common/linux_fcntl.h>

#define	CHECK(x)	do {						\
	if (!(x))							\
		exit(__LINE__ % 256 == 0 ? 255 : __LINE__ % 256);	\
} while (0)
#define	OK(x)		CHECK((x) == 0)
#define	FAILS(e, x)	CHECK((x) == -1 && errno == (e))

#define	ioctl(fd, com, arg)	(int)syscall(LINUX_SYS_ioctl, fd, com, \
				    (register_t)(arg))

/* As Linux has them on x86. */
#define	TCGETS		0x5401UL
#define	TCSETS		0x5402UL
#define	TIOCSCTTY	0x540eUL
#define	TIOCGPGRP	0x540fUL
#define	TIOCOUTQ	0x5411UL
#define	TIOCGSID	0x5429UL
#define	TCGETS2		0x802c542aUL
#define	TCSETS2		0x402c542bUL
#define	TCSETSW2	0x402c542cUL
#define	TCSETSF2	0x402c542dUL
#define	TIOCGPTN	0x80045430UL
#define	TIOCSPTLCK	0x40045431UL

#define	CBAUD		0010017U
#define	BOTHER		0010000U
#define	B1200		0000011U
#define	B9600		0000015U
#define	B115200		0010002U
#define	B4000000	0010017U	/* the last code there is */
#define	IBSHIFT		16
#define	ECHO		0000010U
#define	VMIN		6

struct termios {
	unsigned int	c_iflag, c_oflag, c_cflag, c_lflag;
	unsigned char	c_line, c_cc[19];
};

struct termios2 {
	unsigned int	c_iflag, c_oflag, c_cflag, c_lflag;
	unsigned char	c_line, c_cc[19];
	unsigned int	c_ispeed, c_ospeed;
};

static void
set(int fd, struct termios2 *t, unsigned int code, unsigned int ispeed,
    unsigned int ospeed)
{

	t->c_cflag &= ~(CBAUD | CBAUD << IBSHIFT);
	t->c_cflag |= code;
	t->c_ispeed = ispeed;
	t->c_ospeed = ospeed;
	OK(ioctl(fd, TCSETS2, t));
	*t = (struct termios2){ 0 };
	OK(ioctl(fd, TCGETS2, t));
}

static void
speeds(int fd)
{
	struct termios2 t;
	struct termios o;

	OK(ioctl(fd, TCGETS2, &t));

	/* A code counts, not the numbers next to it. */
	set(fd, &t, B115200, 1, 2);
	CHECK(t.c_ispeed == 115200 && t.c_ospeed == 115200);
	CHECK((t.c_cflag & (CBAUD | CBAUD << IBSHIFT)) == B115200);
	set(fd, &t, B9600 | B1200 << IBSHIFT, 0, 0);
	CHECK(t.c_ispeed == 1200 && t.c_ospeed == 9600);
	CHECK((t.c_cflag & (CBAUD | CBAUD << IBSHIFT)) ==
	    (B9600 | B1200 << IBSHIFT));

	/* Any number. */
	set(fd, &t, BOTHER, 0, 31250);
	CHECK(t.c_ispeed == 31250 && t.c_ospeed == 31250);
	CHECK((t.c_cflag & CBAUD) == BOTHER);
	set(fd, &t, BOTHER | BOTHER << IBSHIFT, 250000, 31250);
	CHECK(t.c_ispeed == 250000 && t.c_ospeed == 31250);
	set(fd, &t, BOTHER, 0, 9600);
	CHECK(t.c_ispeed == 9600 && t.c_ospeed == 9600);
	CHECK((t.c_cflag & CBAUD) == B9600 ||
	    (t.c_cflag & CBAUD) == BOTHER);

	/* A break: there's no line for it, but that's no error. */
	OK(ioctl(fd, 0x5409, 0));		/* TCSBRK */
	OK(ioctl(fd, 0x5425, 0));		/* TCSBRKP */

	/* The highest code is a speed like the others, both ways. */
	set(fd, &t, B4000000, 0, 0);
	CHECK(t.c_ispeed == 4000000 && t.c_ospeed == 4000000);
	OK(ioctl(fd, TCGETS, &o));
	CHECK((o.c_cflag & CBAUD) == B4000000);
	OK(ioctl(fd, TCSETS, &o));
	OK(ioctl(fd, TCGETS2, &t));
	CHECK(t.c_ispeed == 4000000 && t.c_ospeed == 4000000);
}

static void
modes(int fd)
{
	static const unsigned long com[] = { TCSETS2, TCSETSW2, TCSETSF2 };
	struct termios2 t, u;
	struct termios o;

	OK(ioctl(fd, TCGETS2, &t));
	for (unsigned int i = 0; i < 3; i++) {
		t.c_lflag ^= ECHO;
		t.c_cc[VMIN] = 3 + i;
		OK(ioctl(fd, com[i], &t));
		OK(ioctl(fd, TCGETS2, &u));
		CHECK(u.c_lflag == t.c_lflag && u.c_cc[VMIN] == 3 + i);
		CHECK(u.c_iflag == t.c_iflag && u.c_oflag == t.c_oflag);
		CHECK(u.c_cflag == t.c_cflag);
		OK(ioctl(fd, TCGETS, &o));
		CHECK(o.c_lflag == t.c_lflag && o.c_cc[VMIN] == 3 + i);
	}
	FAILS(LINUX_EFAULT, ioctl(fd, TCGETS2, 8));
	FAILS(LINUX_EFAULT, ioctl(fd, TCSETS2, 8));
}

/* What login_tty(3) does. */
static void
session(int fd)
{
	int status = -1, sid = -1, n = -1, tty;
	long pid, me;

	CHECK((pid = syscall(LINUX_SYS_fork)) != -1);
	if (pid == 0) {
		CHECK((me = syscall(LINUX_SYS_setsid)) > 0);
		CHECK(open("/dev/tty", LINUX_O_RDWR) == -1);
		CHECK(ioctl(fd, TIOCGSID, &sid) == -1);
		OK(ioctl(fd, TIOCSCTTY, 0));
		CHECK((tty = open("/dev/tty", LINUX_O_RDWR)) != -1);
		OK(ioctl(fd, TIOCGSID, &sid));
		CHECK(sid == me);
		sid = -1;
		OK(ioctl(tty, TIOCGPGRP, &sid));
		CHECK(sid == me);
		OK(ioctl(fd, TIOCOUTQ, &n));
		CHECK(n == 0);
		exit(0);
	}
	CHECK(syscall(LINUX_SYS_wait4, pid, (register_t)&status, 0, 0) == pid);
	if (status != 0)
		exit((status & 0x7f) != 0 ? 254 : status >> 8);
}

/* The stack is aligned here, not off by a return address. */
void __attribute__((__force_align_arg_pointer__))
_start(void)
{
	char name[] = "/dev/pts/\0\0\0\0\0\0\0\0\0\0\0", *p = name + 9;
	int fd, pt, n = -1, zero = 0, div = 1;

	CHECK((pt = open("/dev/ptmx", LINUX_O_RDWR | LINUX_O_NOCTTY)) != -1);
	OK(ioctl(pt, TIOCSPTLCK, &zero));
	OK(ioctl(pt, TIOCGPTN, &n));
	CHECK(n >= 0);
	while (n / div >= 10)
		div *= 10;
	for (; div != 0; div /= 10)
		*p++ = '0' + n / div % 10;
	CHECK((fd = open(name, LINUX_O_RDWR | LINUX_O_NOCTTY)) != -1);

	speeds(fd);
	modes(fd);
	session(fd);
	exit(0);
}
