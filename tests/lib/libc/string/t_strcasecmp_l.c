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
#include <locale.h>
#include <strings.h>

ATF_TC_WITHOUT_HEAD(strcasecmp_l);
ATF_TC_BODY(strcasecmp_l, tc)
{
	locale_t c, l1;

	c = newlocale(LC_ALL_MASK, "C", (locale_t)0);
	ATF_REQUIRE(c != (locale_t)0);

	ATF_CHECK_EQ(strcasecmp_l("Hello", "hELLO", c), 0);
	ATF_CHECK(strcasecmp_l("abc", "ABD", c) < 0);
	ATF_CHECK(strcasecmp_l("abd", "ABC", c) > 0);
	ATF_CHECK(strcasecmp_l("ab", "ABC", c) < 0);
	ATF_CHECK(strcasecmp_l("", "", c) == 0);
	/* unsigned comparison: \200 is greater than a */
	ATF_CHECK(strcasecmp_l("\200", "a", c) > 0);
	ATF_CHECK_EQ(strncasecmp_l("abcX", "ABCy", 3, c), 0);
	ATF_CHECK(strncasecmp_l("abcX", "ABCy", 4, c) < 0);
	ATF_CHECK_EQ(strncasecmp_l("x", "y", 0, c), 0);
	ATF_CHECK_EQ(strncasecmp_l("ab", "AB", 10, c), 0);
	/* no folding of the upper half in the C locale */
	ATF_CHECK(strcasecmp_l("\xc9", "\xe9", c) != 0);

	/* E acute folds to e acute in Latin-1, whatever the global locale */
	l1 = newlocale(LC_CTYPE_MASK, "en_US.ISO8859-1", (locale_t)0);
	if (l1 == (locale_t)0) {
		freelocale(c);
		atf_tc_skip("no en_US.ISO8859-1 locale");
	}
	ATF_CHECK_EQ(strcasecmp_l("caf\xc9", "CAF\xe9", l1), 0);
	ATF_CHECK_EQ(strncasecmp_l("\xc9t\xc9", "\xe9T\xe9!", 3, l1), 0);
	ATF_CHECK(strcasecmp("\xc9", "\xe9") != 0);	/* global is C */
	freelocale(l1);
	freelocale(c);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, strcasecmp_l);
	return atf_no_error();
}
