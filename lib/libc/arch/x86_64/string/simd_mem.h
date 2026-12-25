/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* Memory in pieces of 2 to 32 bytes, at any address but for "vec*". */

#include <sys/cdefs.h>

typedef long long vec __attribute__((__vector_size__(16), __may_alias__));
typedef long long vecu __attribute__((__vector_size__(16), __may_alias__,
    __aligned__(1)));
typedef long long vec32 __attribute__((__vector_size__(32), __may_alias__));
typedef long long vec32u __attribute__((__vector_size__(32), __may_alias__,
    __aligned__(1)));
typedef uint64_t word64 __attribute__((__may_alias__, __aligned__(1)));
typedef uint32_t word32 __attribute__((__may_alias__, __aligned__(1)));
typedef uint16_t word16 __attribute__((__may_alias__, __aligned__(1)));

#define	LOAD(type, p)		(*(const type *)(const void *)(p))
#define	STORE(type, p, v)	(*(type *)(void *)(p) = (v))

/*
 * From here on "rep movs" and "rep stos" are faster than the loops with 16
 * bytes, on some processors.  With 32 bytes that is so for hardly any length
 * that fits into the first level cache, and on small cores the loop is twice
 * as fast.  Further out all are the same, but the string instructions may
 * know that the old contents of a line aren't needed.
 */
#define	MOVE_REP_MIN		1024
#define	SET_REP_MIN		2048
#define	REP_MIN_AVX2		65536

/* Does the processor have AVX2, and the kernel save the registers? */
#define	AVX2_NO		1
#define	AVX2_YES	2
extern unsigned char __simd_avx2 __dso_hidden;
unsigned char __simd_avx2_find(void) __dso_hidden;

static inline bool
have_avx2(void)
{
#ifdef __AVX2__
	return true;
#else
	/* Whoever comes first asks.  Several may: they get the same answer. */
	unsigned char has = __atomic_load_n(&__simd_avx2, __ATOMIC_RELAXED);

	if (__predict_false(has == 0))
		has = __simd_avx2_find();
	return has == AVX2_YES;
#endif
}

void *__memmove_avx2(void *, const void *, size_t) __dso_hidden;
void *__memset_avx2(void *, uint64_t, size_t) __dso_hidden;
