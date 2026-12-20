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
 * regcomp(3) and regexec(3) as POSIX.1-2024 has them: the repetition
 * modifier '?' and REG_MINIMAL (XBD 9.4.6), bracket expressions with
 * collating symbols and equivalence classes (XBD 9.3.5), '*' as an
 * ordinary BRE character (XBD 9.3.3), back-reference checks, the
 * flags REG_NOSUB and REG_STARTEND, the implementation-defined BRE
 * operators and the handling of constructs POSIX leaves undefined.
 */

#include <atf-c.h>
#include <locale.h>
#include <regex.h>
#include <stdint.h>
#include <string.h>

/* Match re against s; return the error and fill so/eo for pm[i]. */
static int
match(const char *re, int cflags, const char *s, size_t i, regoff_t *so,
    regoff_t *eo)
{
	regex_t r;
	regmatch_t pm[10];
	int e;

	ATF_REQUIRE(i < 10);
	e = regcomp(&r, re, cflags);
	if (e != 0)
		return e;
	e = regexec(&r, s, 10, pm, 0);
	if (e == 0) {
		*so = pm[i].rm_so;
		*eo = pm[i].rm_eo;
	}
	regfree(&r);
	return e;
}

#define	CHECK(re, fl, s, i, wso, weo) do {				\
	regoff_t so = -2, eo = -2;					\
	int e = match(re, fl, s, i, &so, &eo);				\
	ATF_CHECK_EQ_MSG(e, 0, "%s on \"%s\": error %d", re, s, e);	\
	if (e == 0)							\
		ATF_CHECK_MSG(so == (wso) && eo == (weo),		\
		    "%s on \"%s\": $%d (%jd,%jd), want (%d,%d)", re, s,	\
		    (int)(i), (intmax_t)so, (intmax_t)eo, wso, weo);	\
} while (0)

#define	CHECK_ERR(re, fl, want) do {					\
	regex_t r;							\
	int e = regcomp(&r, re, fl);					\
	if (e == 0)							\
		regfree(&r);						\
	ATF_CHECK_EQ_MSG(e, want, "%s: error %d, want %d", re, e, want); \
} while (0)

ATF_TC(modifier);
ATF_TC_HEAD(modifier, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "The repetition modifier '?' asks for the shortest match");
}
ATF_TC_BODY(modifier, tc)
{
	/* The examples of XBD 9.1 and 9.4.6. */
	CHECK(".*c", REG_EXTENDED, "abc abc", 0, 0, 7);
	CHECK(".*?c", REG_EXTENDED, "abc abc", 0, 0, 3);
	CHECK("(.*?).*", REG_EXTENDED, "abcdef", 0, 0, 6);
	CHECK("(.*?).*", REG_EXTENDED, "abcdef", 1, 0, 0);
	CHECK("a+?", REG_EXTENDED, "aaa", 0, 0, 1);
	CHECK("a??b", REG_EXTENDED, "ab", 0, 0, 2);
	CHECK("a{2,4}?", REG_EXTENDED, "aaaaa", 0, 0, 2);
	CHECK("<(.+?)>", REG_EXTENDED, "<a><b>", 1, 1, 2);
}

ATF_TC(reg_minimal);
ATF_TC_HEAD(reg_minimal, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "REG_MINIMAL makes shortest matches the default in EREs");
}
ATF_TC_BODY(reg_minimal, tc)
{
	CHECK(".*c", REG_EXTENDED | REG_MINIMAL, "abc abc", 0, 0, 3);
	/* '?' then asks for the longest match. */
	CHECK(".*?c", REG_EXTENDED | REG_MINIMAL, "abc abc", 0, 0, 7);
	/* BREs have neither: REG_MINIMAL is ignored, "*?" is '*' and '?'. */
	CHECK(".*c", REG_MINIMAL, "abc abc", 0, 0, 7);
	CHECK("a*?", 0, "aa?", 0, 0, 3);
}

ATF_TC(collating);
ATF_TC_HEAD(collating, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Collating symbols and equivalence classes in brackets");
}
ATF_TC_BODY(collating, tc)
{
	CHECK("a[[.-.]]c", 0, "a-c", 0, 0, 3);
	CHECK("a[[.hyphen.]]c", REG_EXTENDED, "a-c", 0, 0, 3);
	CHECK("a[[=b=]]c", REG_EXTENDED, "abc", 0, 0, 3);
	CHECK("a[[=one=]]b", 0, "a1b", 0, 0, 3);
	CHECK("[[.space.]-[.slash.]]+", REG_EXTENDED, "x !#/y", 0, 1, 5);
	CHECK("a[[.-.]--]c", REG_EXTENDED, "a-c", 0, 0, 3);
	CHECK_ERR("a[[.no-such-name.]]", REG_EXTENDED, REG_ECOLLATE);
	CHECK_ERR("a[[.x", REG_EXTENDED, REG_EBRACK);
	CHECK_ERR("a[[:alpha", REG_EXTENDED, REG_EBRACK);
}

ATF_TC(word_bounds);
ATF_TC_HEAD(word_bounds, tc)
{
	atf_tc_set_md_var(tc, "descr", "[[:<:]] and [[:>:]]");
}
ATF_TC_BODY(word_bounds, tc)
{
	CHECK("[[:<:]]a.c[[:>:]]", REG_EXTENDED, "axcd-abc-q", 0, 5, 8);
	CHECK("[[:<:]]a", 0, "-a", 0, 1, 2);
}

ATF_TC(bre_star);
ATF_TC_HEAD(bre_star, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "'*' is ordinary at the start of a BRE, after \\( and ^");
}
ATF_TC_BODY(bre_star, tc)
{
	CHECK("*a", 0, "x*a", 0, 1, 3);
	CHECK("^*", 0, "*x", 0, 0, 1);
	CHECK("a\\(*\\)b", 0, "a*b", 1, 1, 2);
	/* After an atom it repeats. */
	CHECK("**a", 0, "a", 0, 0, 1);
}

ATF_TC(backrefs);
ATF_TC_HEAD(backrefs, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A back-reference names a subexpression closed before it");
}
ATF_TC_BODY(backrefs, tc)
{
	CHECK("\\(a*\\)b\\1", 0, "aabaa", 0, 0, 5);
	CHECK_ERR("a\\(b\\1\\)c", 0, REG_ESUBREG);
	CHECK_ERR("\\(a\\)\\2", 0, REG_ESUBREG);
}

ATF_TC(nosub_startend);
ATF_TC_HEAD(nosub_startend, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "REG_NOSUB leaves pmatch alone; REG_STARTEND offsets");
}
ATF_TC_BODY(nosub_startend, tc)
{
	regex_t r;
	regmatch_t pm[2];

	ATF_REQUIRE_EQ(regcomp(&r, "b(c)", REG_EXTENDED | REG_NOSUB), 0);
	pm[0].rm_so = pm[0].rm_eo = pm[1].rm_so = pm[1].rm_eo = 77;
	ATF_CHECK_EQ(regexec(&r, "abc", 2, pm, 0), 0);
	ATF_CHECK(pm[0].rm_so == 77 && pm[1].rm_eo == 77);
	regfree(&r);

	ATF_REQUIRE_EQ(regcomp(&r, "^b(c)", REG_EXTENDED), 0);
	/* "bcd" inside "abcde", NUL-free length given by the offsets. */
	pm[0].rm_so = 1;
	pm[0].rm_eo = 4;
	ATF_CHECK_EQ(regexec(&r, "abcde", 2, pm, REG_STARTEND), 0);
	ATF_CHECK_MSG(pm[0].rm_so == 1 && pm[0].rm_eo == 3 &&
	    pm[1].rm_so == 2 && pm[1].rm_eo == 3, "(%jd,%jd)(%jd,%jd)",
	    (intmax_t)pm[0].rm_so, (intmax_t)pm[0].rm_eo,
	    (intmax_t)pm[1].rm_so, (intmax_t)pm[1].rm_eo);
	pm[0].rm_so = 1;
	pm[0].rm_eo = 4;
	ATF_CHECK_EQ(regexec(&r, "abcde", 2, pm, REG_STARTEND | REG_NOTBOL),
	    REG_NOMATCH);
	regfree(&r);
}

ATF_TC(zero_repetition);
ATF_TC_HEAD(zero_repetition, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A group repeated zero times is reported as unmatched");
}
ATF_TC_BODY(zero_repetition, tc)
{
	regoff_t xso, xeo;

	CHECK("a(b|c){0,0}d", REG_EXTENDED, "ad", 1, -1, -1);
	CHECK("a(b){0}c", REG_EXTENDED, "ac", 1, -1, -1);
	CHECK("(a){0}b|(c)", REG_EXTENDED, "c", 2, 0, 1);
	ATF_CHECK_EQ(match("a(b){0}c", REG_EXTENDED, "abc", 0, &xso, &xeo),
	    REG_NOMATCH);
}

ATF_TC(bre_operators);
ATF_TC_HEAD(bre_operators, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "BRE \\+, \\? and \\| are the ERE operators");
}
ATF_TC_BODY(bre_operators, tc)
{
	/* Implementation-defined (XBD 9.3.6); regex(3) documents them. */
	CHECK("ab\\+c", 0, "xabbbc", 0, 1, 6);
	CHECK("ab\\?c", 0, "xac", 0, 1, 3);
	CHECK("ab\\?c", 0, "xabc", 0, 1, 4);
	CHECK("ab\\|xy", 0, "-xy", 0, 1, 3);
	CHECK("\\(a\\|b\\)c", 0, "bc", 1, 0, 1);
	/* "\\)" closes the group before the next "\\|" is seen. */
	CHECK("\\(a\\)\\|b", 0, "b", 0, 0, 1);
	CHECK("\\(a\\)\\|b", 0, "b", 1, -1, -1);
	/* The plain characters stay ordinary. */
	CHECK("a+?|b", 0, "a+?|b", 0, 0, 5);
}

ATF_TC(undefined_constructs);
ATF_TC_HEAD(undefined_constructs, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Repetitions with nothing to repeat and adjacent repetitions "
	    "are errors; empty alternatives match the empty string");
}
ATF_TC_BODY(undefined_constructs, tc)
{
	/* Nothing to repeat (XBD 9.3.6, 9.4.6). */
	CHECK_ERR("*a", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("a|+b", REG_EXTENDED, REG_BADRPT);
	/* TRE's inline options are not taken: '?' starts the group */
	CHECK_ERR("(?a)", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("(?i)abc", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("x(?:a)", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("(?#c)a", REG_EXTENDED, REG_BADRPT);
	CHECK("[(?]a", REG_EXTENDED, "?a", 0, 0, 2);
	CHECK("\\(?a", REG_EXTENDED, "a", 0, 0, 1);
	CHECK_ERR("({1}a)", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("^*", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("a$+", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("\\b*", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("\\{1\\}a", 0, REG_BADRPT);
	CHECK_ERR("\\+a", 0, REG_BADRPT);
	/* Adjacent repetitions, also after the '?' modifier. */
	CHECK_ERR("a**", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("a{1}{2}", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("a*{2}", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("a*??", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("a{2}?+", REG_EXTENDED, REG_BADRPT);
	CHECK_ERR("a**", 0, REG_BADRPT);
	CHECK_ERR("a\\{1\\}*", 0, REG_BADRPT);
	CHECK_ERR("a*\\?", 0, REG_BADRPT);
	/* Defined: a group may be repeated whatever it holds. */
	CHECK("(^)*b", REG_EXTENDED, "b", 0, 0, 1);
	CHECK("()*b", REG_EXTENDED, "b", 0, 0, 1);
	/* A BRE '*' that starts the RE or a group is ordinary (XBD 9.3.3). */
	CHECK("**a", 0, "**a", 0, 0, 3);
	/* Empty alternatives and the empty RE match the empty string. */
	CHECK("a||b", REG_EXTENDED, "b", 0, 0, 1);
	CHECK("(a|)b", REG_EXTENDED, "b", 0, 0, 1);
	CHECK("", REG_EXTENDED, "abc", 0, 0, 0);
	CHECK("\\|b", 0, "b", 0, 0, 1);
}

ATF_TC(literal_prefilter);
ATF_TC_HEAD(literal_prefilter, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Matches survive the search for a literal every match contains");
}
ATF_TC_BODY(literal_prefilter, tc)
{
	regex_t r;
	regmatch_t pm[1];
	regoff_t xso, xeo;

	/* An unmatched ')' in an ERE is an ordinary character. */
	CHECK("a)|b", REG_EXTENDED, "b", 0, 0, 1);
	CHECK("a)b|c", REG_EXTENDED, "c", 0, 0, 1);
	CHECK("xa)b", REG_EXTENDED, "xa)b", 0, 0, 4);
	/* Optional, repeated, grouped or bounded characters are no must. */
	CHECK("ab*c", REG_EXTENDED, "ac", 0, 0, 2);
	CHECK("xa?yz", REG_EXTENDED, "xyz", 0, 0, 3);
	CHECK("a{2,3}b", REG_EXTENDED, "aab", 0, 0, 3);
	CHECK("a\\{2,3\\}b", 0, "aaab", 0, 0, 4);
	CHECK("q(ab|cd)e", REG_EXTENDED, "qcde", 0, 0, 4);
	CHECK("abc|xyz", REG_EXTENDED, "-xyz", 0, 1, 4);
	CHECK("\\(ab\\)*c", 0, "c", 0, 0, 1);
	CHECK("xa\\?yz", 0, "xyz", 0, 0, 3);
	CHECK("abc\\|xyz", 0, "-xyz", 0, 1, 4);
	CHECK("[ab]cd", REG_EXTENDED, "bcd", 0, 0, 3);
	CHECK("[]x]yz", REG_EXTENDED, "]yz", 0, 0, 3);
	CHECK("a\\.b", REG_EXTENDED, "a.b", 0, 0, 3);
	CHECK("AbC", REG_ICASE, "xabc", 0, 1, 4);
	CHECK("a.b", REG_NOSPEC, "xa.b", 0, 1, 4);
	ATF_CHECK_EQ(match("a\\.b", REG_EXTENDED, "axb", 0, &xso, &xeo),
	    REG_NOMATCH);

	/* A repeated multibyte character is optional as a whole. */
	ATF_REQUIRE(setlocale(LC_CTYPE, "C.UTF-8") != NULL);
	CHECK("\xc3\xa9*xy", REG_EXTENDED, "xy", 0, 0, 2);
	CHECK("z\xc3\xa9?xy", REG_EXTENDED, "zxy", 0, 0, 3);

	/* REG_STARTEND: the literal must lie inside the range. */
	ATF_REQUIRE_EQ(regcomp(&r, "needle", 0), 0);
	pm[0].rm_so = 0;
	pm[0].rm_eo = 4;
	ATF_CHECK_EQ(regexec(&r, "hay needle", 1, pm, REG_STARTEND),
	    REG_NOMATCH);
	pm[0].rm_so = 4;
	pm[0].rm_eo = 10;
	ATF_CHECK_EQ(regexec(&r, "hay needle", 1, pm, REG_STARTEND), 0);
	regfree(&r);
}

/*
 * What TRE gets wrong, one case per gap, so that fixing one shows as an
 * unexpected pass.
 */
#define	GAP(name, why, body)						\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", why);				\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	regoff_t xso, xeo;						\
									\
	(void)xso;							\
	(void)xeo;							\
	atf_tc_expect_fail("TRE: %s", why);				\
	body;								\
}

#define	NOMATCH(re, fl, s)						\
	ATF_CHECK_EQ_MSG(match(re, fl, s, 0, &xso, &xeo), REG_NOMATCH,	\
	    "%s matches \"%s\"", re, s)

/* A shortest repetition last must not cut the earlier one short. */
GAP(gap_minimal_last, "a shortest repetition ending the RE",
    CHECK("(a*)(a*?)", REG_EXTENDED, "aaa", 0, 0, 3))
GAP(gap_backref_group_1, "a back-reference inside a repeated group",
    CHECK("a\\(\\([bc]\\)\\2\\)*d", 0, "abbccd", 0, 0, 6))
GAP(gap_backref_group_2, "a back-reference to a repeated group's group",
    CHECK("a\\(\\(b\\)*\\2\\)*d", 0, "abbbd", 0, 0, 5))
/*
 * XBD 9.1: each subpattern, from left to right, matches the longest
 * possible string; TRE gives the first one the shorter.
 */
GAP(gap_subpattern_longest_1, "left-to-right longest subpatterns (XBD 9.1)",
    CHECK("(a|ab)(c|bcd)(d*)", REG_EXTENDED, "abcd", 1, 0, 2))
GAP(gap_subpattern_longest_2, "left-to-right longest subpatterns (XBD 9.1)",
    CHECK("(a|ab)(bcd|c)(d*)", REG_EXTENDED, "abcd", 1, 0, 2))
GAP(gap_subpattern_longest_3, "left-to-right longest subpatterns (XBD 9.1)",
    CHECK("(a*)(b|abc)(c*)", REG_EXTENDED, "abc", 1, 0, 1))
GAP(gap_subpattern_longest_4, "left-to-right longest subpatterns (XBD 9.1)",
    CHECK("(a?)((ab)?)(b?)", REG_EXTENDED, "ab", 1, 0, 1))
/* XBD 9.3.6: a back-reference to an unmatched subexpression fails. */
ATF_TC(spec_backref_unset);
ATF_TC_HEAD(spec_backref_unset, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A back-reference to an unset group does not match (XBD 9.3.6)");
}
ATF_TC_BODY(spec_backref_unset, tc)
{
	regoff_t xso, xeo;

	NOMATCH("\\(a\\)*\\1", 0, "a");
	NOMATCH("\\(a\\(b\\)*\\)*\\2", 0, "abab");
}

ATF_TC(spec_backref);
ATF_TC_HEAD(spec_backref, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "The back-reference example of XBD 9.3.6 that TRE gets right");
}
ATF_TC_BODY(spec_backref, tc)
{
	regoff_t xso, xeo;

	CHECK("^\\(ab*\\)*\\1$", 0, "ababbabb", 0, 0, 8);
	NOMATCH("^\\(ab*\\)*\\1$", 0, "ababbab");
}

ATF_TC(negated_overlap);
ATF_TC_HEAD(negated_overlap, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A negated bracket expression whose items overlap matches "
	    "none of them, whatever their order");
}
ATF_TC_BODY(negated_overlap, tc)
{
	regoff_t xso, xeo;

	NOMATCH("[^aa-z]", REG_EXTENDED, "k");
	NOMATCH("[^a-za]", REG_EXTENDED, "k");
	NOMATCH("[^aa-z]", 0, "z");
	NOMATCH("[^a-cb-z]", REG_EXTENDED, "k");
	NOMATCH("[^b-za-c]", REG_EXTENDED, "k");
	NOMATCH("[^a-zc-e]", REG_EXTENDED, "y");
	NOMATCH("[^c-ea-z]", REG_EXTENDED, "y");
	CHECK("[^aa-z]", REG_EXTENDED, "k{", 0, 1, 2);
	CHECK("[^a-cb-e]", REG_EXTENDED, "abcdef", 0, 5, 6);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, modifier);
	ATF_TP_ADD_TC(tp, reg_minimal);
	ATF_TP_ADD_TC(tp, collating);
	ATF_TP_ADD_TC(tp, word_bounds);
	ATF_TP_ADD_TC(tp, bre_star);
	ATF_TP_ADD_TC(tp, backrefs);
	ATF_TP_ADD_TC(tp, nosub_startend);
	ATF_TP_ADD_TC(tp, zero_repetition);
	ATF_TP_ADD_TC(tp, bre_operators);
	ATF_TP_ADD_TC(tp, undefined_constructs);
	ATF_TP_ADD_TC(tp, literal_prefilter);
	ATF_TP_ADD_TC(tp, gap_minimal_last);
	ATF_TP_ADD_TC(tp, gap_backref_group_1);
	ATF_TP_ADD_TC(tp, gap_backref_group_2);
	ATF_TP_ADD_TC(tp, gap_subpattern_longest_1);
	ATF_TP_ADD_TC(tp, gap_subpattern_longest_2);
	ATF_TP_ADD_TC(tp, gap_subpattern_longest_3);
	ATF_TP_ADD_TC(tp, gap_subpattern_longest_4);
	ATF_TP_ADD_TC(tp, spec_backref_unset);
	ATF_TP_ADD_TC(tp, spec_backref);
	ATF_TP_ADD_TC(tp, negated_overlap);
	return atf_no_error();
}
