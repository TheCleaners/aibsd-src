/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * <stdckdint.h> (C23 7.20): the result is the mathematical value when
 * it fits, else that value wrapped to the width of *result, and the
 * return value says which.  Operands of mixed signedness and a result
 * narrower or wider than the operands are all allowed.
 */

#include <stdckdint.h>

#include <atf-c.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>

_Static_assert(__STDC_VERSION_STDCKDINT_H__ == 202311L, "version macro");

ATF_TC_WITHOUT_HEAD(fits);
ATF_TC_BODY(fits, tc)
{
	int r;
	long long ll;
	unsigned u;

	/* ckd_* return bool in C (7.20.1) */
	_Static_assert(_Generic(ckd_add(&r, 1, 1), bool: 1, default: 0),
	    "ckd_add returns bool");
	_Static_assert(_Generic(ckd_mul(&u, 1, 1), bool: 1, default: 0),
	    "ckd_mul returns bool");

	ATF_CHECK(!ckd_add(&r, 2, 3));
	ATF_CHECK_EQ(r, 5);
	ATF_CHECK(!ckd_sub(&r, 2, 3));
	ATF_CHECK_EQ(r, -1);
	ATF_CHECK(!ckd_mul(&r, -4, 5));
	ATF_CHECK_EQ(r, -20);

	/* 7.20.1p6: int - int into a wider type cannot overflow */
	ATF_CHECK(!ckd_sub(&ll, INT_MIN, INT_MAX));
	ATF_CHECK_EQ(ll, (long long)INT_MIN - INT_MAX);

	/* negative operand, non-negative result in an unsigned type */
	ATF_CHECK(!ckd_add(&u, -1, 2));
	ATF_CHECK_EQ(u, 1);
}

ATF_TC_WITHOUT_HEAD(wraps);
ATF_TC_BODY(wraps, tc)
{
	int r;
	unsigned u;
	unsigned char uc;
	signed char sc;

	ATF_CHECK(ckd_add(&r, INT_MAX, 1));
	ATF_CHECK_EQ(r, INT_MIN);
	ATF_CHECK(ckd_sub(&r, INT_MIN, 1));
	ATF_CHECK_EQ(r, INT_MAX);
	ATF_CHECK(ckd_mul(&r, INT_MIN, -1));
	ATF_CHECK_EQ(r, INT_MIN);

	/* a negative mathematical result does not fit an unsigned type */
	ATF_CHECK(ckd_sub(&u, 0, 1));
	ATF_CHECK_EQ(u, UINT_MAX);

	/* narrower result: 16 * 16 = 256 wraps to 0 in unsigned char */
	ATF_CHECK(ckd_mul(&uc, 16, 16));
	ATF_CHECK_EQ(uc, 0);
	ATF_CHECK(ckd_add(&sc, 100, 100));
	ATF_CHECK_EQ(sc, (signed char)200);
	ATF_CHECK(!ckd_add(&sc, -100, -28));
	ATF_CHECK_EQ(sc, -128);
}

ATF_TC_WITHOUT_HEAD(mixed_signedness);
ATF_TC_BODY(mixed_signedness, tc)
{
	int r;
	long long ll;
	unsigned long long ull;

	/* UINT_MAX + -1 is UINT_MAX - 1 mathematically, not a wrap */
	ATF_CHECK(ckd_add(&r, UINT_MAX, -1));
	ATF_CHECK(!ckd_add(&ll, UINT_MAX, -1));
	ATF_CHECK_EQ(ll, (long long)UINT_MAX - 1);

	/* ULLONG_MAX * -1 does not fit any standard type */
	ATF_CHECK(ckd_mul(&ll, ULLONG_MAX, -1));
	ATF_CHECK(ckd_mul(&ull, ULLONG_MAX, -1));
	ATF_CHECK_EQ(ull, 1);

	/* LLONG_MIN - 1 into unsigned long long: -2^63 - 1 wraps to 2^63 - 1 */
	ATF_CHECK(ckd_sub(&ull, LLONG_MIN, 1));
	ATF_CHECK_EQ(ull, (unsigned long long)LLONG_MAX);
}

ATF_TC_WITHOUT_HEAD(wide_64);
ATF_TC_BODY(wide_64, tc)
{
	/* 64-bit operations, also on 32-bit ports */
	int64_t r;
	uint64_t u;

	ATF_CHECK(!ckd_mul(&r, INT64_C(3037000499), INT64_C(3037000499)));
	ATF_CHECK(ckd_mul(&r, INT64_C(3037000500), INT64_C(3037000500)));
	ATF_CHECK(ckd_add(&u, UINT64_MAX, 1));
	ATF_CHECK_EQ(u, 0);
	ATF_CHECK(!ckd_sub(&r, INT64_MIN + 1, 1));
	ATF_CHECK_EQ(r, INT64_MIN);
}

ATF_TC_WITHOUT_HEAD(evaluates_once);
ATF_TC_BODY(evaluates_once, tc)
{
	int r, a = 1, b = 2, nr = 0, na = 0, nb = 0;
	int *p = &r;

	(void)ckd_add((nr++, p), (na++, a), (nb++, b));
	ATF_CHECK_EQ(nr, 1);
	ATF_CHECK_EQ(na, 1);
	ATF_CHECK_EQ(nb, 1);
	ATF_CHECK_EQ(r, 3);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, fits);
	ATF_TP_ADD_TC(tp, wraps);
	ATF_TP_ADD_TC(tp, mixed_signedness);
	ATF_TP_ADD_TC(tp, wide_64);
	ATF_TP_ADD_TC(tp, evaluates_once);

	return atf_no_error();
}
