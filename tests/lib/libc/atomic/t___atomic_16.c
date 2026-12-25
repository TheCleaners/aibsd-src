/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Atomic objects of 16 bytes, two pointers for instance: the compilers
 * call libc for them (GCC always, clang where the CPU it compiles for may
 * lack the instruction).  And __atomic_is_lock_free().
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __x86_64__
#include <cpuid.h>
#endif

#include "h_macros.h"

#ifdef __clang__
#pragma clang diagnostic ignored "-Watomic-alignment"
#endif

bool	lib_is_lock_free(size_t, const volatile void *)
	    __asm("__atomic_is_lock_free");

ATF_TC(lock_free);
ATF_TC_HEAD(lock_free, tc)
{

	atf_tc_set_md_var(tc, "descr", "__atomic_is_lock_free by size and "
	    "alignment");
}
ATF_TC_BODY(lock_free, tc)
{
	static char buf[64] __aligned(16);
	bool free16 = false;

	ATF_CHECK_EQ(lib_is_lock_free(1, NULL),
	    __atomic_always_lock_free(1, 0));
	ATF_CHECK_EQ(lib_is_lock_free(4, NULL),
	    __atomic_always_lock_free(4, 0));
	if (__atomic_always_lock_free(8, 0))
		ATF_CHECK(lib_is_lock_free(8, NULL));
	ATF_CHECK(!lib_is_lock_free(3, buf));
	ATF_CHECK(!lib_is_lock_free(24, buf));
	ATF_CHECK(!lib_is_lock_free(16, buf + 8));

#ifdef __x86_64__
	unsigned int eax, ebx, ecx, edx;

	ATF_REQUIRE(__get_cpuid(1, &eax, &ebx, &ecx, &edx));
	free16 = (ecx & bit_CMPXCHG16B) != 0;
#elif defined(__aarch64__)
	free16 = true;
#endif
	ATF_CHECK_EQ(lib_is_lock_free(16, buf), free16);
	ATF_CHECK_EQ(lib_is_lock_free(16, NULL), free16);
}

#ifdef __SIZEOF_INT128__

typedef __uint128_t	u128;

/* The functions themselves, whatever the compiler puts inline. */
u128	lib_load(const volatile void *, int) __asm("__atomic_load_16");
void	lib_store(volatile void *, u128, int) __asm("__atomic_store_16");
u128	lib_exchange(volatile void *, u128, int)
	    __asm("__atomic_exchange_16");
bool	lib_cmpxchg(volatile void *, void *, u128, int, int)
	    __asm("__atomic_compare_exchange_16");
void	gen_load(size_t, const volatile void *, void *, int)
	    __asm("__atomic_load");
void	gen_store(size_t, volatile void *, void *, int)
	    __asm("__atomic_store");
bool	gen_cmpxchg(size_t, volatile void *, void *, void *, int, int)
	    __asm("__atomic_compare_exchange");

#define	OP(name)							\
u128	lib_fetch_##name(volatile void *, u128, int)			\
	    __asm("__atomic_fetch_" #name "_16");			\
u128	lib_##name##_fetch(volatile void *, u128, int)			\
	    __asm("__atomic_" #name "_fetch_16")
OP(add); OP(sub); OP(and); OP(or); OP(xor); OP(nand);

#define	U128(hi, lo)	((u128)(hi) << 64 | (u128)(lo))
#define	SC		__ATOMIC_SEQ_CST

struct pair {
	void	*p, *q;
};

ATF_TC(ops);
ATF_TC_HEAD(ops, tc)
{

	atf_tc_set_md_var(tc, "descr", "each operation, by one thread");
}
ATF_TC_BODY(ops, tc)
{
	const u128 a = U128(0x0123456789abcdefULL, 0xfffffffffffffff0ULL);
	const u128 b = U128(0xf0f0f0f00f0f0f0fULL, 0x00000000000000ffULL);
	static u128 v;
	u128 e;

	lib_store(&v, a, __ATOMIC_RELEASE);
	ATF_CHECK(v == a);
	ATF_CHECK(lib_load(&v, __ATOMIC_ACQUIRE) == a);
	ATF_CHECK(lib_exchange(&v, b, SC) == a);
	ATF_CHECK(v == b);

	/* One half that differs is enough to fail. */
	e = b ^ 1;
	ATF_CHECK(!lib_cmpxchg(&v, &e, a, SC, SC));
	ATF_CHECK(e == b && v == b);
	e = b ^ (u128)1 << 127;
	ATF_CHECK(!lib_cmpxchg(&v, &e, a, SC, __ATOMIC_RELAXED));
	ATF_CHECK(e == b && v == b);
	ATF_CHECK(lib_cmpxchg(&v, &e, a, SC, __ATOMIC_RELAXED));
	ATF_CHECK(e == b && v == a);

#define	CHECK_OP(name, result) do {					\
	v = a;								\
	ATF_CHECK_MSG(lib_fetch_##name(&v, b, SC) == a, "fetch_" #name);\
	ATF_CHECK_MSG(v == (result), "fetch_" #name ": the object");	\
	v = a;								\
	ATF_CHECK_MSG(lib_##name##_fetch(&v, b, SC) == (result),	\
	    #name "_fetch");						\
	ATF_CHECK_MSG(v == (result), #name "_fetch: the object");	\
} while (0)
	CHECK_OP(add, a + b);
	CHECK_OP(sub, a - b);
	CHECK_OP(and, a & b);
	CHECK_OP(or, a | b);
	CHECK_OP(xor, a ^ b);
	CHECK_OP(nand, ~(a & b));
}

ATF_TC(pointers);
ATF_TC_HEAD(pointers, tc)
{

	atf_tc_set_md_var(tc, "descr", "C11's atomics on two pointers");
}
ATF_TC_BODY(pointers, tc)
{
	static _Atomic(struct pair) s;
	int x, y;
	struct pair a = { &x, &y }, b = { &y, NULL }, r;

	atomic_store(&s, a);
	r = atomic_load(&s);
	ATF_CHECK(r.p == &x && r.q == &y);
	r = b;
	ATF_CHECK(!atomic_compare_exchange_strong(&s, &r, b));
	ATF_CHECK(r.p == &x && r.q == &y);
	ATF_CHECK(atomic_compare_exchange_strong(&s, &r, b));
	r = atomic_exchange(&s, a);
	ATF_CHECK(r.p == &y && r.q == NULL);
}

/*
 * Threads that use different ways to the same object, each of which must
 * exclude the others.  Its halves are always x and ~x.
 */
#define	NTHREAD	4
#define	ROUNDS	200000

static struct {
	char	pad[8];
	char	odd[16];	/* aligned to 8 only */
	char	even[16] __aligned(16);
} obj __aligned(16);
static char *target;
static bool with_generic;
static pthread_barrier_t barrier;

static u128
halves(uint64_t x)
{

	return U128(~x, x);
}

static uintptr_t
torn(u128 v)
{

	return (uint64_t)v != (uint64_t)~(v >> 64);
}

static void *
mixer(void *arg)
{
	const uint64_t me = (uintptr_t)arg;
	uintptr_t bad = 0;
	u128 v, n;
	uint64_t i;

	pthread_barrier_wait(&barrier);
	for (i = 0; i < ROUNDS; i++) {
		n = halves(i << 8 | me);
		switch ((i + me) % 6) {
		case 0:
			lib_store(target, n, SC);
			break;
		case 1:
			bad += torn(lib_exchange(target, n, SC));
			break;
		case 2:
			v = lib_load(target, SC);
			bad += torn(v);
			(void)lib_cmpxchg(target, &v, n, SC, SC);
			bad += torn(v);
			break;
		case 3:
			if (with_generic)
				gen_store(16, target, &n, SC);
			break;
		case 4:
			if (!with_generic)
				break;
			gen_load(16, target, &v, SC);
			bad += torn(v);
			(void)gen_cmpxchg(16, target, &v, &n, SC, SC);
			bad += torn(v);
			break;
		case 5:
			/* ~x and x again, of what is there */
			bad += torn(lib_fetch_xor(target, ~(u128)0, SC));
			break;
		}
		bad += torn(lib_load(target, __ATOMIC_ACQUIRE));
	}
	return (void *)bad;
}

static void
run(void *(*fn)(void *), char *at)
{
	pthread_t t[NTHREAD];
	void *bad;
	uintptr_t i;

	target = at;
	RZ(pthread_barrier_init(&barrier, NULL, NTHREAD));
	for (i = 0; i < NTHREAD; i++)
		RZ(pthread_create(&t[i], NULL, fn, (void *)i));
	for (i = 0; i < NTHREAD; i++) {
		RZ(pthread_join(t[i], &bad));
		ATF_CHECK_EQ_MSG((uintptr_t)bad, 0, "%ju torn values",
		    (uintmax_t)(uintptr_t)bad);
	}
	RZ(pthread_barrier_destroy(&barrier));
}

ATF_TC(mixed);
ATF_TC_HEAD(mixed, tc)
{

	atf_tc_set_md_var(tc, "descr", "all ways to one object exclude each "
	    "other");
}
ATF_TC_BODY(mixed, tc)
{
	u128 v = halves(0);

	with_generic = true;
	memcpy(obj.even, &v, sizeof(v));
	run(mixer, obj.even);
}

ATF_TC(mixed_misaligned);
ATF_TC_HEAD(mixed_misaligned, tc)
{

	atf_tc_set_md_var(tc, "descr", "the same for an object aligned to 8");
}
ATF_TC_BODY(mixed_misaligned, tc)
{
	u128 v = halves(0);

	with_generic = true;
	memcpy(obj.odd, &v, sizeof(v));
	run(mixer, obj.odd);
}

/* The compiler's own code, inline or not, against the functions. */
static void *
adder(void *arg)
{
	const u128 one = U128(1, 0xffffffffffffffffULL);	/* carries */
	_Atomic(u128) *v = (_Atomic(u128) *)(void *)target;
	u128 e;
	int i;

	pthread_barrier_wait(&barrier);
	for (i = 0; i < ROUNDS; i++) {
		if ((i & 1) != 0) {
			(void)lib_fetch_add(target, one, SC);
			continue;
		}
		e = atomic_load(v);
		while (!atomic_compare_exchange_weak(v, &e, e + one))
			continue;
	}
	return NULL;
}

ATF_TC(count);
ATF_TC_HEAD(count, tc)
{

	atf_tc_set_md_var(tc, "descr", "no addition is lost, nor a carry "
	    "from half to half");
}
ATF_TC_BODY(count, tc)
{
	u128 v = 0;

	memcpy(obj.even, &v, sizeof(v));
	run(adder, obj.even);
	memcpy(&v, obj.even, sizeof(v));
	ATF_CHECK(v == U128(1, 0xffffffffffffffffULL) * NTHREAD * ROUNDS);
}

#endif	/* __SIZEOF_INT128__ */

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, lock_free);
#ifdef __SIZEOF_INT128__
	ATF_TP_ADD_TC(tp, ops);
	ATF_TP_ADD_TC(tp, pointers);
	ATF_TP_ADD_TC(tp, mixed);
	ATF_TP_ADD_TC(tp, mixed_misaligned);
	ATF_TP_ADD_TC(tp, count);
#endif

	return atf_no_error();
}
