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

#include <atf-c.h>
#include <wchar.h>

ATF_TC_WITHOUT_HEAD(wcpcpy);
ATF_TC_BODY(wcpcpy, tc)
{
	wchar_t buf[8];

	wmemset(buf, L'#', 8);
	ATF_CHECK(wcpcpy(buf, L"abc") == buf + 3);
	ATF_CHECK(wmemcmp(buf, L"abc\0#", 5) == 0);
	ATF_CHECK(wcpcpy(buf, L"") == buf);
	ATF_CHECK(buf[0] == L'\0' && buf[1] == L'b');
}

ATF_TC_WITHOUT_HEAD(wcpncpy);
ATF_TC_BODY(wcpncpy, tc)
{
	wchar_t buf[8];

	/* shorter than n: pads with nulls, returns the first null */
	wmemset(buf, L'#', 8);
	ATF_CHECK(wcpncpy(buf, L"ab", 5) == buf + 2);
	ATF_CHECK(wmemcmp(buf, L"ab\0\0\0###", 8) == 0);
	/* n reached first: no null, returns buf + n */
	wmemset(buf, L'#', 8);
	ATF_CHECK(wcpncpy(buf, L"abcdef", 4) == buf + 4);
	ATF_CHECK(wmemcmp(buf, L"abcd####", 8) == 0);
	/* exactly n characters */
	wmemset(buf, L'#', 8);
	ATF_CHECK(wcpncpy(buf, L"abc", 3) == buf + 3);
	ATF_CHECK(buf[3] == L'#');
	ATF_CHECK(wcpncpy(buf, L"abc", 0) == buf);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, wcpcpy);
	ATF_TP_ADD_TC(tp, wcpncpy);
	return atf_no_error();
}
