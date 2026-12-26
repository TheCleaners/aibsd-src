/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Memory that is filled in order may be mapped with large pages.  Whatever
 * is then done to a part of it must not show in the rest.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define	LARGE	((size_t)2 << 20)
#define	LEN	(16 * LARGE)

static size_t pgsz;

static uint64_t *
word(void *p, size_t page, size_t i)
{

	return (uint64_t *)((char *)p + page * pgsz) + i;
}

static uint64_t
value(size_t page, uint64_t salt)
{

	return (page + 1) * 0x9e3779b97f4a7c15ULL ^ salt;
}

/* New memory, aligned, filled in order; it has to be zero before. */
static char *
filled(uint64_t salt)
{
	char *p, *q;

	pgsz = (size_t)sysconf(_SC_PAGESIZE);
	p = mmap(NULL, LEN + LARGE, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	q = (char *)(((uintptr_t)p + LARGE - 1) & ~(LARGE - 1));
	for (size_t n = 0; n < LEN / pgsz; n++) {
		for (size_t i = 0; i < pgsz / sizeof(uint64_t); i += 61) {
			ATF_REQUIRE_EQ_MSG(*word(q, n, i), 0,
			    "page %zu is not zero", n);
		}
		*word(q, n, 0) = value(n, salt);
		*word(q, n, pgsz / sizeof(uint64_t) - 1) = value(n, ~salt);
	}
	return q;
}

static void
check(char *p, size_t from, size_t to, uint64_t salt, const char *what)
{

	for (size_t n = from; n < to; n++) {
		ATF_REQUIRE_EQ_MSG(*word(p, n, 0), value(n, salt),
		    "%s: page %zu", what, n);
		ATF_REQUIRE_EQ_MSG(*word(p, n, pgsz / sizeof(uint64_t) - 1),
		    value(n, ~salt), "%s: end of page %zu", what, n);
	}
}

static sigjmp_buf env;

static void
handler(int sig)
{

	siglongjmp(env, sig);
}

static bool
faults(char *p, bool write)
{
	volatile char *vp = p;
	struct sigaction sa = { .sa_handler = handler }, osa, osb;
	bool got;

	sigemptyset(&sa.sa_mask);
	ATF_REQUIRE_EQ(sigaction(SIGSEGV, &sa, &osa), 0);
	ATF_REQUIRE_EQ(sigaction(SIGBUS, &sa, &osb), 0);
	if (sigsetjmp(env, 1) == 0) {
		if (write)
			*vp = *vp;
		else
			(void)*vp;
		got = false;
	} else
		got = true;
	ATF_REQUIRE_EQ(sigaction(SIGSEGV, &osa, NULL), 0);
	ATF_REQUIRE_EQ(sigaction(SIGBUS, &osb, NULL), 0);
	return got;
}

ATF_TC(unmap_part);
ATF_TC_HEAD(unmap_part, tc)
{
	atf_tc_set_md_var(tc, "descr", "munmap(2) of one page in each block");
}
ATF_TC_BODY(unmap_part, tc)
{
	char *p = filled(1);
	const size_t per = LARGE / pgsz, all = LEN / pgsz;

	for (size_t b = 0; b < all / per; b++) {
		const size_t n = b * per + b * 31 % per;

		ATF_REQUIRE_EQ(munmap(p + n * pgsz, pgsz), 0);
		ATF_REQUIRE_MSG(faults(p + n * pgsz, false),
		    "page %zu is still there", n);
		check(p, b * per, n, 1, "before the hole");
		check(p, n + 1, (b + 1) * per, 1, "after the hole");
	}
}

ATF_TC(unmap_blocks);
ATF_TC_HEAD(unmap_blocks, tc)
{
	atf_tc_set_md_var(tc, "descr", "munmap(2) across blocks, then again");
}
ATF_TC_BODY(unmap_blocks, tc)
{

	for (int i = 0; i < 20; i++) {
		char *p = filled((uint64_t)i);
		const size_t per = LARGE / pgsz, all = LEN / pgsz;

		ATF_REQUIRE_EQ(munmap(p + LARGE / 2, 9 * LARGE), 0);
		check(p, 0, per / 2, (uint64_t)i, "start");
		check(p, per / 2 + 9 * per, all, (uint64_t)i, "end");
		ATF_REQUIRE_EQ(munmap(p, LEN), 0);
	}
}

ATF_TC(protect);
ATF_TC_HEAD(protect, tc)
{
	atf_tc_set_md_var(tc, "descr", "mprotect(2) of parts of blocks");
}
ATF_TC_BODY(protect, tc)
{
	char *p = filled(2);
	const size_t per = LARGE / pgsz, all = LEN / pgsz;

	for (size_t b = 0; b < all / per; b++) {
		const size_t n = b * per + 7;

		ATF_REQUIRE_EQ(mprotect(p + n * pgsz, pgsz, PROT_READ), 0);
		ATF_REQUIRE(faults(p + n * pgsz, true));
		ATF_REQUIRE(!faults(p + n * pgsz, false));
		ATF_REQUIRE(!faults(p + (n - 1) * pgsz, true));
		ATF_REQUIRE(!faults(p + (n + 1) * pgsz, true));
		ATF_REQUIRE_EQ(mprotect(p + (n + 9) * pgsz, pgsz, PROT_NONE),
		    0);
		ATF_REQUIRE(faults(p + (n + 9) * pgsz, false));
		ATF_REQUIRE_EQ(mprotect(p + b * LARGE, LARGE,
		    PROT_READ | PROT_WRITE), 0);
	}
	check(p, 0, all, 2, "after");
}

ATF_TC(fork_and_write);
ATF_TC_HEAD(fork_and_write, tc)
{
	atf_tc_set_md_var(tc, "descr", "Parent and child write their own");
}
ATF_TC_BODY(fork_and_write, tc)
{
	char *p = filled(3);
	const size_t all = LEN / pgsz;
	int fd[2], st;
	char c;
	pid_t pid;

	ATF_REQUIRE_EQ(pipe(fd), 0);
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		(void)close(fd[1]);
		if (read(fd[0], &c, 1) != 0)
			_exit(1);
		/* The parent has written every third page. */
		for (size_t n = 0; n < all; n++) {
			if (*word(p, n, 0) != value(n, 3))
				_exit(2);
			*word(p, n, 1) = 77;
		}
		_exit(0);
	}
	(void)close(fd[0]);
	for (size_t n = 0; n < all; n += 3)
		*word(p, n, 0) = 5;
	(void)close(fd[1]);
	ATF_REQUIRE_EQ(waitpid(pid, &st, 0), pid);
	ATF_REQUIRE_MSG(WIFEXITED(st) && WEXITSTATUS(st) == 0, "status %#x",
	    st);
	for (size_t n = 0; n < all; n++) {
		ATF_REQUIRE_EQ(*word(p, n, 0), n % 3 == 0 ? 5 : value(n, 3));
		ATF_REQUIRE_EQ(*word(p, n, 1), 0);
	}
}

ATF_TC(wire);
ATF_TC_HEAD(wire, tc)
{
	atf_tc_set_md_var(tc, "descr", "mlock(2) of a page in a block");
}
ATF_TC_BODY(wire, tc)
{
	char *p = filled(4);

	for (size_t off = 3 * pgsz; off < LEN; off += LARGE) {
		ATF_REQUIRE_EQ(mlock(p + off, pgsz), 0);
		ATF_REQUIRE_EQ(munlock(p + off, pgsz), 0);
	}
	check(p, 0, LEN / pgsz, 4, "after");
}

ATF_TC(give_back);
ATF_TC_HEAD(give_back, tc)
{
	atf_tc_set_md_var(tc, "descr", "MADV_FREE of parts, then used again");
}
ATF_TC_BODY(give_back, tc)
{
	char *p = filled(5);
	const size_t all = LEN / pgsz;

	for (size_t n = 5; n + 3 < all; n += 200)
		ATF_REQUIRE_EQ(madvise(p + n * pgsz, 3 * pgsz, MADV_FREE), 0);
	for (size_t n = 5; n + 3 < all; n += 200) {
		for (size_t i = n; i < n + 3; i++) {
			*word(p, i, 0) = value(i, 5);
			*word(p, i, pgsz / sizeof(uint64_t) - 1) =
			    value(i, ~(uint64_t)5);
		}
	}
	check(p, 0, all, 5, "after");
}

#define	NTHREADS	4

static char *shared;
static _Atomic bool stop;

/* Each has words of its own in every page, and counts up in them. */
static void *
counter(void *arg)
{
	const size_t me = (size_t)(uintptr_t)arg, all = LEN / pgsz;
	uint64_t round = 0;

	while (!stop) {
		for (size_t n = 0; n < all; n++) {
			uint64_t *w = word(shared, n, 8 + me);

			if (*w != round)
				return (void *)(uintptr_t)(n + 1);
			*w = round + 1;
		}
		round++;
	}
	return NULL;
}

ATF_TC(threads);
ATF_TC_HEAD(threads, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "No write is lost while others split the blocks");
}
ATF_TC_BODY(threads, tc)
{
	pthread_t t[NTHREADS];
	void *res;

	for (int i = 0; i < 20; i++) {
		shared = filled(6);
		stop = false;
		for (size_t j = 0; j < NTHREADS; j++)
			ATF_REQUIRE_EQ(pthread_create(&t[j], NULL, counter,
			    (void *)(uintptr_t)j), 0);
		for (size_t off = 0; off < LEN; off += LARGE) {
			const size_t at = off + (off / LARGE * 37 % 512) * pgsz;

			/* The first splits, and nobody's access changes. */
			ATF_REQUIRE_EQ(mlock(shared + at, pgsz), 0);
			ATF_REQUIRE_EQ(munlock(shared + at, pgsz), 0);
			(void)usleep(200);
		}
		stop = true;
		for (size_t j = 0; j < NTHREADS; j++) {
			ATF_REQUIRE_EQ(pthread_join(t[j], &res), 0);
			ATF_REQUIRE_EQ_MSG(res, NULL,
			    "a write to page %zu was lost",
			    (size_t)(uintptr_t)res - 1);
		}
		check(shared, 0, LEN / pgsz, 6, "after");
		ATF_REQUIRE_EQ(munmap(shared, LEN), 0);
	}
}

static pthread_barrier_t barrier;

/* Touch every NTHREADS-th page of each block at once with the others. */
static void *
toucher(void *arg)
{
	const size_t me = (size_t)(uintptr_t)arg;

	for (size_t off = 0; off < LEN; off += LARGE) {
		(void)pthread_barrier_wait(&barrier);
		for (size_t n = me; n < LARGE / pgsz; n += NTHREADS) {
			uint64_t *w = word(shared + off, n, me);

			if (*w != 0)
				return (void *)(uintptr_t)(off / pgsz + n + 1);
			*w = value(off / pgsz + n, me);
		}
	}
	return NULL;
}

ATF_TC(same_block);
ATF_TC_HEAD(same_block, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Threads that touch a new block at once all get the same one");
}
ATF_TC_BODY(same_block, tc)
{
	pthread_t t[NTHREADS];
	void *res;
	char *p;

	pgsz = (size_t)sysconf(_SC_PAGESIZE);
	ATF_REQUIRE_EQ(pthread_barrier_init(&barrier, NULL, NTHREADS), 0);
	for (int i = 0; i < 20; i++) {
		p = mmap(NULL, LEN + LARGE, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		ATF_REQUIRE(p != MAP_FAILED);
		shared = (char *)(((uintptr_t)p + LARGE - 1) & ~(LARGE - 1));
		/* EINVAL is for machines without large pages. */
		ATF_REQUIRE(madvise(shared, LEN, MADV_HUGEPAGE) == 0 ||
		    errno == EINVAL);
		for (size_t j = 0; j < NTHREADS; j++)
			ATF_REQUIRE_EQ(pthread_create(&t[j], NULL, toucher,
			    (void *)(uintptr_t)j), 0);
		for (size_t j = 0; j < NTHREADS; j++) {
			ATF_REQUIRE_EQ(pthread_join(t[j], &res), 0);
			ATF_REQUIRE_EQ_MSG(res, NULL, "page %zu is not zero",
			    (size_t)(uintptr_t)res - 1);
		}
		for (size_t n = 0; n < LEN / pgsz; n++) {
			const size_t j = n % (LARGE / pgsz) % NTHREADS;

			ATF_REQUIRE_EQ_MSG(*word(shared, n, j), value(n, j),
			    "a write to page %zu was lost", n);
		}
		ATF_REQUIRE_EQ(munmap(p, LEN + LARGE), 0);
	}
}

/* How many faults it takes to touch the pages, from the last to the first. */
static long
backwards(char *p, size_t len)
{
	struct rusage a, b;

	ATF_REQUIRE_EQ(getrusage(RUSAGE_SELF, &a), 0);
	for (size_t n = len / pgsz; n-- > 0;)
		*word(p, n, 1) = n;
	ATF_REQUIRE_EQ(getrusage(RUSAGE_SELF, &b), 0);
	for (size_t n = 0; n < len / pgsz; n++)
		ATF_REQUIRE_EQ(*word(p, n, 1), n);
	return b.ru_minflt - a.ru_minflt;
}

ATF_TC(aligned);
ATF_TC_HEAD(aligned, tc)
{
	atf_tc_set_md_var(tc, "descr", "Memory that is a multiple of a large "
	    "page begins where a large page can");
}
ATF_TC_BODY(aligned, tc)
{
	size_t sz;
	void *p, *q;
	int large;

	sz = sizeof(large);
	if (sysctlbyname("vm.large_pages", &large, &sz, NULL, 0) != 0)
		atf_tc_skip("no large pages on this machine");
	if (large == 0)
		atf_tc_skip("large pages are switched off");
	pgsz = (size_t)sysconf(_SC_PAGESIZE);

	for (size_t i = 1; i < 5; i++) {
		/* Something of another size, to get off the boundary. */
		p = mmap(NULL, i * pgsz, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		ATF_REQUIRE(p != MAP_FAILED);
		q = mmap(NULL, i * LARGE, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		ATF_REQUIRE(q != MAP_FAILED);
		ATF_CHECK_MSG(((uintptr_t)q & (LARGE - 1)) == 0,
		    "%zu large pages at %p", i, q);
	}

	/* An address that is asked for and free is still taken. */
	ATF_REQUIRE_EQ(munmap(q, 4 * LARGE), 0);
	p = mmap((char *)q + pgsz, LARGE, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE | MAP_TRYFIXED, -1, 0);
	ATF_CHECK_EQ(p, (void *)((char *)q + pgsz));
}

ATF_TC(advice);
ATF_TC_HEAD(advice, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "madvise(2) with MADV_HUGEPAGE and MADV_NOHUGEPAGE");
}
ATF_TC_BODY(advice, tc)
{
	const size_t len = 4 * LARGE;
	size_t sz;
	char *p, *q;
	long with, without, child;
	int large, status;
	pid_t pid;

	pgsz = (size_t)sysconf(_SC_PAGESIZE);
	p = mmap(NULL, 3 * len, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	q = (char *)roundup2((uintptr_t)p, LARGE);

	/* The advice is taken whether or not there are large pages. */
	ATF_REQUIRE_EQ(madvise(q, len, MADV_HUGEPAGE), 0);
	ATF_REQUIRE_EQ(madvise(q + len, len, MADV_NOHUGEPAGE), 0);

	sz = sizeof(large);
	if (sysctlbyname("vm.large_pages", &large, &sz, NULL, 0) != 0)
		atf_tc_skip("no large pages on this machine");
	if (large == 0)
		atf_tc_skip("large pages are switched off");

	/* It goes to a child, for the memory that is not there yet. */
	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		child = backwards(q, LARGE);
		_exit(child <= 8 ? 0 : 1);
	}
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "the child has no large page");

	with = backwards(q, len);
	without = backwards(q + len, len);
	printf("faults: %ld with large pages, %ld without\n", with, without);
	ATF_CHECK_MSG(with <= 4 * 8, "%ld faults for 4 large pages", with);
	ATF_CHECK_MSG(without >= 4 * 16, "%ld faults without", without);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, unmap_part);
	ATF_TP_ADD_TC(tp, unmap_blocks);
	ATF_TP_ADD_TC(tp, protect);
	ATF_TP_ADD_TC(tp, fork_and_write);
	ATF_TP_ADD_TC(tp, wire);
	ATF_TP_ADD_TC(tp, give_back);
	ATF_TP_ADD_TC(tp, threads);
	ATF_TP_ADD_TC(tp, same_block);
	ATF_TP_ADD_TC(tp, aligned);
	ATF_TP_ADD_TC(tp, advice);

	return atf_no_error();
}
