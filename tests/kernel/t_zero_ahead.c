/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Fresh memory that is filled in order comes several pages with a fault, and
 * memory that is used here and there does not grow by that.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define	PAGES	4096

static size_t page;

static unsigned char *
fresh(size_t n)
{
	unsigned char *p;

	page = (size_t)sysconf(_SC_PAGESIZE);
	p = mmap(NULL, n * page, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	ATF_REQUIRE_MSG(p != MAP_FAILED, "mmap: %s", strerror(errno));
	return p;
}

static long
faults(void)
{
	struct rusage ru;

	ATF_REQUIRE_EQ(getrusage(RUSAGE_SELF, &ru), 0);
	return ru.ru_minflt;
}

static size_t
resident(void *p, size_t n)
{
	size_t i, sum = 0;
	char *v;

	ATF_REQUIRE((v = malloc(n)) != NULL);
	ATF_REQUIRE_EQ_MSG(mincore(p, n * page, v), 0, "%s", strerror(errno));
	for (i = 0; i < n; i++)
		sum += v[i] != 0;
	free(v);
	return sum;
}

ATF_TC(in_order);
ATF_TC_HEAD(in_order, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "memory filled in order needs far less than one fault per page");
}
ATF_TC_BODY(in_order, tc)
{
	unsigned char *p = fresh(PAGES);
	long before, n;
	size_t i;

	before = faults();
	for (i = 0; i < PAGES * page; i += 64)
		p[i]++;
	n = faults() - before;
	printf("%ld faults for %d pages\n", n, PAGES);
	ATF_CHECK_MSG(n < PAGES / 4, "%ld faults for %d pages", n, PAGES);
	for (i = 0; i < PAGES * page; i++)
		if (p[i] != (i % 64 == 0))
			atf_tc_fail("byte %zu is %u", i, p[i]);
}

/*
 * Touch one page of each group of pages, after a part that was filled.
 */
static void
scattered(size_t stride)
{
	const size_t filled = 64;
	unsigned char *p = fresh(PAGES);
	size_t i, touched = filled, there;

	memset(p, 1, filled * page);
	for (i = filled; i < PAGES; i += stride) {
		p[i * page] = 1;
		touched++;
	}
	there = resident(p, PAGES);
	printf("stride %zu: %zu pages touched, %zu there\n", stride, touched,
	    there);
	ATF_CHECK(there >= touched);
	ATF_CHECK_MSG(there <= touched + touched / 8 + 16,
	    "stride %zu: %zu pages touched, but %zu there", stride, touched,
	    there);
	ATF_REQUIRE_EQ(munmap(p, PAGES * page), 0);
}

ATF_TC(here_and_there);
ATF_TC_HEAD(here_and_there, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "memory used here and there takes no more pages than that");
}
ATF_TC_BODY(here_and_there, tc)
{

	scattered(2);
	scattered(3);
	scattered(15);
	scattered(16);
	scattered(17);
	scattered(64);
}

ATF_TC(random_advice);
ATF_TC_HEAD(random_advice, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "with MADV_RANDOM only what is touched is there");
}
ATF_TC_BODY(random_advice, tc)
{
	unsigned char *p = fresh(PAGES);

	ATF_REQUIRE_EQ(madvise(p, PAGES * page, MADV_RANDOM), 0);
	memset(p, 1, PAGES / 2 * page);
	ATF_CHECK_EQ(resident(p, PAGES), PAGES / 2);
}

ATF_TC(end);
ATF_TC_HEAD(end, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "it ends with the mapping, and at pages that are there already");
}
ATF_TC_BODY(end, tc)
{
	unsigned char *p = fresh(96);
	size_t i;

	/* A hole, another protection, and one page with something in it. */
	ATF_REQUIRE_EQ(munmap(p + 40 * page, page), 0);
	ATF_REQUIRE_EQ(mprotect(p + 70 * page, 26 * page, PROT_NONE), 0);
	p[20 * page] = 7;
	memset(p, 1, 20 * page);
	ATF_CHECK_EQ(p[20 * page], 7);
	for (i = 21 * page; i < 40 * page; i++)
		if (p[i] != 0)
			atf_tc_fail("byte %zu is %u", i, p[i]);
	memset(p + 41 * page, 1, 29 * page);
	ATF_CHECK_EQ(resident(p + 70 * page, 26), 0);
	ATF_CHECK_ERRNO(ENOMEM, mincore(p + 40 * page, page,
	    (char[1]){ 0 }) == -1);
}

ATF_TC(fork_and_fill);
ATF_TC_HEAD(fork_and_fill, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "parent and child fill the rest of a half filled mapping apart");
}
ATF_TC_BODY(fork_and_fill, tc)
{
	unsigned char *p = fresh(PAGES);
	int status, round;
	size_t i;
	pid_t pid;

	memset(p, 1, PAGES / 2 * page);
	pid = fork();
	ATF_REQUIRE(pid != -1);
	round = pid == 0 ? 2 : 3;
	for (i = PAGES / 2 * page; i < PAGES * page; i++) {
		if (p[i] != 0) {
			if (pid == 0)
				_exit(1);
			atf_tc_fail("byte %zu is %u", i, p[i]);
		}
		p[i] = (unsigned char)round;
	}
	for (i = 0; i < PAGES * page; i += 512)
		if (p[i] != (i < PAGES / 2 * page ? 1 : round)) {
			if (pid == 0)
				_exit(2);
			atf_tc_fail("byte %zu is %u later", i, p[i]);
		}
	if (pid == 0)
		_exit(0);
	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	ATF_CHECK_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "the child ended with %#x", status);
}

/*
 * Threads that each fill a few pages, then skip those of the others: what
 * one is given ahead another is about to touch.
 */
#define	THREADS	8
#define	GROUP	5	/* pages */

struct filler {
	unsigned char *p;
	unsigned int me;
	size_t bad;
};

static void *
filler(void *arg)
{
	struct filler *f = arg;
	size_t i, j, k;

	for (i = f->me * GROUP; i + GROUP <= PAGES; i += THREADS * GROUP)
		for (j = i; j < i + GROUP; j++)
			for (k = 0; k < page; k += 64) {
				if (f->p[j * page + k] != 0)
					f->bad++;
				f->p[j * page + k] = (unsigned char)(f->me + 1);
			}
	return NULL;
}

ATF_TC(threads);
ATF_TC_HEAD(threads, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "threads that fill memory next to each other lose nothing");
}
ATF_TC_BODY(threads, tc)
{
	struct filler f[THREADS];
	pthread_t t[THREADS];
	unsigned char *p;
	size_t i, k;
	unsigned int n, round;

	for (round = 0; round < 50; round++) {
		p = fresh(PAGES);
		for (n = 0; n < THREADS; n++) {
			f[n] = (struct filler){ .p = p, .me = n };
			ATF_REQUIRE_EQ(pthread_create(&t[n], NULL, filler,
			    &f[n]), 0);
		}
		for (n = 0; n < THREADS; n++) {
			ATF_REQUIRE_EQ(pthread_join(t[n], NULL), 0);
			ATF_CHECK_EQ_MSG(f[n].bad, 0, "round %u, thread %u: "
			    "%zu places were not zero", round, n, f[n].bad);
		}
		for (i = 0; i + THREADS * GROUP <= PAGES; i++)
			for (k = 0; k < page; k += 64)
				if (p[i * page + k] !=
				    i / GROUP % THREADS + 1)
					atf_tc_fail("round %u, page %zu, byte "
					    "%zu is %u", round, i, k,
					    p[i * page + k]);
		ATF_REQUIRE_EQ(munmap(p, PAGES * page), 0);
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, in_order);
	ATF_TP_ADD_TC(tp, here_and_there);
	ATF_TP_ADD_TC(tp, random_advice);
	ATF_TP_ADD_TC(tp, end);
	ATF_TP_ADD_TC(tp, fork_and_fill);
	ATF_TP_ADD_TC(tp, threads);
	return atf_no_error();
}
