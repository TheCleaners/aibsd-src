/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Thread-local variables with more alignment than malloc() gives, in the
 * first thread and in others.  t_tls_align and t_tls_align_large are
 * static programs, where libc places the TLS block; t_tls_align_dynamic
 * is not, and ld.elf_so does.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/resource.h>
#include <sys/tls.h>

#include <atf-c.h>
#include <pthread.h>
#include <stdalign.h>
#include <stdint.h>
#include <string.h>

#include "h_macros.h"

#ifdef __HAVE_NO___THREAD
#define	__thread
#endif

/*
 * libc has thread-local variables of its own.  With them and this alignment
 * the TLS block of a static program is one that malloc() aligns less.
 */
#define	LINE	2048

static __thread int small = 0x1234;
static __thread alignas(LINE) char line[64] = "a cache line";
#ifdef LARGE	/* the alignment of these; without, the block is small */
static __thread alignas(LARGE) char large[LARGE] = "large";
static __thread char zero[3 * LARGE];
#endif
static __thread int last;

/* The compiler knows the alignment, so hide where the address is from. */
static uintptr_t
address(const volatile void *p)
{

	__asm volatile("" : "+r"(p));
	return (uintptr_t)p;
}

/*
 * Check the variables, and leave something behind for the next thread to
 * trip over.
 */
static void *
check(void *arg)
{

	ATF_CHECK_EQ_MSG(address(line) % LINE, 0, "line is at %#jx",
	    (uintmax_t)address(line));
	ATF_CHECK_EQ(small, 0x1234);
	ATF_CHECK_STREQ(line, "a cache line");
	ATF_CHECK_EQ(last, 0);
#ifdef LARGE
	ATF_CHECK_EQ_MSG(address(large) % LARGE, 0, "large is at %#jx",
	    (uintmax_t)address(large));
	ATF_CHECK_STREQ(large, "large");
	for (unsigned i = 0; i < sizeof(zero); i++) {
		if (zero[i] != 0) {
			atf_tc_fail_nonfatal("zero[%u] is %d", i, zero[i]);
			break;
		}
	}
	memset(large, 0xff, sizeof(large));
	memset(zero, 0xff, sizeof(zero));
#endif

	small = 0;
	memset(line, 0xff, sizeof(line));
	last = -1;
	return NULL;
}

ATF_TC(alignment);
ATF_TC_HEAD(alignment, tc)
{

	atf_tc_set_md_var(tc, "descr", "Thread-local variables have their "
	    "alignment and their first value in every thread");
}
ATF_TC_BODY(alignment, tc)
{
	pthread_t t[8];
	unsigned i, n;

#ifdef __HAVE_NO___THREAD
	atf_tc_skip("no TLS support on this platform");
#endif

	check(NULL);
	for (n = 0; n < 4; n++) {
		for (i = 0; i < __arraycount(t); i++)
			RZ(pthread_create(&t[i], NULL, check, NULL));
		for (i = 0; i < __arraycount(t); i++)
			RZ(pthread_join(t[i], NULL));
	}
}

#ifdef LARGE
static void *
touch(void *arg)
{

	memset(zero, 1, sizeof(zero));
	__insn_barrier();
	return arg;
}

static long
run_threads(unsigned n)
{
	struct rusage ru;
	pthread_t t;

	while (n-- != 0) {
		RZ(pthread_create(&t, NULL, touch, NULL));
		RZ(pthread_join(t, NULL));
	}
	RL(getrusage(RUSAGE_SELF, &ru));
	return ru.ru_maxrss;
}

ATF_TC(freed);
ATF_TC_HEAD(freed, tc)
{

	atf_tc_set_md_var(tc, "descr", "The memory of the thread-local "
	    "variables is freed when a thread is gone");
}
ATF_TC_BODY(freed, tc)
{
	const unsigned n = 8192;
	const long all = n * (sizeof(zero) / 1024);
	long before, after;

#ifdef __HAVE_NO___THREAD
	atf_tc_skip("no TLS support on this platform");
#endif

	before = run_threads(256);
	after = run_threads(n);
	ATF_CHECK_MSG(after - before < all / 4, "%u threads took %ld KB, "
	    "their variables %ld KB", n, after - before, all);
}
#endif

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, alignment);
#ifdef LARGE
	ATF_TP_ADD_TC(tp, freed);
#endif
	return atf_no_error();
}
