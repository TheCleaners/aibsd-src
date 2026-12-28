/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What a failing ioctl leaves in its argument: that of a Linux driver
 * what the driver put there, that of any other nothing.  The commands of
 * linux_ioctl_tester, and the checks, which a program makes for its own
 * system: native, 32-bit, or Linux.  It defines first
 *
 *	T_IOWR(n, type), T_IOR(n, type)	an ioctl number of its system
 *	CHECK(x)			fail unless x
 */

#ifndef _TESTS_MODULES_LINUX_IOCTL_TEST_H_
#define	_TESTS_MODULES_LINUX_IOCTL_TEST_H_

struct t_arg {
	unsigned	ta_in;
	unsigned	ta_out;		/* ta_in + 1 */
	unsigned	ta_left;	/* one less with each call */
	int		ta_error;	/* to fail with; 0: do not */
};

struct t_big {				/* not on the stack of ioctl(2) */
	unsigned char	tb_byte[600];
};

struct t_small {			/* on it */
	unsigned char	ts_byte[128];
};

/* Group 'd' is what compat_linux hands to any file. */
#define	T_FAIL		T_IOWR(0xf1, struct t_arg)
#define	T_RESTART	T_IOWR(0xf2, struct t_arg)	/* until none is left */
#define	T_BIGOUT	T_IOR(0xf3, struct t_big)	/* these fail, and */
#define	T_BIGINOUT	T_IOWR(0xf4, struct t_big)	/* set nothing */
#define	T_SMALLOUT	T_IOR(0xf5, struct t_small)
#define	T_SMALLINOUT	T_IOWR(0xf6, struct t_small)

#define	T_EINTR		4	/* the same everywhere */
#define	T_EIO		5
#define	T_EFAULT	14

#ifndef _KERNEL

static struct t_big t_big;
static struct t_small t_small;
static const struct t_arg t_fails = { 1, 2, 3, T_EIO };
static const struct t_arg t_works = { 1, 2, 3, 0 };

#define	T_FILL(x, c)	do {						\
	for (unsigned _i = 0; _i < sizeof(x); _i++)			\
		((volatile unsigned char *)&(x))[_i] = (c);		\
} while (0)
#define	T_ALL(x, c)	do {						\
	for (unsigned _i = 0; _i < sizeof(x); _i++)			\
		CHECK(((volatile unsigned char *)&(x))[_i] == (c));	\
} while (0)
#define	T_FAILS(e, x)	CHECK((x) == -1 && errno == (e))

static void
check_linux(int fd)
{
	struct t_arg a;

	/* What the driver wrote before it failed is there. */
	a = (struct t_arg){ .ta_in = 6, .ta_left = 9, .ta_error = T_EIO };
	T_FAILS(T_EIO, ioctl(fd, T_FAIL, &a));
	CHECK(a.ta_out == 7 && a.ta_left == 8);

	/* Interrupted, and not to be started again: called once. */
	a = (struct t_arg){ .ta_in = 6, .ta_left = 9, .ta_error = T_EINTR };
	T_FAILS(T_EINTR, ioctl(fd, T_FAIL, &a));
	CHECK(a.ta_out == 7 && a.ta_left == 8);

	/* Started again: each time with what the last left behind. */
	a = (struct t_arg){ .ta_in = 6, .ta_left = 3 };
	CHECK(ioctl(fd, T_RESTART, &a) == 0);
	CHECK(a.ta_out == 7 && a.ta_left == 0);

	/* The driver's error counts for more than that of the copy. */
	T_FAILS(T_EIO, ioctl(fd, T_FAIL, &t_fails));
	T_FAILS(T_EFAULT, ioctl(fd, T_FAIL, &t_works));

	/* Nothing of the kernel's comes out if the driver wrote nothing. */
	T_FILL(t_big, 0x5a);
	T_FAILS(T_EIO, ioctl(fd, T_BIGINOUT, &t_big));
	T_ALL(t_big, 0x5a);
	T_FAILS(T_EIO, ioctl(fd, T_BIGOUT, &t_big));
	T_ALL(t_big, 0);
	T_FILL(t_small, 0x5a);
	T_FAILS(T_EIO, ioctl(fd, T_SMALLINOUT, &t_small));
	T_ALL(t_small, 0x5a);
	T_FAILS(T_EIO, ioctl(fd, T_SMALLOUT, &t_small));
	T_ALL(t_small, 0);
}

static void
check_plain(int fd)
{
	struct t_arg a;

	a = (struct t_arg){ .ta_in = 6, .ta_left = 9, .ta_error = T_EIO };
	T_FAILS(T_EIO, ioctl(fd, T_FAIL, &a));
	CHECK(a.ta_out == 0 && a.ta_left == 9);
	T_FILL(t_big, 0x5a);
	T_FAILS(T_EIO, ioctl(fd, T_BIGOUT, &t_big));
	T_ALL(t_big, 0x5a);

	/* That it does write is seen when it does not fail. */
	a.ta_error = 0;
	CHECK(ioctl(fd, T_FAIL, &a) == 0);
	CHECK(a.ta_out == 7 && a.ta_left == 8);
}

#endif	/* !_KERNEL */

#endif	/* _TESTS_MODULES_LINUX_IOCTL_TEST_H_ */
