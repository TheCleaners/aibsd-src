/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Data that the kernel copies from and to programs: every length and
 * alignment, next to pages that cannot be touched, and across into them.
 * The offset in the file is the alignment on the kernel's side.
 */

#include <sys/param.h>
#include <sys/mman.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define	ROUNDS	60000
#define	PAGES	4
#define	SPACE	(PAGES * pagesize)

static size_t pagesize;
static uint64_t seed;

static uint32_t
rnd(size_t n)
{

	seed ^= seed << 13;
	seed ^= seed >> 7;
	seed ^= seed << 17;
	return (uint32_t)(((seed * 2685821657736338717ULL) >> 33) % n);
}

static void
start(void)
{
	const char *s = getenv("TEST_SEED");

	seed = s != NULL ? strtoull(s, NULL, 0) : arc4random() | 1ULL << 40;
	printf("TEST_SEED=%#jx\n", (uintmax_t)seed);
	pagesize = (size_t)sysconf(_SC_PAGESIZE);
}

/* Memory between two pages that cannot be touched. */
static unsigned char *
region(void)
{
	unsigned char *p = mmap(NULL, SPACE + 2 * pagesize,
	    PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);

	ATF_REQUIRE(p != MAP_FAILED);
	ATF_REQUIRE(mprotect(p, pagesize, PROT_NONE) == 0);
	ATF_REQUIRE(mprotect(p + pagesize + SPACE, pagesize, PROT_NONE) == 0);
	return p + pagesize;
}

static size_t
length(void)
{

	switch (rnd(4)) {
	case 0:
		return 1 + rnd(2 * pagesize);
	case 1:
		return 1 + rnd(700);
	default:
		return 1 + rnd(140);
	}
}

/* Where the n bytes start: at the end, near the start, anywhere, ... */
static size_t
place(size_t n, size_t other)
{
	size_t at;

	switch (rnd(4)) {
	case 0:
		return SPACE - n;
	case 1:
		return rnd(64);
	case 2:
		/* ... or a little before or after the other side. */
		at = (other + pagesize - 300 + rnd(600)) % pagesize;
		return MIN(at, SPACE - n);
	default:
		return rnd(SPACE - n + 1);
	}
}

static int
file(void)
{
	int fd = open("data", O_RDWR | O_CREAT | O_TRUNC, 0600);

	ATF_REQUIRE(fd != -1);
	ATF_REQUIRE(ftruncate(fd, (off_t)SPACE) == 0);
	return fd;
}

ATF_TC_WITHOUT_HEAD(contents);
ATF_TC_BODY(contents, tc)
{
	start();
	unsigned char *user = region(), *model = calloc(1, SPACE);
	unsigned char *was = malloc(SPACE);
	const int fd = file();

	ATF_REQUIRE(model != NULL && was != NULL);
	arc4random_buf(user, SPACE);
	for (unsigned r = 0; r < ROUNDS; r++) {
		const size_t n = length();
		const size_t off = place(n, 0), at = place(n, off);

		if (rnd(2)) {
			/* A few new bytes, so that no two writes agree. */
			for (unsigned i = 0; i < 8; i++)
				user[rnd(SPACE)] = (unsigned char)rnd(256);
			ATF_REQUIRE_EQ_MSG(pwrite(fd, user + at, n,
			    (off_t)off), (ssize_t)n, "write %zu from %zu to "
			    "%zu: %s", n, at, off, strerror(errno));
			memcpy(model + off, user + at, n);
			ATF_REQUIRE_EQ(pread(fd, was, SPACE, 0),
			    (ssize_t)SPACE);
			ATF_REQUIRE_MSG(memcmp(was, model, SPACE) == 0,
			    "write %zu from %zu to %zu: wrong contents",
			    n, at, off);
		} else {
			memcpy(was, user, SPACE);
			memcpy(was + at, model + off, n);
			ATF_REQUIRE_EQ_MSG(pread(fd, user + at, n,
			    (off_t)off), (ssize_t)n, "read %zu from %zu to "
			    "%zu: %s", n, off, at, strerror(errno));
			ATF_REQUIRE_MSG(memcmp(was, user, SPACE) == 0,
			    "read %zu from %zu to %zu: wrong contents",
			    n, off, at);
		}
	}
	close(fd);
}

ATF_TC_WITHOUT_HEAD(faults);
ATF_TC_BODY(faults, tc)
{
	start();
	unsigned char *user = region(), *was = malloc(SPACE);
	const int fd = file();

	ATF_REQUIRE(was != NULL);
	arc4random_buf(user, SPACE);
	for (unsigned r = 0; r < ROUNDS; r++) {
		const size_t n = MAX(length(), 2), out = 1 + rnd(n);
		const size_t off = place(n, 0);
		const bool below = rnd(4) == 0, in = rnd(2);
		/* "out" bytes of the n are in a page that is not there. */
		unsigned char *p = below ? user - MIN(out, pagesize) :
		    user + SPACE + out - n;
		const size_t good = below ? 0 : n - out;
		ssize_t done;

		if (!below && good > SPACE)
			continue;
		memcpy(was, user, SPACE);
		errno = 0;
		done = in ? pwrite(fd, p, n, (off_t)off) :
		    pread(fd, p, n, (off_t)off);
		if (done == -1)
			ATF_REQUIRE_EQ_MSG(errno, EFAULT, "%s", strerror(errno));
		else
			ATF_REQUIRE_MSG(done >= 0 && (size_t)done <= good,
			    "%s %zu, the last %zu not there: %zd",
			    in ? "write" : "read", n, out, done);
		/* What lies before the buffer is as it was. */
		if (!below)
			ATF_REQUIRE(memcmp(was, user, SPACE - good) == 0);
		if (in)
			ATF_REQUIRE(memcmp(was, user, SPACE) == 0);
	}

	/* A range that ends beyond the user's addresses, or wraps. */
	ATF_REQUIRE_ERRNO(EFAULT, pwrite(fd, (void *)(uintptr_t)-16, 8, 0)
	    == -1);
	ATF_REQUIRE_ERRNO(EFAULT, pread(fd, (void *)(uintptr_t)-16, 64, 0)
	    == -1);
	close(fd);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, contents);
	ATF_TP_ADD_TC(tp, faults);
	return atf_no_error();
}
