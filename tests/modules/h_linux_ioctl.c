/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * h_linux_ioctl linuxfd plainfd: the checks of linux_ioctl_test.h, built
 * for this machine and, as h_linux_ioctl32, for its 32-bit programs.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/ioctl.h>

#include <err.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define	T_IOWR(n, t)	_IOWR('d', n, t)
#define	T_IOR(n, t)	_IOR('d', n, t)
#define	CHECK(x)	do {						\
	if (!(x))							\
		errx(EXIT_FAILURE, "line %d: %s (errno %d)", __LINE__,	\
		    #x, errno);						\
} while (0)

#include "linux_ioctl_tester/linux_ioctl_test.h"

/*
 * A command whose argument the kernel converts for a 32-bit program:
 * KIOCGSYMBOL, a pointer and an Elf64_Sym that only goes out.  Here the
 * driver does not know it.
 */
struct t_gsymbol {
	uint32_t	tg_name;
	uint32_t	tg_pad;
	unsigned char	tg_sym[24];
};

static void
check_converted(int fd)
{
	struct t_gsymbol g;
	size_t i;

	T_FILL(t_small, 0x5a);
	T_FAILS(T_EIO, ioctl(fd, T_SMALLINOUT, &t_small));
	memset(&g, 0xa5, sizeof(g));
	g.tg_name = 0;
	T_FAILS(ENOTTY, ioctl(fd, _IOWR('l', 5, struct t_gsymbol), &g));
	CHECK(g.tg_sym[0] == 0 || g.tg_sym[0] == 0xa5);
	for (i = 1; i < sizeof(g.tg_sym); i++)
		CHECK(g.tg_sym[i] == g.tg_sym[0]);
}

int
main(int argc, char **argv)
{

	if (argc != 3)
		errx(EXIT_FAILURE, "usage: h_linux_ioctl linuxfd plainfd");
	check_linux(atoi(argv[1]));
	check_converted(atoi(argv[1]));
	check_plain(atoi(argv[2]));
	return EXIT_SUCCESS;
}
