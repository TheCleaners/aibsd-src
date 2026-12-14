/*
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The C23 width macros of <limits.h> and <stdint.h>: each names the
 * number of value and sign bits of its type, so it must agree with
 * the type's range as given by the _MAX macros.
 */

#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <wchar.h>

#include <atf-c.h>

/* The macros must work in #if. */
#if INT_WIDTH < 16 || LONG_WIDTH < 32 || LLONG_WIDTH < 64 || \
    INTMAX_WIDTH < 64 || SIZE_WIDTH < 16 || BOOL_WIDTH != 1
#error C23 width macros out of range or unusable in #if
#endif

static int
bits(uintmax_t max)
{
	int n = 0;

	while (max != 0) {
		n++;
		max >>= 1;
	}
	return n;
}

#define	UWIDTH(name, max)	ATF_CHECK_EQ_MSG(name, bits(max), \
	"%s is %d, the type has %d bits", #name, (int)(name), bits(max))
#define	SWIDTH(name, max)	ATF_CHECK_EQ_MSG(name, bits(max) + 1, \
	"%s is %d, the type has %d bits", #name, (int)(name), bits(max) + 1)

ATF_TC_WITHOUT_HEAD(limits);
ATF_TC_BODY(limits, tc)
{
	ATF_CHECK_EQ(BOOL_MAX, 1);
	UWIDTH(BOOL_WIDTH, BOOL_MAX);
	UWIDTH(CHAR_WIDTH, UCHAR_MAX);
	SWIDTH(SCHAR_WIDTH, SCHAR_MAX);
	UWIDTH(UCHAR_WIDTH, UCHAR_MAX);
	SWIDTH(SHRT_WIDTH, SHRT_MAX);
	UWIDTH(USHRT_WIDTH, USHRT_MAX);
	SWIDTH(INT_WIDTH, INT_MAX);
	UWIDTH(UINT_WIDTH, UINT_MAX);
	SWIDTH(LONG_WIDTH, LONG_MAX);
	UWIDTH(ULONG_WIDTH, ULONG_MAX);
	SWIDTH(LLONG_WIDTH, LLONG_MAX);
	UWIDTH(ULLONG_WIDTH, ULLONG_MAX);
#ifdef BITINT_MAXWIDTH
	ATF_CHECK(BITINT_MAXWIDTH >= ULLONG_WIDTH);
#else
	atf_tc_expect_fail("the compiler has no _BitInt");
	ATF_CHECK(0);
#endif
}

ATF_TC_WITHOUT_HEAD(stdint);
ATF_TC_BODY(stdint, tc)
{
	SWIDTH(INT8_WIDTH, INT8_MAX);
	UWIDTH(UINT8_WIDTH, UINT8_MAX);
	SWIDTH(INT16_WIDTH, INT16_MAX);
	UWIDTH(UINT16_WIDTH, UINT16_MAX);
	SWIDTH(INT32_WIDTH, INT32_MAX);
	UWIDTH(UINT32_WIDTH, UINT32_MAX);
	SWIDTH(INT64_WIDTH, INT64_MAX);
	UWIDTH(UINT64_WIDTH, UINT64_MAX);

	SWIDTH(INT_LEAST8_WIDTH, INT_LEAST8_MAX);
	UWIDTH(UINT_LEAST8_WIDTH, UINT_LEAST8_MAX);
	SWIDTH(INT_LEAST16_WIDTH, INT_LEAST16_MAX);
	UWIDTH(UINT_LEAST16_WIDTH, UINT_LEAST16_MAX);
	SWIDTH(INT_LEAST32_WIDTH, INT_LEAST32_MAX);
	UWIDTH(UINT_LEAST32_WIDTH, UINT_LEAST32_MAX);
	SWIDTH(INT_LEAST64_WIDTH, INT_LEAST64_MAX);
	UWIDTH(UINT_LEAST64_WIDTH, UINT_LEAST64_MAX);

	SWIDTH(INT_FAST8_WIDTH, INT_FAST8_MAX);
	UWIDTH(UINT_FAST8_WIDTH, UINT_FAST8_MAX);
	SWIDTH(INT_FAST16_WIDTH, INT_FAST16_MAX);
	UWIDTH(UINT_FAST16_WIDTH, UINT_FAST16_MAX);
	SWIDTH(INT_FAST32_WIDTH, INT_FAST32_MAX);
	UWIDTH(UINT_FAST32_WIDTH, UINT_FAST32_MAX);
	SWIDTH(INT_FAST64_WIDTH, INT_FAST64_MAX);
	UWIDTH(UINT_FAST64_WIDTH, UINT_FAST64_MAX);

	SWIDTH(INTPTR_WIDTH, INTPTR_MAX);
	UWIDTH(UINTPTR_WIDTH, UINTPTR_MAX);
	SWIDTH(INTMAX_WIDTH, INTMAX_MAX);
	UWIDTH(UINTMAX_WIDTH, UINTMAX_MAX);

	SWIDTH(PTRDIFF_WIDTH, PTRDIFF_MAX);
	UWIDTH(SIZE_WIDTH, SIZE_MAX);
	/* sig_atomic_t, wchar_t and wint_t are signed here. */
	SWIDTH(SIG_ATOMIC_WIDTH, SIG_ATOMIC_MAX);
	SWIDTH(WCHAR_WIDTH, WCHAR_MAX);
	SWIDTH(WINT_WIDTH, WINT_MAX);
	ATF_CHECK_EQ(SIG_ATOMIC_WIDTH, sizeof(sig_atomic_t) * CHAR_BIT);
	ATF_CHECK_EQ(WCHAR_WIDTH, sizeof(wchar_t) * CHAR_BIT);
	ATF_CHECK_EQ(WINT_WIDTH, sizeof(wint_t) * CHAR_BIT);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, limits);
	ATF_TP_ADD_TC(tp, stdint);
	return atf_no_error();
}
