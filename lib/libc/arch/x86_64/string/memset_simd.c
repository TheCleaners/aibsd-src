/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * memset and bzero, on the pattern of memmove_simd.c: up to 128 bytes from
 * both ends towards the middle, above in aligned pieces of 64.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>

#include "simd_mem.h"

#undef bzero
#undef memset

void *
memset(void *dst, int value, size_t n)
{
	char *d = dst;
	const uint64_t w = (unsigned char)value * UINT64_C(0x0101010101010101);
	size_t i;

	if (n <= 16) {
		if (n >= 8) {
			STORE(word64, d, w);
			STORE(word64, d + n - 8, w);
		} else if (n >= 4) {
			STORE(word32, d, (uint32_t)w);
			STORE(word32, d + n - 4, (uint32_t)w);
		} else if (n >= 2) {
			STORE(word16, d, (uint16_t)w);
			STORE(word16, d + n - 2, (uint16_t)w);
		} else if (n != 0)
			*d = (char)w;
		return dst;
	}

	if (n > 128 && have_avx2())
		return __memset_avx2(dst, w, n);

	const vec v = { (long long)w, (long long)w };

	STORE(vecu, d, v);
	STORE(vecu, d + n - 16, v);
	if (n <= 32)
		return dst;
	STORE(vecu, d + 16, v);
	STORE(vecu, d + n - 32, v);
	if (n <= 64)
		return dst;
	STORE(vecu, d + 32, v);
	STORE(vecu, d + 48, v);
	STORE(vecu, d + n - 48, v);
	STORE(vecu, d + n - 64, v);
	if (n <= 128)
		return dst;

	i = 64 - ((uintptr_t)d & 63);
	if (n >= SET_REP_MIN) {
		void *to = d + i;
		size_t words = (n - i) / 8;

		__asm volatile("rep stosq"
		    : "+D" (to), "+c" (words) : "a" (w) : "memory");
		return dst;
	}
	for (; i < n - 64; i += 64) {
		STORE(vec, d + i, v);
		STORE(vec, d + i + 16, v);
		STORE(vec, d + i + 32, v);
		STORE(vec, d + i + 48, v);
	}
	return dst;
}

void
bzero(void *dst, size_t n)
{

	memset(dst, 0, n);
}
