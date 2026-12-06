/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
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

#include <sys/cdefs.h>

#include <locale.h>
#include <string.h>

#include <atf-c.h>

ATF_TC(base_null_posix);
ATF_TC_HEAD(base_null_posix, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "with no base, the categories not in the mask come from the "
	    "POSIX locale, not the current one");
}
ATF_TC_BODY(base_null_posix, tc)
{
	locale_t loc;

	ATF_REQUIRE(setlocale(LC_ALL, "de_DE.ISO8859-1") != NULL);
	ATF_REQUIRE_STREQ(localeconv()->decimal_point, ",");
	loc = newlocale(LC_CTYPE_MASK, "C", (locale_t)0);
	ATF_REQUIRE(loc != (locale_t)0);
	ATF_CHECK_STREQ(localeconv_l(loc)->decimal_point, ".");
	freelocale(loc);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, base_null_posix);

	return atf_no_error();
}
