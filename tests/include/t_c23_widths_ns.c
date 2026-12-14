/*
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Built as strict C17 with only POSIX visible: the C23 width macros
 * are not in that namespace, so <limits.h> and <stdint.h> must not
 * define them.  The checks are made when this file compiles.
 */

#include <limits.h>
#include <stdint.h>

#include <atf-c.h>

#if defined(BOOL_WIDTH) || defined(BOOL_MAX) || defined(INT_WIDTH) || \
    defined(ULLONG_WIDTH) || defined(BITINT_MAXWIDTH)
#error <limits.h> defines C23 names in a C17 POSIX compilation
#endif
#if defined(INT8_WIDTH) || defined(INT_FAST16_WIDTH) || \
    defined(INTMAX_WIDTH) || defined(SIZE_WIDTH) || defined(WINT_WIDTH)
#error <stdint.h> defines C23 names in a C17 POSIX compilation
#endif

ATF_TC_WITHOUT_HEAD(hidden);
ATF_TC_BODY(hidden, tc)
{
	/* The check ran when this program compiled. */
	ATF_CHECK(INT_MAX > 0);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, hidden);
	return atf_no_error();
}
