/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * madvise(2) of Linux programs: MADV_DONTNEED discards what private
 * mappings hold of their own, and Linux's numbers get to the right advice.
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
#define	BIG		(2UL << 20)
#define	RW		(LINUX_PROT_READ | LINUX_PROT_WRITE)
#define	ANON		(LINUX_MAP_PRIVATE | LINUX_MAP_ANON)

#define	CHECK(x)	do {						\
	if (!(x))							\
		exit(__LINE__ % 256 == 0 ? 255 : __LINE__ % 256);	\
} while (0)
#define	OK(x)		CHECK((x) == 0)
#define	FAILS(e, x)	CHECK((x) == -1 && errno == (e))

#define	madvise(p, len, adv)	(int)syscall(LINUX_SYS_madvise, \
				    (register_t)(p), len, adv)

typedef volatile unsigned char *mem_t;

static mem_t
map(unsigned long len, int prot, int flags, int fd)
{
	long p;

	p = syscall6(LINUX_SYS_mmap, 0, len, prot, flags, fd, 0);
	CHECK(p != -1);
	return (mem_t)p;
}

static void
fill(mem_t p, unsigned long first, unsigned long n, unsigned char c)
{

	for (unsigned long i = first; i < first + n; i++)
		p[i * PG + i % PG] = c;
}

static int
all(mem_t p, unsigned long first, unsigned long n, unsigned char c)
{

	for (unsigned long i = first; i < first + n; i++)
		if (p[i * PG + i % PG] != c)
			return 0;
	return 1;
}

static void
anonymous(void)
{
	mem_t p = map(16 * PG, RW, ANON, -1);

	fill(p, 0, 16, 1);
	OK(madvise(p + 4 * PG, 8 * PG, LINUX_MADV_DONTNEED));
	CHECK(all(p, 0, 4, 1));
	CHECK(all(p, 4, 8, 0));
	CHECK(all(p, 12, 4, 1));

	/* The memory is as good as new, also a second time. */
	fill(p, 4, 8, 2);
	CHECK(all(p, 4, 8, 2));
	OK(madvise(p, 16 * PG, LINUX_MADV_DONTNEED));
	CHECK(all(p, 0, 16, 0));

	/* A length is rounded up to whole pages; none is fine. */
	fill(p, 0, 16, 3);
	OK(madvise(p, 0, LINUX_MADV_DONTNEED));
	CHECK(all(p, 0, 16, 3));
	OK(madvise(p, PG + 1, LINUX_MADV_DONTNEED));
	CHECK(all(p, 0, 2, 0));
	CHECK(all(p, 2, 14, 3));
}

/* Parts of memory that may be mapped with large pages. */
static void
large(void)
{
	const unsigned long n = BIG / PG;
	mem_t p = map(4 * BIG, RW, ANON, -1);

	p = (mem_t)(((unsigned long)p + BIG - 1) & ~(BIG - 1));
	OK(madvise(p, 3 * BIG, LINUX_MADV_HUGEPAGE));
	fill(p, 0, 3 * n, 1);
	OK(madvise(p + BIG / 2, BIG, LINUX_MADV_DONTNEED));
	CHECK(all(p, 0, n / 2, 1));
	CHECK(all(p, n / 2, n, 0));
	CHECK(all(p, n + n / 2, n + n / 2, 1));
	fill(p, n / 2, n, 2);
	CHECK(all(p, n / 2, n, 2));
	OK(madvise(p, 3 * BIG, LINUX_MADV_NOHUGEPAGE));
}

/* Each side of a fork discards its own. */
static void
forked(void)
{
	mem_t p = map(16 * PG, RW, ANON, -1);
	int status = -1;
	long pid;

	fill(p, 0, 16, 1);
	CHECK((pid = syscall(LINUX_SYS_fork)) != -1);
	if (pid == 0) {
		OK(madvise(p + 4 * PG, 4 * PG, LINUX_MADV_DONTNEED));
		CHECK(all(p, 0, 4, 1));
		CHECK(all(p, 4, 4, 0));
		CHECK(all(p, 8, 8, 1));
		fill(p, 0, 16, 2);
		CHECK(all(p, 0, 16, 2));
		exit(0);
	}
	CHECK(syscall(LINUX_SYS_wait4, pid, (register_t)&status, 0, 0) == pid);
	CHECK((status & 0x7f) == 0);
	if (status != 0)
		exit(status >> 8);
	CHECK(all(p, 0, 16, 1));

	CHECK((pid = syscall(LINUX_SYS_fork)) != -1);
	if (pid == 0) {
		/* Wait until the parent has discarded its memory. */
		(void)syscall(LINUX_SYS_sched_yield);
		for (int i = 0; i < 100; i++)
			CHECK(all(p, 0, 16, 1));
		exit(0);
	}
	OK(madvise(p, 8 * PG, LINUX_MADV_DONTNEED));
	CHECK(all(p, 0, 8, 0));
	CHECK(all(p, 8, 8, 1));
	CHECK(syscall(LINUX_SYS_wait4, pid, (register_t)&status, 0, 0) == pid);
	if (status != 0)
		exit((status & 0x7f) != 0 ? 254 : status >> 8);
}

static void
file(void)
{
	static unsigned char buf[PG];
	mem_t p, s;
	int fd;

	CHECK((fd = open("madvise.tmp", LINUX_O_RDWR | LINUX_O_CREAT, 0600))
	    != -1);
	for (unsigned long i = 0; i < PG; i++)
		buf[i] = 7;
	for (int i = 0; i < 8; i++)
		CHECK(write(fd, buf, PG) == PG);

	/* Private changes go, the file shows again. */
	p = map(8 * PG, RW, LINUX_MAP_PRIVATE, fd);
	fill(p, 0, 8, 1);
	OK(madvise(p + 2 * PG, 4 * PG, LINUX_MADV_DONTNEED));
	CHECK(all(p, 0, 2, 1));
	CHECK(all(p, 2, 4, 7));
	CHECK(all(p, 6, 2, 1));

	/* What is shared stays. */
	s = map(8 * PG, RW, LINUX_MAP_SHARED, fd);
	fill(s, 0, 8, 9);
	OK(madvise(s, 8 * PG, LINUX_MADV_DONTNEED));
	CHECK(all(s, 0, 8, 9));
	CHECK(all(p, 2, 4, 9));

	s = map(8 * PG, RW, LINUX_MAP_SHARED | LINUX_MAP_ANON, -1);
	fill(s, 0, 8, 5);
	OK(madvise(s, 8 * PG, LINUX_MADV_DONTNEED));
	CHECK(all(s, 0, 8, 5));

	OK(close(fd));
	OK(unlink("madvise.tmp"));
}

static void
errors(void)
{
	mem_t p = map(16 * PG, RW, ANON, -1);

	fill(p, 0, 16, 1);
	FAILS(LINUX_EINVAL, madvise(p + 1, PG, LINUX_MADV_DONTNEED));
	FAILS(LINUX_EINVAL, madvise(p, -1UL, LINUX_MADV_DONTNEED));
	CHECK(all(p, 0, 16, 1));

	/* With a hole in the range, the rest is done all the same. */
	OK(syscall(LINUX_SYS_munmap, (register_t)(p + 4 * PG), 4 * PG));
	FAILS(LINUX_ENOMEM, madvise(p, 12 * PG, LINUX_MADV_DONTNEED));
	CHECK(all(p, 0, 4, 0));
	CHECK(all(p, 8, 4, 0));
	CHECK(all(p, 12, 4, 1));

	/* Locked memory is not discarded. */
	OK(syscall(LINUX_SYS_mlock, (register_t)(p + 12 * PG), PG));
	FAILS(LINUX_EINVAL, madvise(p + 12 * PG, PG, LINUX_MADV_DONTNEED));
	CHECK(all(p, 12, 4, 1));
}

static void
numbers(void)
{
	static const int good[] = {
		LINUX_MADV_NORMAL, LINUX_MADV_RANDOM, LINUX_MADV_SEQUENTIAL,
		LINUX_MADV_WILLNEED, LINUX_MADV_HUGEPAGE,
		LINUX_MADV_NOHUGEPAGE, LINUX_MADV_COLD, LINUX_MADV_PAGEOUT,
	};
	mem_t p = map(16 * PG, RW, ANON, -1);

	fill(p, 0, 16, 1);
	for (unsigned i = 0; i < sizeof(good) / sizeof(good[0]); i++) {
		OK(madvise(p, 16 * PG, good[i]));
		CHECK(all(p, 0, 16, 1));
	}

	/* Old contents or zero, as the system likes. */
	OK(madvise(p, 16 * PG, LINUX_MADV_FREE));
	for (int i = 0; i < 16; i++)
		CHECK(all(p, i, 1, 0) || all(p, i, 1, 1));

	FAILS(LINUX_EINVAL, madvise(p, 16 * PG, 5));
	FAILS(LINUX_EINVAL, madvise(p, 16 * PG, 3001));
	FAILS(LINUX_EINVAL, madvise(p, 16 * PG, -1));
}

void
_start(void)
{

	anonymous();
	large();
	forked();
	file();
	errors();
	numbers();
	exit(0);
}
