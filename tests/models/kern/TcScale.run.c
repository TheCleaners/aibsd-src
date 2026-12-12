/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Turning a timecounter delta into time (tc_mul128 and
 * bintime_add_tc_delta in sys/kern/kern_tc.c, copied here).
 *
 * th_scale is 2^64 / frequency (with the NTP adjustment), so
 * scale * delta is the elapsed time in 2^-64 s.  It fits in 64 bits
 * only while the delta is under about a second of counts; a CPU that
 * stops ticking leaves the timecounter unwound for longer, and a
 * 64-bit counter makes such deltas possible at all.  The time must
 * still come out exact: for every scale, delta and starting bintime,
 * the result equals (sec * 2^64 + frac) + scale * delta computed in
 * 128 bits, the seconds modulo 2^64.
 *
 * The 32-bit path (four 32x32 products) is the one checked: the copy
 * below is compiled without __SIZEOF_INT128__.  The reference uses
 * unsigned __int128.  CBMC does not decide 64-bit multiplier
 * equivalence in reasonable time, so this is checked by running:
 * edge values of each operand in all combinations, the scales of real
 * counter frequencies with deltas around the 64-bit limit, and random
 * operands at full width.
 *
 * run-models compiles and runs it: "ok"; with -DNO_BARRIER the large
 * deltas take the 64-bit product as well, and it fails.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#undef __SIZEOF_INT128__

#define	__predict_true(x)	__builtin_expect((x) != 0, 1)

typedef int64_t time_t_;
struct bintime {
	time_t_ sec;
	uint64_t frac;
};

static inline void
bintime_addx(struct bintime *bt, uint64_t x)
{
	uint64_t u;

	u = bt->frac;
	bt->frac += x;
	if (u > bt->frac)
		bt->sec++;
}

/* Copied from sys/kern/kern_tc.c. */
static inline uint64_t
tc_mul128(uint64_t scale, uint64_t delta, uint64_t *hi)
{
#ifdef __SIZEOF_INT128__
	const __uint128_t x = (__uint128_t)scale * delta;

	*hi = (uint64_t)(x >> 64);
	return (uint64_t)x;
#else
	const uint64_t a = scale >> 32, b = scale & 0xffffffff;
	const uint64_t c = delta >> 32, d = delta & 0xffffffff;
	const uint64_t bd = b * d, ad = a * d, bc = b * c;
	const uint64_t mid = (bd >> 32) + (ad & 0xffffffff) +
	    (bc & 0xffffffff);

	*hi = a * c + (ad >> 32) + (bc >> 32) + (mid >> 32);
	return (mid << 32) | (bd & 0xffffffff);
#endif
}

/* Copied from sys/kern/kern_tc.c. */
static inline void
bintime_add_tc_delta(struct bintime *bt, uint64_t scale,
    uint64_t large_delta, uint64_t delta)
{
	uint64_t hi, lo;

#ifndef NO_BARRIER
	if (__predict_true(delta <= large_delta)) {
#endif
		bintime_addx(bt, scale * delta);
		return;
#ifndef NO_BARRIER
	}
	lo = tc_mul128(scale, delta, &hi);
	bt->sec += hi;
	bintime_addx(bt, lo);
#endif
}

/* th_large_delta as tc_windup sets it. */
static uint64_t
large_delta_of(uint64_t scale)
{

	return scale == 0 ? UINT64_MAX : UINT64_MAX / scale;
}

static uint64_t
rnd64(void)
{
	uint64_t x = 0;

	for (int i = 0; i < 4; i++)
		x = x << 16 | (uint64_t)(random() & 0xffff);
	return x;
}

static unsigned long ncase;

static int
check(uint64_t sec, uint64_t frac, uint64_t scale, uint64_t delta)
{
	struct bintime bt = { (time_t_)sec, frac };
	unsigned __int128 want, got;

	ncase++;
	want = ((unsigned __int128)sec << 64 | frac) +
	    (unsigned __int128)scale * delta;
	bintime_add_tc_delta(&bt, scale, large_delta_of(scale), delta);
	got = (unsigned __int128)(uint64_t)bt.sec << 64 | bt.frac;
	if (got != want) {
		printf("FAIL sec %#jx frac %#jx scale %#jx delta %#jx\n",
		    (uintmax_t)sec, (uintmax_t)frac, (uintmax_t)scale,
		    (uintmax_t)delta);
		return 1;
	}
	return 0;
}

int
main(void)
{
	static const uint64_t edge[] = {
		0, 1, 2, 3, 0xffffffff, 0x100000000, 0x100000001,
		0x7fffffffffffffff, 0x8000000000000000, 0xfffffffeffffffff,
		0xffffffff00000000, 0xfffffffffffffffe, 0xffffffffffffffff,
	};
	static const uint64_t freq[] = {
		32768, 1000000, 1193182, 3579545, 19200000, 24000000,
		54000000, 100000000, 1000000000, 2100000000, 3993996000,
		5000000000, 10000000000,
	};
	const size_t nedge = sizeof(edge) / sizeof(edge[0]);
	const size_t nfreq = sizeof(freq) / sizeof(freq[0]);
	int bad = 0;

	srandom(12);
	for (size_t i = 0; i < nedge; i++)
		for (size_t j = 0; j < nedge; j++)
			for (size_t k = 0; k < nedge; k++)
				bad |= check(edge[i], edge[k], edge[j],
				    edge[(i + j + k) % nedge]) |
				    check(0, edge[k], edge[i], edge[j]);
	for (size_t f = 0; f < nfreq; f++) {
		uint64_t scale = ((uint64_t)1 << 63) / freq[f] * 2;
		uint64_t ld = large_delta_of(scale);

		/* Around the 64-bit limit, and up to years of counts. */
		for (uint64_t d = ld - 64; d != ld + 64; d++)
			bad |= check(rnd64(), rnd64(), scale, d);
		for (uint64_t s = 1; s < 100000000; s = s * 3 + 1)
			bad |= check(rnd64(), rnd64(), scale, freq[f] * s +
			    (uint64_t)(random() % 1000));
		for (int n = 0; n < 200000; n++)
			bad |= check(rnd64(), rnd64(), scale, rnd64() >>
			    (random() % 64));
	}
	for (long n = 0; n < 5000000; n++)
		bad |= check(rnd64(), rnd64(), rnd64(), rnd64() >>
		    (random() % 64));
	if (bad)
		return 1;
	printf("ok, %lu cases\n", ncase);
	return 0;
}
