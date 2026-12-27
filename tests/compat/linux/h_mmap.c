/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * mmap(2) of Linux programs: MAP_FIXED_NOREPLACE takes the address or
 * fails, and leaves what is there alone; MAP_32BIT stays below 2 GB.
 * Exits with the line of the first check that fails, modulo 256.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>
#include <compat/linux/common/linux_errno.h>
#include <compat/linux/common/linux_fcntl.h>
#include <compat/linux/common/linux_mmap.h>

#define	PG		4096UL
#define	LOW		0x80000000UL
#define	RW		(LINUX_PROT_READ | LINUX_PROT_WRITE)
#define	ANON		(LINUX_MAP_PRIVATE | LINUX_MAP_ANON)
#define	NOREPLACE	(ANON | LINUX_MAP_FIXED_NOREPLACE)
#define	BELOW		(ANON | LINUX_MAP_32BIT)

#define	CHECK(x)	do {						\
	if (!(x))							\
		exit(__LINE__ % 256 == 0 ? 255 : __LINE__ % 256);	\
} while (0)
#define	OK(x)		CHECK((x) == 0)
#define	FAILS(e, x)	CHECK((x) == -1 && errno == (e))

#define	map(addr, len, flags)	syscall6(LINUX_SYS_mmap,		\
				    (register_t)(addr), len, RW, flags, -1, 0)
#define	unmap(addr, len)	syscall(LINUX_SYS_munmap,		\
				    (register_t)(addr), len)
#define	byte(addr)		(*(volatile unsigned char *)(addr))

static void
noreplace(void)
{
	long p, q;

	/* Free addresses in the middle of what was ours. */
	p = map(0, 16 * PG, ANON);
	CHECK(p != -1);
	byte(p) = 1;
	byte(p + 15 * PG) = 2;
	OK(unmap(p + 4 * PG, 8 * PG));

	q = map(p + 4 * PG, 4 * PG, NOREPLACE);
	CHECK(q == p + (long)(4 * PG));
	byte(q) = 3;

	/* Taken: as a whole, at its end, and at its beginning. */
	FAILS(LINUX_EEXIST, map(p + 4 * PG, 4 * PG, NOREPLACE));
	FAILS(LINUX_EEXIST, map(p + 8 * PG, 5 * PG, NOREPLACE));
	FAILS(LINUX_EEXIST, map(p + 7 * PG, 2 * PG, NOREPLACE));
	CHECK(byte(p) == 1);
	CHECK(byte(q) == 3);
	CHECK(byte(p + 15 * PG) == 2);

	/* The failures left the hole free. */
	q = map(p + 8 * PG, 4 * PG, NOREPLACE);
	CHECK(q == p + (long)(8 * PG));

	FAILS(LINUX_EINVAL, map(p + 1, PG, NOREPLACE));

	/* With MAP_FIXED as well, nothing is replaced either. */
	FAILS(LINUX_EEXIST, map(p, PG, NOREPLACE | LINUX_MAP_FIXED));
	CHECK(byte(p) == 1);
	q = map(p, PG, ANON | LINUX_MAP_FIXED);
	CHECK(q == p);
	CHECK(byte(p) == 0);
}

static void
below(void)
{
	long p, q;

	for (unsigned long len = PG; len <= 256UL << 20; len *= 4) {
		p = map(0, len, BELOW);
		CHECK(p != -1);
		CHECK((unsigned long)p + len <= LOW);
		byte(p) = 1;
		byte(p + len - 1) = 1;
		q = map(0, len, BELOW);
		CHECK(q != -1);
		CHECK((unsigned long)q + len <= LOW);
		CHECK((unsigned long)p + len <= (unsigned long)q ||
		    (unsigned long)q + len <= (unsigned long)p);
		OK(unmap(q, len));
		OK(unmap(p, len));
	}

	/* There is not that much. */
	FAILS(LINUX_ENOMEM, map(0, LOW, BELOW));
	FAILS(LINUX_EINVAL, map(0, 0, BELOW));
}

void
_start(void)
{

	noreplace();
	below();
	exit(0);
}
