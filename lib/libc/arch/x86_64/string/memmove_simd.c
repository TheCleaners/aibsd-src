/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * memmove, and memcpy, which is the same function: telling the two apart
 * would save one comparison for large copies only.
 *
 * Up to 128 bytes, everything is loaded before anything is stored, from both
 * ends towards the middle, so neither the exact length nor an overlap needs
 * a loop or a branch.  Above, 64 bytes at a time to aligned addresses.
 * "rep movs" takes long to start, and is several times slower than the loop
 * if source and target are not aligned alike.  It pays for large copies that
 * are, like whole pages.
 *
 * With AVX2, mem_avx2.c does what is longer than 128 bytes.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "simd_mem.h"

#undef memcpy
#undef memmove

void *
memmove(void *dst, const void *src, size_t n)
{
	char *d = dst;
	const char *s = src;
	const uintptr_t ahead = (uintptr_t)d - (uintptr_t)s;
	size_t i;

	if (n <= 16) {
		if (n >= 8) {
			const uint64_t a = LOAD(word64, s);
			const uint64_t b = LOAD(word64, s + n - 8);

			STORE(word64, d, a);
			STORE(word64, d + n - 8, b);
		} else if (n >= 4) {
			const uint32_t a = LOAD(word32, s);
			const uint32_t b = LOAD(word32, s + n - 4);

			STORE(word32, d, a);
			STORE(word32, d + n - 4, b);
		} else if (n >= 2) {
			const uint16_t a = LOAD(word16, s);
			const uint16_t b = LOAD(word16, s + n - 2);

			STORE(word16, d, a);
			STORE(word16, d + n - 2, b);
		} else if (n != 0)
			*d = *s;
		return dst;
	}

	const vec h0 = LOAD(vecu, s), t0 = LOAD(vecu, s + n - 16);
	if (n <= 32) {
		STORE(vecu, d, h0);
		STORE(vecu, d + n - 16, t0);
		return dst;
	}

	const vec h1 = LOAD(vecu, s + 16), t1 = LOAD(vecu, s + n - 32);
	if (n <= 64) {
		STORE(vecu, d, h0);
		STORE(vecu, d + 16, h1);
		STORE(vecu, d + n - 32, t1);
		STORE(vecu, d + n - 16, t0);
		return dst;
	}

	if (n > 128 && have_avx2())
		return __memmove_avx2(dst, src, n);

	const vec h2 = LOAD(vecu, s + 32), t2 = LOAD(vecu, s + n - 48);
	const vec h3 = LOAD(vecu, s + 48), t3 = LOAD(vecu, s + n - 64);
	if (n <= 128)
		goto ends;

	/*
	 * Processors compare the low 12 bits of addresses first to find out
	 * whether a load depends on an earlier store.  If the target is a
	 * little ahead of the source in these, copying forwards is slow, the
	 * string instructions included, unless it is by whole cache lines.
	 */
	const bool near = ((ahead - 1) & 4095) < 255;

	if (ahead >= n && n >= MOVE_REP_MIN && (!near || (ahead & 63) == 0)) {
		void *to = d + (i = 64 - ((uintptr_t)d & 63));
		const void *from = s + i;
		size_t words = (n - i) / 8;

		__asm volatile("rep movsq"
		    : "+D" (to), "+S" (from), "+c" (words) : : "memory");
	} else if (ahead >= n && (!near || -ahead < n)) {
		/*
		 * Forwards.  The ends are stored last: where the areas
		 * overlap, the loop still reads what is under them.
		 */
		i = 64 - ((uintptr_t)d & 63);
		for (; i < n - 64; i += 64) {
			const vec a = LOAD(vecu, s + i);
			const vec b = LOAD(vecu, s + i + 16);
			const vec c = LOAD(vecu, s + i + 32);
			const vec e = LOAD(vecu, s + i + 48);

			STORE(vec, d + i, a);
			STORE(vec, d + i + 16, b);
			STORE(vec, d + i + 32, c);
			STORE(vec, d + i + 48, e);
		}
	} else {
		/* Backwards: the target starts within the source, or near. */
		i = n - (((uintptr_t)d + n) & 63);
		for (; i > 64; i -= 64) {
			const vec a = LOAD(vecu, s + i - 16);
			const vec b = LOAD(vecu, s + i - 32);
			const vec c = LOAD(vecu, s + i - 48);
			const vec e = LOAD(vecu, s + i - 64);

			STORE(vec, d + i - 16, a);
			STORE(vec, d + i - 32, b);
			STORE(vec, d + i - 48, c);
			STORE(vec, d + i - 64, e);
		}
	}
ends:
	STORE(vecu, d, h0);
	STORE(vecu, d + 16, h1);
	STORE(vecu, d + 32, h2);
	STORE(vecu, d + 48, h3);
	STORE(vecu, d + n - 64, t3);
	STORE(vecu, d + n - 48, t2);
	STORE(vecu, d + n - 32, t1);
	STORE(vecu, d + n - 16, t0);
	return dst;
}

__strong_alias(memcpy, memmove)
