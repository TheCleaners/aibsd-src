/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * read(2) and write(2) of file pages that are in memory: the kernel
 * copies them without a mapping of its own where it can, and has to
 * take another way where the process's memory is not there or is the
 * file itself.
 */

#include <sys/param.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/uio.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

#define	NPAGES	40			/* more than two windows of 64 KB */

static size_t pgsz;

static unsigned char
pat(size_t i, unsigned int seed)
{

	return (unsigned char)((i * 31 + i / 251 + seed) & 0xff);
}

static unsigned char *
xmmap(size_t len, int prot, int flags, int fd)
{
	unsigned char *p;

	p = mmap(NULL, len, prot, flags, fd, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	return p;
}

/* A file of len bytes of the pattern, in memory and written to. */
static int
mkfile(const char *name, size_t len, unsigned int seed)
{
	unsigned char *b;
	int fd;

	pgsz = (size_t)sysconf(_SC_PAGESIZE);
	ATF_REQUIRE((b = malloc(len)) != NULL);
	for (size_t i = 0; i < len; i++)
		b[i] = pat(i, seed);
	RL(fd = open(name, O_RDWR | O_CREAT | O_TRUNC, 0600));
	ATF_REQUIRE_EQ(pwrite(fd, b, len, 0), (ssize_t)len);
	ATF_REQUIRE_EQ(pread(fd, b, len, 0), (ssize_t)len);
	for (size_t i = 0; i < len; i++)
		ATF_REQUIRE_EQ(b[i], pat(i, seed));
	free(b);
	return fd;
}

ATF_TC(fresh_buffer);
ATF_TC_HEAD(fresh_buffer, tc)
{
	atf_tc_set_md_var(tc, "descr", "read into, and write from, memory "
	    "that has no pages yet");
}
ATF_TC_BODY(fresh_buffer, tc)
{
	unsigned char *p;
	size_t len;
	int fd;

	fd = mkfile("f", 1, 0);
	len = NPAGES * pgsz;
	RL(close(fd));
	fd = mkfile("f", len, 3);

	for (size_t off = 0; off < 3 * pgsz; off += pgsz / 2 + 1) {
		p = xmmap(len, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1);
		ATF_REQUIRE_EQ(pread(fd, p + 1, len - off - 1, (off_t)off),
		    (ssize_t)(len - off - 1));
		ATF_REQUIRE_EQ(p[0], 0);
		for (size_t i = 0; i < len - off - 1; i++)
			ATF_REQUIRE_EQ(p[i + 1], pat(i + off, 3));
		RL(munmap(p, len));
	}

	/* Memory that was never touched reads as zeros. */
	p = xmmap(len, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1);
	ATF_REQUIRE_EQ(pwrite(fd, p, len - pgsz - 7, 7),
	    (ssize_t)(len - pgsz - 7));
	RL(munmap(p, len));
	p = xmmap(len, PROT_READ, MAP_SHARED, fd);
	for (size_t i = 0; i < len; i++)
		ATF_REQUIRE_EQ(p[i],
		    i < 7 || i >= len - pgsz ? pat(i, 3) : 0);
	RL(close(fd));
}

ATF_TC(same_file);
ATF_TC_HEAD(same_file, tc)
{
	atf_tc_set_md_var(tc, "descr", "The memory is a mapping of the file "
	    "that is read or written, with and without its pages mapped");
	atf_tc_set_md_var(tc, "timeout", "60");
}
ATF_TC_BODY(same_file, tc)
{
	static const int kind[] = { MAP_SHARED, MAP_PRIVATE };
	unsigned char *p, *want;
	size_t len;
	int fd;

	fd = mkfile("f", 1, 0);
	len = NPAGES * pgsz;
	RL(close(fd));
	ATF_REQUIRE((want = malloc(len)) != NULL);

	for (size_t k = 0; k < __arraycount(kind); k++)
	for (int touched = 0; touched < 2; touched++)
	for (int wr = 0; wr < 2; wr++) {
		const size_t half = len / 2;

		fd = mkfile("f", len, 5);
		for (size_t i = 0; i < len; i++)
			want[i] = pat(i, 5);
		p = xmmap(len, PROT_READ | PROT_WRITE, kind[k], fd);
		if (touched) {
			for (size_t i = 0; i < len; i += pgsz)
				ATF_REQUIRE_EQ(p[i], want[i]);
		}
		if (wr) {
			/* The first half of the file over the second. */
			ATF_REQUIRE_EQ(pwrite(fd, p, half, (off_t)half),
			    (ssize_t)half);
			/* and one page over itself. */
			ATF_REQUIRE_EQ(pwrite(fd, p, pgsz, 0), (ssize_t)pgsz);
			memcpy(want + half, want, half);
		} else {
			ATF_REQUIRE_EQ(pread(fd, p + half, half, 0),
			    (ssize_t)half);
			ATF_REQUIRE_EQ(pread(fd, p, pgsz, 0), (ssize_t)pgsz);
			memcpy(want + half, want, half);
		}
		ATF_REQUIRE_EQ_MSG(memcmp(p, want, len), 0,
		    "kind %zu touched %d write %d", k, touched, wr);
		RL(munmap(p, len));
		RL(close(fd));
	}
	free(want);
}

ATF_TC(bad_buffer);
ATF_TC_HEAD(bad_buffer, tc)
{
	atf_tc_set_md_var(tc, "descr", "Memory that may not be used gives "
	    "EFAULT, or the count up to it, and nothing else changes");
}
ATF_TC_BODY(bad_buffer, tc)
{
	unsigned char *p, *m;
	ssize_t n;
	int fd;

	fd = mkfile("f", 1, 0);
	RL(close(fd));
	fd = mkfile("f", 4 * pgsz, 9);
	m = xmmap(4 * pgsz, PROT_READ, MAP_SHARED, fd);
	p = xmmap(4 * pgsz, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE,
	    -1);
	memset(p, 0xee, 4 * pgsz);

	/* May be read, not written. */
	RL(mprotect(p, pgsz, PROT_READ));
	ATF_REQUIRE_ERRNO(EFAULT, pread(fd, p, 100, 0) == -1);
	for (size_t i = 0; i < pgsz; i++)
		ATF_REQUIRE_EQ(p[i], 0xee);

	/* May not be used at all. */
	RL(mprotect(p, pgsz, PROT_NONE));
	ATF_REQUIRE_ERRNO(EFAULT, pread(fd, p, 100, 0) == -1);
	ATF_REQUIRE_ERRNO(EFAULT, pwrite(fd, p, 100, 0) == -1);
	RL(munmap(p, pgsz));
	ATF_REQUIRE_ERRNO(EFAULT, pread(fd, p, 100, 0) == -1);
	ATF_REQUIRE_ERRNO(EFAULT, pwrite(fd, p, 100, 0) == -1);
	for (size_t i = 0; i < 4 * pgsz; i++)
		ATF_REQUIRE_EQ(m[i], pat(i, 9));

	/* The last page of the buffer is missing. */
	RL(munmap(p + 3 * pgsz, pgsz));
	n = pread(fd, p + pgsz, 3 * pgsz, 0);
	if (n == -1)
		ATF_REQUIRE_EQ(errno, EFAULT);
	else {
		ATF_REQUIRE(n <= (ssize_t)(2 * pgsz));
		for (ssize_t i = 0; i < n; i++)
			ATF_REQUIRE_EQ(p[pgsz + i], pat(i, 9));
	}
	memset(p + pgsz, 0x11, 2 * pgsz);
	n = pwrite(fd, p + pgsz, 3 * pgsz, 0);
	if (n == -1)
		ATF_REQUIRE_EQ(errno, EFAULT);
	for (size_t i = 2 * pgsz; i < 4 * pgsz; i++)
		ATF_REQUIRE_EQ_MSG(m[i], pat(i, 9), "at %zu", i);
	RL(close(fd));
}

ATF_TC(vectors);
ATF_TC_HEAD(vectors, tc)
{
	atf_tc_set_md_var(tc, "descr", "Many pieces of odd and of no length");
}
ATF_TC_BODY(vectors, tc)
{
	static const size_t piece[] = { 0, 1, 4095, 0, 0, 4097, 3, 9000, 0,
	    70000, 13, 0 };
	struct iovec iov[__arraycount(piece)];
	unsigned char *b, *m;
	size_t total, i, at;
	int fd;

	for (total = i = 0; i < __arraycount(piece); i++)
		total += piece[i];
	fd = mkfile("f", total + 100, 1);
	ATF_REQUIRE((b = calloc(1, 2 * total)) != NULL);
	for (at = i = 0; i < __arraycount(piece); i++) {
		iov[i].iov_base = b + at;
		iov[i].iov_len = piece[i];
		at += piece[i] + 17;
	}
	ATF_REQUIRE_EQ(preadv(fd, iov, __arraycount(iov), 50),
	    (ssize_t)total);
	for (at = i = 0; i < __arraycount(piece); i++) {
		unsigned char *q = iov[i].iov_base;

		for (size_t j = 0; j < piece[i]; j++)
			ATF_REQUIRE_EQ(q[j], pat(50 + at + j, 1));
		for (size_t j = 0; j < 17; j++)
			ATF_REQUIRE_EQ(q[piece[i] + j], 0);
		at += piece[i];
	}
	ATF_REQUIRE_EQ(pwritev(fd, iov, __arraycount(iov), 7),
	    (ssize_t)total);
	m = xmmap(total + 100, PROT_READ, MAP_SHARED, fd);
	for (i = 0; i < total + 100; i++)
		ATF_REQUIRE_EQ(m[i], i < 7 || i >= total + 7 ? pat(i, 1) :
		    pat(i + 43, 1));
	free(b);
	RL(close(fd));
}

/*
 * Random operations on one file per thread, compared with a copy in
 * memory; and one file that all read while one of them writes it, in
 * records that are of one value throughout.
 */
#define	NTHR	6
#define	FSIZE	(300 * 1024)
#define	RECSZ	(3 * 4096)
#define	NREC	8

static int commonfd;
static atomic_uint failures;

static void *
worker(void *cookie)
{
	const unsigned int id = (unsigned int)(uintptr_t)cookie;
	unsigned int seed = 1000 + id;
	unsigned char *copy, *buf, *map;
	char name[16];
	size_t size = 0;
	int fd;

	snprintf(name, sizeof(name), "w%u", id);
	fd = open(name, O_RDWR | O_CREAT | O_TRUNC, 0600);
	copy = calloc(1, FSIZE);
	buf = malloc(FSIZE);
	if (fd == -1 || copy == NULL || buf == NULL) {
		failures++;
		return NULL;
	}
	map = mmap(NULL, FSIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (map == MAP_FAILED) {
		failures++;
		return NULL;
	}
	for (int i = 0; i < 6000 && failures == 0; i++) {
		size_t off = (size_t)rand_r(&seed) % FSIZE;
		size_t len = (size_t)rand_r(&seed) %
		    ((rand_r(&seed) & 7) == 0 ? FSIZE : 6000);
		const int op = rand_r(&seed) % 16;

		len = MIN(len, FSIZE - off);
		if (op < 6) {
			memset(buf, i & 0xff, len);
			if (pwrite(fd, buf, len, (off_t)off) != (ssize_t)len)
				failures++;
			memset(copy + off, i & 0xff, len);
			if (len != 0)
				size = MAX(size, off + len);
		} else if (op < 12) {
			const size_t want = off >= size ? 0 :
			    MIN(len, size - off);

			if (pread(fd, buf, len, (off_t)off) != (ssize_t)want ||
			    memcmp(buf, copy + off, want) != 0)
				failures++;
		} else if (op == 12 && off < size) {
			map[off] = copy[off] = (unsigned char)~i;
		} else if (op == 13 && (i & 3) == 0) {
			if (ftruncate(fd, (off_t)off) != 0)
				failures++;
			if (off < size)
				memset(copy + off, 0, size - off);
			size = off;
		} else if (op == 14) {
			if (fsync(fd) != 0)
				failures++;
		}

		/* The file of all. */
		off = (size_t)rand_r(&seed) % NREC;
		if (id == 0) {
			memset(buf, rand_r(&seed) & 0xff, RECSZ);
			if (pwrite(commonfd, buf, RECSZ,
			    (off_t)(off * RECSZ)) != RECSZ)
				failures++;
		} else {
			if (pread(commonfd, buf, RECSZ,
			    (off_t)(off * RECSZ)) != RECSZ ||
			    memcmp(buf, buf + 1, RECSZ - 1) != 0)
				failures++;
		}
	}
	munmap(map, FSIZE);
	free(copy);
	free(buf);
	close(fd);
	return NULL;
}

ATF_TC(random_ops);
ATF_TC_HEAD(random_ops, tc)
{
	atf_tc_set_md_var(tc, "descr", "Random reads, writes, truncations "
	    "and stores through a mapping, compared with a copy");
	atf_tc_set_md_var(tc, "timeout", "300");
}
ATF_TC_BODY(random_ops, tc)
{
	pthread_t t[NTHR];
	void *z;

	ATF_REQUIRE((z = calloc(NREC, RECSZ)) != NULL);
	RL(commonfd = open("common", O_RDWR | O_CREAT | O_TRUNC, 0600));
	ATF_REQUIRE_EQ(write(commonfd, z, NREC * RECSZ), NREC * RECSZ);
	for (uintptr_t i = 0; i < NTHR; i++)
		RZ(pthread_create(&t[i], NULL, worker, (void *)i));
	for (int i = 0; i < NTHR; i++)
		RZ(pthread_join(t[i], NULL));
	ATF_REQUIRE_EQ(failures, 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fresh_buffer);
	ATF_TP_ADD_TC(tp, same_file);
	ATF_TP_ADD_TC(tp, bad_buffer);
	ATF_TP_ADD_TC(tp, vectors);
	ATF_TP_ADD_TC(tp, random_ops);

	return atf_no_error();
}
