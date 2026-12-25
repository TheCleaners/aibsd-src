/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * memmove and memset for more than 128 bytes, 32 at a time.  See
 * memmove_simd.c and memset_simd.c, which call them if the processor has
 * AVX2.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "simd_mem.h"

void *
__memmove_avx2(void *dst, const void *src, size_t n)
{
	char *d = dst;
	const char *s = src;
	const uintptr_t ahead = (uintptr_t)d - (uintptr_t)s;
	/* Too close behind a store, by the low 12 bits: memmove_simd.c. */
	const bool near = ((ahead - 1) & 4095) < 255;
	const vec32 h0 = LOAD(vec32u, s), h1 = LOAD(vec32u, s + 32);
	const vec32 t0 = LOAD(vec32u, s + n - 32);
	const vec32 t1 = LOAD(vec32u, s + n - 64);
	size_t i;

	if (ahead >= n && n >= REP_MIN_AVX2 && (!near || (ahead & 63) == 0)) {
		void *to = d + (i = 64 - ((uintptr_t)d & 63));
		const void *from = s + i;
		size_t words = (n - i) / 8;

		__asm volatile("rep movsq"
		    : "+D" (to), "+S" (from), "+c" (words) : : "memory");
	} else if (ahead >= n && (!near || -ahead < n)) {
		i = 64 - ((uintptr_t)d & 63);
		for (; i < n - 64; i += 64) {
			const vec32 a = LOAD(vec32u, s + i);
			const vec32 b = LOAD(vec32u, s + i + 32);

			STORE(vec32, d + i, a);
			STORE(vec32, d + i + 32, b);
		}
	} else {
		i = n - (((uintptr_t)d + n) & 63);
		for (; i > 64; i -= 64) {
			const vec32 a = LOAD(vec32u, s + i - 32);
			const vec32 b = LOAD(vec32u, s + i - 64);

			STORE(vec32, d + i - 32, a);
			STORE(vec32, d + i - 64, b);
		}
	}
	STORE(vec32u, d, h0);
	STORE(vec32u, d + 32, h1);
	STORE(vec32u, d + n - 64, t1);
	STORE(vec32u, d + n - 32, t0);
	return dst;
}

void *
__memset_avx2(void *dst, uint64_t w, size_t n)
{
	char *d = dst;
	const long long l = (long long)w;
	const vec32 v = { l, l, l, l };
	size_t i = 64 - ((uintptr_t)d & 63);

	STORE(vec32u, d, v);
	STORE(vec32u, d + 32, v);
	STORE(vec32u, d + n - 64, v);
	STORE(vec32u, d + n - 32, v);
	if (n >= REP_MIN_AVX2) {
		void *to = d + i;
		size_t words = (n - i) / 8;

		__asm volatile("rep stosq"
		    : "+D" (to), "+c" (words) : "a" (w) : "memory");
		return dst;
	}
	for (; i < n - 64; i += 64) {
		STORE(vec32, d + i, v);
		STORE(vec32, d + i + 32, v);
	}
	return dst;
}

unsigned char __simd_avx2;

static inline void
cpuid(uint32_t leaf, uint32_t r[4])
{

	__asm volatile("cpuid" : "=a" (r[0]), "=b" (r[1]), "=c" (r[2]),
	    "=d" (r[3]) : "a" (leaf), "c" (0));
}

unsigned char
__simd_avx2_find(void)
{
	const uint32_t osxsave = 1U << 27, avx = 1U << 28, avx2 = 1U << 5;
	const uint32_t state = 1U << 1 | 1U << 2;	/* SSE and AVX */
	unsigned char has = AVX2_NO;
	uint32_t r[4], lo, hi;

	cpuid(0, r);
	if (r[0] >= 7) {
		cpuid(1, r);
		if ((r[2] & (osxsave | avx)) == (osxsave | avx)) {
			__asm volatile("xgetbv" : "=a" (lo), "=d" (hi)
			    : "c" (0));
			cpuid(7, r);
			if ((lo & state) == state && (r[1] & avx2) != 0)
				has = AVX2_YES;
		}
	}
	__atomic_store_n(&__simd_avx2, has, __ATOMIC_RELAXED);
	return has;
}
