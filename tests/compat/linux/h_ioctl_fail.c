/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The checks of linux_ioctl_test.h by a Linux program: descriptor 3 is
 * the file of the Linux driver, 4 the other.
 * Exits with the line of the first check that fails.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>
#include <compat/linux/common/linux_errno.h>

#define	ioctl(fd, com, arg)	(int)syscall(LINUX_SYS_ioctl, fd, com, \
				    (register_t)(arg))

/* Linux's numbers: 1 is to the kernel, 2 from it. */
#define	T_IOC(d, n, t)	((d) << 30 | sizeof(t) << 16 | 'd' << 8 | (n))
#define	T_IOWR(n, t)	T_IOC(3UL, n, t)
#define	T_IOR(n, t)	T_IOC(2UL, n, t)
#define	CHECK(x)	do {						\
	if (!(x))							\
		exit(__LINE__);						\
} while (0)

#include "../../modules/linux_ioctl_tester/linux_ioctl_test.h"

void
_start(void)
{

	check_linux(3);
	check_plain(4);
	exit(0);
}
