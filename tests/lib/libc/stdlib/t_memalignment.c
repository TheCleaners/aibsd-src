/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * C23 7.24.2.1 memalignment: the largest power of 2 the address is a
 * multiple of; 0 for a null pointer.
 */

#include <atf-c.h>
#include <limits.h>
#include <stdalign.h>
#include <stdint.h>
#include <stdlib.h>

ATF_TC_WITHOUT_HEAD(null);
ATF_TC_BODY(null, tc)
{
	ATF_CHECK_EQ(memalignment(NULL), 0);
}

ATF_TC_WITHOUT_HEAD(powers);
ATF_TC_BODY(powers, tc)
{
	for (unsigned i = 0; i < sizeof(uintptr_t) * CHAR_BIT - 1; i++) {
		uintptr_t a = (uintptr_t)1 << i;

		ATF_CHECK_EQ(memalignment((void *)a), (size_t)a);
		ATF_CHECK_EQ(memalignment((void *)(a | (a << 1))), (size_t)a);
		ATF_CHECK_EQ(memalignment((void *)(a * 3)), (size_t)a);
	}
	/* only the top bit set */
	uintptr_t top = (uintptr_t)1 << (sizeof(uintptr_t) * CHAR_BIT - 1);
	ATF_CHECK_EQ(memalignment((void *)top), (size_t)top);
	ATF_CHECK_EQ(memalignment((void *)1), 1);
	ATF_CHECK_EQ(memalignment((void *)UINTPTR_MAX), 1);
}

ATF_TC_WITHOUT_HEAD(objects);
ATF_TC_BODY(objects, tc)
{
	static alignas(4096) char page[4096];
	long double ld = 0;
	void *p;

	ATF_CHECK(memalignment(page) >= 4096);
	ATF_CHECK(memalignment(&page[1]) == 1);
	ATF_CHECK(memalignment(&ld) >= alignof(long double));
	p = aligned_alloc(65536, 65536);
	ATF_REQUIRE(p != NULL);
	ATF_CHECK(memalignment(p) >= 65536);
	free(p);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, null);
	ATF_TP_ADD_TC(tp, powers);
	ATF_TP_ADD_TC(tp, objects);

	return atf_no_error();
}
