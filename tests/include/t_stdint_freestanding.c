/*	The fast integer types in freestanding code	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Built with -ffreestanding.  There, clang's <stdint.h> defines the
 * integer types itself instead of including the system's, and a file
 * may then reach the system's <sys/stdint.h> through another header
 * (here <inttypes.h>, as the sanitizer runtimes reach it through
 * <elf.h>).  Both must describe the same types, or the file does not
 * compile; the limits must also fit the types.
 */

#include <stdint.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#include <atf-c.h>

#define	MAXOF(t)	((t)(((uintmax_t)1 << (sizeof(t) * CHAR_BIT - 1)) - 1))

ATF_TC_WITHOUT_HEAD(fast_types_agree);
ATF_TC_BODY(fast_types_agree, tc)
{
	char buf[64], want[64];

	ATF_CHECK_EQ(INT_FAST8_MAX, MAXOF(int_fast8_t));
	ATF_CHECK_EQ(INT_FAST16_MAX, MAXOF(int_fast16_t));
	ATF_CHECK_EQ(UINT_FAST8_MAX, (uint_fast8_t)-1);
	ATF_CHECK_EQ(UINT_FAST16_MAX, (uint_fast16_t)-1);

	/* The format must print the type's own maximum. */
	snprintf(buf, sizeof(buf), "%" PRIdFAST16, (int_fast16_t)INT_FAST16_MAX);
	snprintf(want, sizeof(want), "%jd", (intmax_t)INT_FAST16_MAX);
	ATF_CHECK_STREQ(buf, want);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fast_types_agree);

	return atf_no_error();
}
