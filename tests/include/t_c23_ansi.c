/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * C23 names that POSIX had first must not hang on a POSIX level: with
 * -std=c23 -D_ANSI_SOURCE every one of them is declared.  A compiler
 * that does not report C23 in __STDC_VERSION__ skips the test.
 */

#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <uchar.h>

#include <atf-c.h>

#if (__STDC_VERSION__ - 0) >= 202311L
static struct tm *(*volatile r_gm)(const time_t *restrict,
    struct tm *restrict) = gmtime_r;
static struct tm *(*volatile r_local)(const time_t *restrict,
    struct tm *restrict) = localtime_r;
static time_t (*volatile r_timegm)(struct tm *) = timegm;
static char *(*volatile r_strdup)(const char *) = strdup;
static char *(*volatile r_strndup)(const char *, size_t) = strndup;
static void *(*volatile r_memccpy)(void *restrict, const void *restrict,
    int, size_t) = memccpy;
static size_t (*volatile r_memalignment)(const void *) = memalignment;
static size_t (*volatile r_c8rtomb)(char *restrict, char8_t,
    mbstate_t *restrict) = c8rtomb;
#endif

ATF_TC_WITHOUT_HEAD(c23_from_posix);
ATF_TC_BODY(c23_from_posix, tc)
{
#if (__STDC_VERSION__ - 0) >= 202311L
	time_t t = 86400;
	struct tm tm;

	ATF_REQUIRE(r_gm(&t, &tm) != NULL);
	ATF_CHECK_EQ(tm.tm_mday, 2);
	ATF_CHECK_EQ(r_timegm(&tm), 86400);
	ATF_CHECK(r_local != NULL && r_strdup != NULL && r_strndup != NULL);
	ATF_CHECK(r_memccpy != NULL && r_c8rtomb != NULL);
	ATF_CHECK_EQ(r_memalignment((void *)8), 8);
	ATF_CHECK_EQ(TIME_MONOTONIC, 2);
#else
	atf_tc_skip("compiler does not report C23");
#endif
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, c23_from_posix);
	return atf_no_error();
}
