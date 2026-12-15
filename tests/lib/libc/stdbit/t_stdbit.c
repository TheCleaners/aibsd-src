/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * <stdbit.h> beyond the per-function value tests: the header's macros
 * and types, the type-generic forms, the return types, and the narrow
 * types counted in their own width (C23 7.18).
 */

#include <stdbit.h>

#include <atf-c.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>

#define	SAME_TYPE(a, b)	_Generic((a), __typeof__(b): 1, default: 0)

_Static_assert(__STDC_VERSION_STDBIT_H__ == 202311L, "version macro");
_Static_assert(__STDC_ENDIAN_LITTLE__ != __STDC_ENDIAN_BIG__,
    "endian macros distinct");
_Static_assert(__STDC_ENDIAN_NATIVE__ == __STDC_ENDIAN_LITTLE__ ||
    __STDC_ENDIAN_NATIVE__ == __STDC_ENDIAN_BIG__, "native byte order");

ATF_TC_WITHOUT_HEAD(endian_native);
ATF_TC_BODY(endian_native, tc)
{
	const union { uint32_t w; unsigned char b[4]; } u = { 0x01020304 };

	if (__STDC_ENDIAN_NATIVE__ == __STDC_ENDIAN_LITTLE__)
		ATF_CHECK_EQ(u.b[0], 4);
	else
		ATF_CHECK_EQ(u.b[0], 1);
}

ATF_TC_WITHOUT_HEAD(header_types);
ATF_TC_BODY(header_types, tc)
{
	/*
	 * 7.18.1: size_t and the exact- and minimum-width types come with
	 * <stdbit.h>; <stdint.h> is included above only for UINT*_MAX, so
	 * check that the names are the same types.
	 */
	size_t z = 0;
	uint8_t a = 0;
	uint_least16_t b = 0;
	int_least64_t c = 0;
	uint64_t d = 0;

	ATF_CHECK(SAME_TYPE(z, sizeof(int)));
	ATF_CHECK_EQ(sizeof a, 1);
	ATF_CHECK(sizeof b >= 2);
	ATF_CHECK(sizeof c >= 8);
	ATF_CHECK_EQ(sizeof d, 8);
}

ATF_TC_WITHOUT_HEAD(generic_return_types);
ATF_TC_BODY(generic_return_types, tc)
{
	unsigned char uc = 1;
	unsigned short us = 1;
	unsigned long ul = 1;

	ATF_CHECK(SAME_TYPE(stdc_leading_zeros(uc), 0u));
	ATF_CHECK(SAME_TYPE(stdc_count_ones(ul), 0u));
	ATF_CHECK(SAME_TYPE(stdc_bit_width(us), 0u));
	ATF_CHECK(SAME_TYPE(stdc_has_single_bit(uc), (bool)0));
	ATF_CHECK(SAME_TYPE(stdc_bit_floor(uc), uc));
	ATF_CHECK(SAME_TYPE(stdc_bit_ceil(us), us));
	ATF_CHECK(SAME_TYPE(stdc_bit_ceil(ul), ul));

	ATF_CHECK(SAME_TYPE(stdc_bit_ceil_uc(uc), uc));
	ATF_CHECK(SAME_TYPE(stdc_has_single_bit_ull(1ull), (bool)0));
}

ATF_TC_WITHOUT_HEAD(generic_evaluates_once);
ATF_TC_BODY(generic_evaluates_once, tc)
{
	unsigned int x = 0x10, n = 0;

	(void)stdc_count_ones((n++, x));
	(void)stdc_bit_ceil((n++, x));
	(void)stdc_first_leading_one((n++, x));
	ATF_CHECK_EQ(n, 3);
}

ATF_TC_WITHOUT_HEAD(narrow_own_width);
ATF_TC_BODY(narrow_own_width, tc)
{
	/* No promotion leaks into the narrow forms. */
	ATF_CHECK_EQ(stdc_leading_zeros_uc(1), UCHAR_WIDTH - 1);
	ATF_CHECK_EQ(stdc_leading_zeros_us(1), USHRT_WIDTH - 1);
	ATF_CHECK_EQ(stdc_leading_zeros_uc(0), UCHAR_WIDTH);
	ATF_CHECK_EQ(stdc_count_zeros_uc(0), UCHAR_WIDTH);
	ATF_CHECK_EQ(stdc_leading_ones_uc(UCHAR_MAX), UCHAR_WIDTH);
	ATF_CHECK_EQ(stdc_first_leading_zero_uc(UCHAR_MAX), 0);
	ATF_CHECK_EQ(stdc_bit_ceil_uc(0x81), 0);
	ATF_CHECK_EQ(stdc_bit_ceil_us(0x8001), 0);
	ATF_CHECK_EQ(stdc_bit_ceil_uc(0), 1);
	ATF_CHECK_EQ(stdc_bit_floor_uc(0), 0);

	unsigned char c = 1;
	ATF_CHECK_EQ(stdc_leading_zeros(c), UCHAR_WIDTH - 1);
	c = 0x81;
	ATF_CHECK_EQ(stdc_bit_ceil(c), 0);
}

ATF_TC_WITHOUT_HEAD(ulong_width);
ATF_TC_BODY(ulong_width, tc)
{
	/* 32 bits on ILP32, 64 on LP64. */
	ATF_CHECK_EQ(stdc_leading_zeros_ul(0), ULONG_WIDTH);
	ATF_CHECK_EQ(stdc_count_ones_ul(ULONG_MAX), ULONG_WIDTH);
	ATF_CHECK_EQ(stdc_bit_width_ul(ULONG_MAX), ULONG_WIDTH);
	ATF_CHECK_EQ(stdc_bit_ceil_ul(ULONG_MAX / 2 + 2), 0);
	ATF_CHECK_EQ(stdc_bit_ceil_ul(ULONG_MAX / 2 + 1), ULONG_MAX / 2 + 1);
	ATF_CHECK_EQ(stdc_leading_zeros_ull(0), ULLONG_WIDTH);
}

#if defined(__BITINT_MAXWIDTH__) && __BITINT_MAXWIDTH__ >= 128
ATF_TC_WITHOUT_HEAD(generic_bitint);
ATF_TC_BODY(generic_bitint, tc)
{
	unsigned _BitInt(37) v = 1;

	ATF_CHECK_EQ(stdc_leading_zeros(v), 36);
	ATF_CHECK_EQ(stdc_count_zeros(v), 36);
	v = 0;
	ATF_CHECK_EQ(stdc_leading_zeros(v), 37);
	v = ~v;
	ATF_CHECK_EQ(stdc_count_ones(v), 37);
	ATF_CHECK(stdc_bit_ceil(v) == 0);
}
#endif

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, endian_native);
	ATF_TP_ADD_TC(tp, header_types);
	ATF_TP_ADD_TC(tp, generic_return_types);
	ATF_TP_ADD_TC(tp, generic_evaluates_once);
	ATF_TP_ADD_TC(tp, narrow_own_width);
	ATF_TP_ADD_TC(tp, ulong_width);
#if defined(__BITINT_MAXWIDTH__) && __BITINT_MAXWIDTH__ >= 128
	ATF_TP_ADD_TC(tp, generic_bitint);
#endif

	return atf_no_error();
}
