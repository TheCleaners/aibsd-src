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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * libc's generic atomic helpers (__atomic_load, __atomic_store,
 * __atomic_exchange, __atomic_compare_exchange): what the compilers
 * call for an object of a size they have no sized helper for, or
 * aligned to less than its size.
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#ifdef __clang__
#pragma clang diagnostic ignored "-Watomic-alignment"
#endif
/* The test takes the address of a packed member on purpose. */
#pragma GCC diagnostic ignored "-Waddress-of-packed-member"

/* Larger than any sized helper. */
struct big {
	uint32_t w[6];
};

/*
 * Eight bytes aligned to four, as a uint64_t is in i386's ABI.  The
 * address of the packed member is a plain uint64_t pointer: clang
 * keeps the member's alignment and calls the helpers, GCC assumes 8
 * and may inline an instruction that faults on a strict-alignment CPU.
 * So the tests on it call the helpers by their symbols, as both
 * compilers do for an object they cannot prove aligned.
 */
struct __packed odd {
	uint32_t pad;
	uint64_t v;
};

void	lib_load(size_t, void *, void *, int) __asm("__atomic_load");
void	lib_store(size_t, void *, void *, int) __asm("__atomic_store");
void	lib_exchange(size_t, void *, void *, void *, int)
	    __asm("__atomic_exchange");
bool	lib_cmpxchg(size_t, void *, void *, void *, int, int)
	    __asm("__atomic_compare_exchange");

#define	ODD_LOAD(out, mo)	lib_load(8, &odd.v, (out), (mo))
#define	ODD_STORE(in, mo)	lib_store(8, &odd.v, (in), (mo))
#define	ODD_EXCHANGE(in, out, mo) lib_exchange(8, &odd.v, (in), (out), (mo))
#define	ODD_CMPXCHG(exp, des, mos, mof)					\
	lib_cmpxchg(8, &odd.v, (exp), (des), (mos), (mof))

static struct big big;
static struct odd odd __aligned(8);

static struct big
fill(uint32_t x)
{
	struct big b;
	size_t i;

	for (i = 0; i < __arraycount(b.w); i++)
		b.w[i] = x;
	return b;
}

ATF_TC(big);
ATF_TC_HEAD(big, tc)
{
	atf_tc_set_md_var(tc, "descr", "load, store, exchange and "
	    "compare-exchange of a 24-byte object");
}
ATF_TC_BODY(big, tc)
{
	struct big a = fill(1), b = fill(2), r, e;

	__atomic_store(&big, &a, __ATOMIC_SEQ_CST);
	__atomic_load(&big, &r, __ATOMIC_SEQ_CST);
	ATF_CHECK(memcmp(&r, &a, sizeof(r)) == 0);
	__atomic_exchange(&big, &b, &r, __ATOMIC_SEQ_CST);
	ATF_CHECK(memcmp(&r, &a, sizeof(r)) == 0);
	e = a;
	ATF_CHECK(!__atomic_compare_exchange(&big, &e, &a, false,
	    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
	ATF_CHECK(memcmp(&e, &b, sizeof(e)) == 0);
	ATF_CHECK(__atomic_compare_exchange(&big, &e, &a, false,
	    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
	__atomic_load(&big, &r, __ATOMIC_SEQ_CST);
	ATF_CHECK(memcmp(&r, &a, sizeof(r)) == 0);
}

#define	A	UINT64_C(0x123456789abcdef0)
#define	B	UINT64_C(0x0f0f0f0ff0f0f0f0)

ATF_TC(misaligned);
ATF_TC_HEAD(misaligned, tc)
{
	atf_tc_set_md_var(tc, "descr", "load, store, exchange and "
	    "compare-exchange of 8 bytes aligned to 4");
}
ATF_TC_BODY(misaligned, tc)
{
	uint64_t a = A, b = B, r, e;

	ODD_STORE(&a, __ATOMIC_SEQ_CST);
	ODD_LOAD(&r, __ATOMIC_SEQ_CST);
	ATF_CHECK_EQ(r, A);
	ODD_EXCHANGE(&b, &r, __ATOMIC_SEQ_CST);
	ATF_CHECK_EQ(r, A);
	e = A;
	ATF_CHECK(!ODD_CMPXCHG(&e, &a,
	    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
	ATF_CHECK_EQ(e, B);
	ATF_CHECK(ODD_CMPXCHG(&e, &a,
	    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
	ATF_CHECK_EQ(odd.v, A);
}

#define	NTHREADS	4
#define	NITER		100000

static volatile bool torn;

/* Add one to every word at once; check every load is whole. */
static void *
add_big(void *arg)
{
	struct big o, n;
	size_t i, k;

	for (k = 0; k < NITER; k++) {
		__atomic_load(&big, &o, __ATOMIC_RELAXED);
		do {
			for (i = 1; i < __arraycount(o.w); i++)
				if (o.w[i] != o.w[0])
					torn = true;
			n = fill(o.w[0] + 1);
		} while (!__atomic_compare_exchange(&big, &o, &n, false,
		    __ATOMIC_SEQ_CST, __ATOMIC_RELAXED));
	}
	return arg;
}

/* Add one to both halves at once. */
static void *
add_odd(void *arg)
{
	uint64_t o, n;
	size_t k;

	for (k = 0; k < NITER; k++) {
		ODD_LOAD(&o, __ATOMIC_RELAXED);
		do {
			if ((uint32_t)o != (uint32_t)(o >> 32))
				torn = true;
			n = o + UINT64_C(0x100000001);
		} while (!ODD_CMPXCHG(&o, &n,
		    __ATOMIC_SEQ_CST, __ATOMIC_RELAXED));
	}
	return arg;
}

static void
race(void *(*fn)(void *))
{
	pthread_t t[NTHREADS];
	size_t i;

	for (i = 0; i < NTHREADS; i++)
		ATF_REQUIRE(pthread_create(&t[i], NULL, fn, NULL) == 0);
	for (i = 0; i < NTHREADS; i++)
		ATF_REQUIRE(pthread_join(t[i], NULL) == 0);
}

ATF_TC(race_big);
ATF_TC_HEAD(race_big, tc)
{
	atf_tc_set_md_var(tc, "descr", "threads racing compare-exchange "
	    "loops on a 24-byte object lose no update and see none torn");
}
ATF_TC_BODY(race_big, tc)
{
	struct big z = fill(0), r;
	size_t i;

	__atomic_store(&big, &z, __ATOMIC_SEQ_CST);
	race(add_big);
	__atomic_load(&big, &r, __ATOMIC_SEQ_CST);
	for (i = 0; i < __arraycount(r.w); i++)
		ATF_CHECK_EQ(r.w[i], NTHREADS * NITER);
	ATF_CHECK(!torn);
}

ATF_TC(race_misaligned);
ATF_TC_HEAD(race_misaligned, tc)
{
	atf_tc_set_md_var(tc, "descr", "threads racing compare-exchange "
	    "loops on 8 bytes aligned to 4 lose no update and see none torn");
}
ATF_TC_BODY(race_misaligned, tc)
{
	uint64_t z = 0, r;

	ODD_STORE(&z, __ATOMIC_SEQ_CST);
	race(add_odd);
	ODD_LOAD(&r, __ATOMIC_SEQ_CST);
	ATF_CHECK_EQ(r, (uint64_t)NTHREADS * NITER * UINT64_C(0x100000001));
	ATF_CHECK(!torn);
}

#if defined(__i386__) || defined(__x86_64__)
/*
 * The sized path, as GCC takes it for the same field: it calls the sized
 * helpers by size alone, whatever the alignment.
 */
typedef uint64_t u64a_t __aligned(8);

static void *
add_odd_sized(void *arg)
{
	size_t k;

	for (k = 0; k < NITER; k++)
		__atomic_fetch_add((volatile u64a_t *)(void *)&odd.v,
		    UINT64_C(0x100000001), __ATOMIC_SEQ_CST);
	return arg;
}

ATF_TC(race_mixed);
ATF_TC_HEAD(race_mixed, tc)
{
	atf_tc_set_md_var(tc, "descr", "the generic helpers and the sized "
	    "ones exclude each other on 8 bytes aligned to 4");
}
ATF_TC_BODY(race_mixed, tc)
{
	pthread_t t[NTHREADS];
	uint64_t z = 0, r;
	size_t i;

	ODD_STORE(&z, __ATOMIC_SEQ_CST);
	for (i = 0; i < NTHREADS; i++)
		ATF_REQUIRE(pthread_create(&t[i], NULL,
		    i % 2 ? add_odd_sized : add_odd, NULL) == 0);
	for (i = 0; i < NTHREADS; i++)
		ATF_REQUIRE(pthread_join(t[i], NULL) == 0);
	ODD_LOAD(&r, __ATOMIC_SEQ_CST);
	ATF_CHECK_EQ(r, (uint64_t)NTHREADS * NITER * UINT64_C(0x100000001));
	ATF_CHECK(!torn);
}
#endif

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, big);
	ATF_TP_ADD_TC(tp, misaligned);
	ATF_TP_ADD_TC(tp, race_big);
	ATF_TP_ADD_TC(tp, race_misaligned);
#if defined(__i386__) || defined(__x86_64__)
	ATF_TP_ADD_TC(tp, race_mixed);
#endif
	return atf_no_error();
}
