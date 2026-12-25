/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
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
 * Random regular expressions against the matching rules of XBD 9.1, which
 * are written down here a second time, as plainly as possible: the leftmost
 * match, the longest of those, and in it each subpattern, from left to
 * right, the longest string that lets the rest match.  Nothing is fast
 * here, and nothing is shared with the implementation.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <atf-c.h>
#include <locale.h>
#include <regex.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define	MAXLEN		9		/* of a string, with what is before */
#define	MAXGROUP	12
#define	INF		99

enum type { CHAR, ANY, SET, EMPTY, ASSERT, GROUP, REPEAT, CAT, ALT };

struct node {
	enum type type;
	const char *chars;		/* CHAR, SET, ASSERT */
	bool negated;			/* SET */
	int group;			/* GROUP */
	int min, max;			/* REPEAT */
	int n;
	struct node *sub[3];
};

/* A set of positions in the string. */
typedef uint32_t posset;
#define	BIT(i)		((posset)1 << (i))

static struct node nodes[256];
static int nnodes, ngroups;
static uint64_t state;

static const char *str;
static int len, cflags, eflags;
static char before;		/* the character before str, or '\0' */

static int
pick(int n)
{

	state = state * 6364136223846793005ULL + 1442695040888963407ULL;
	return (int)((state >> 33) % (uint64_t)n);
}

static struct node *
new(enum type type)
{
	struct node *x;

	ATF_REQUIRE(nnodes < (int)__arraycount(nodes));
	x = &nodes[nnodes++];
	memset(x, 0, sizeof(*x));
	x->type = type;
	return x;
}

static struct node *
group(struct node *sub)
{
	struct node *x = new(GROUP);

	x->n = 1;
	x->sub[0] = sub;
	return x;
}

static struct node *
generate(int depth)
{
	static const int bounds[][2] = {
		{ 0, INF }, { 0, INF }, { 1, INF }, { 0, 1 }, { 2, 2 },
		{ 1, 2 }, { 0, 2 }, { 2, INF }, { 0, 0 }, { 1, 3 }
	};
	static const char *const sets[] = { "a", "ab", "b\n", "a\n" };
	static const char *const asserts[] = {
		"^", "$", "\\<", "\\>", "\\b", "\\B", "\\`", "\\'"
	};
	struct node *x, *y;
	int r = pick(100), i, b;

	if (depth == 0 || r < 30) {
		r = pick(100);
		if (r < 75) {
			x = new(CHAR);
			x->chars = pick(3) == 0 ? "b" : "a";
		} else if (r < 82)
			x = new(ANY);
		else if (r < 86) {
			x = new(SET);
			x->chars = sets[pick(__arraycount(sets))];
			x->negated = pick(2);
		} else if (r < 90)
			x = new(EMPTY);
		else {
			x = new(ASSERT);
			x->chars = asserts[pick(__arraycount(asserts))];
		}
		return x;
	}
	if (r < 50)
		return group(generate(depth - 1));
	if (r < 72) {
		y = generate(depth - 1);
		if (y->type > SET && y->type != GROUP)
			y = group(y);
		x = new(REPEAT);
		b = pick(__arraycount(bounds));
		x->min = bounds[b][0];
		x->max = bounds[b][1];
		x->n = 1;
		x->sub[0] = y;
		return x;
	}
	x = new(r < 90 ? CAT : ALT);
	x->n = 2 + (pick(3) == 0);
	for (i = 0; i < x->n; i++) {
		y = generate(depth - 1);
		if (y->type >= x->type || (x->type == CAT && y->type == EMPTY))
			y = group(y);
		x->sub[i] = y;
	}
	return x;
}

/* Write x at p, and number the groups by their opening. */
static char *
show(struct node *x, char *p)
{
	const char *esc = cflags & REG_EXTENDED ? "" : "\\";
	int i;

	switch (x->type) {
	case CHAR:
	case ASSERT:
		p = stpcpy(p, x->chars);
		break;
	case ANY:
		*p++ = '.';
		break;
	case SET:
		p += sprintf(p, "[%s%s]", x->negated ? "^" : "", x->chars);
		break;
	case EMPTY:
		break;
	case GROUP:
		x->group = ++ngroups;
		p += sprintf(p, "%s(", esc);
		p = show(x->sub[0], p);
		p += sprintf(p, "%s)", esc);
		break;
	case REPEAT:
		p = show(x->sub[0], p);
		if (x->min == 0 && x->max == INF)
			*p++ = '*';
		else if (x->min == 1 && x->max == INF)
			p += sprintf(p, "%s+", esc);
		else if (x->min == 0 && x->max == 1)
			p += sprintf(p, "%s?", esc);
		else if (x->min == x->max)
			p += sprintf(p, "%s{%d%s}", esc, x->min, esc);
		else if (x->max == INF)
			p += sprintf(p, "%s{%d,%s}", esc, x->min, esc);
		else
			p += sprintf(p, "%s{%d,%d%s}", esc, x->min, x->max,
			    esc);
		break;
	case CAT:
	case ALT:
		for (i = 0; i < x->n; i++) {
			if (i != 0 && x->type == ALT)
				p += sprintf(p, "%s|", esc);
			p = show(x->sub[i], p);
		}
		break;
	}
	*p = '\0';
	return p;
}

static bool
has(const struct node *x, const char *assertions)
{
	int i;

	if (x->type == ASSERT)
		return strstr(assertions, x->chars) != NULL;
	for (i = 0; i < x->n; i++)
		if (has(x->sub[i], assertions))
			return true;
	return false;
}

/* The rules. */

static char
at(int i)
{

	if (i < 0)
		return (eflags & REG_NOTBOL) != 0 ? before : '\0';
	return i < len ? str[i] : '\0';
}

static bool
word(int i)
{
	const char c = at(i);

	return c != '\0' && c != '\n' && c != ' ';
}

static bool
holds(const char *assertion, int i)
{
	const bool nl = (cflags & REG_NEWLINE) != 0;
	const bool left = word(i - 1), right = word(i);

	switch (assertion[0] == '\\' ? assertion[1] : assertion[0]) {
	case '^':
		return (i == 0 && (eflags & REG_NOTBOL) == 0) ||
		    (nl && at(i - 1) == '\n');
	case '$':
		return (i == len && (eflags & REG_NOTEOL) == 0) ||
		    (nl && i < len && str[i] == '\n');
	case '`':
		return i == 0;
	case '\'':
		return i == len;
	case '<':
		return !left && right;
	case '>':
		return left && !right;
	case 'b':
		return left != right;
	default:
		return left == right;
	}
}

static bool
matches(const struct node *x, char c)
{
	const bool nl = (cflags & REG_NEWLINE) != 0;
	bool in;

	if (x->type == ANY)
		return !(nl && c == '\n');
	in = strchr(x->chars, c) != NULL;
	if ((cflags & REG_ICASE) != 0 && c >= 'A' && c <= 'Z')
		in = strchr(x->chars, c - 'A' + 'a') != NULL;
	if (x->negated)
		return !in && !(nl && c == '\n');
	return in;
}

static posset ends(const struct node *, int);

/* Where can x->sub[k], x->sub[k + 1] and so on end, one after the other? */
static posset
sequence(const struct node *x, int k, int i)
{
	posset now = BIT(i), next;
	int p;

	for (; k < x->n; k++, now = next)
		for (next = 0, p = i; p <= len; p++)
			if (now & BIT(p))
				next |= ends(x->sub[k], p);
	return now;
}

/* Where can a repetition end that is at i after count iterations? */
static posset
remaining(const struct node *x, int count, int i)
{
	posset now = BIT(i), next, all = 0;
	int p, idle = 0;

	for (;; count++, now = next) {
		if (count >= x->min) {
			/* As many iterations as there are positions do. */
			all |= now;
			if (++idle > len + 1)
				return all;
		}
		if (count >= x->max)
			return all;
		for (next = 0, p = i; p <= len; p++)
			if (now & BIT(p))
				next |= ends(x->sub[0], p);
	}
}

/* Where can x end that starts at i? */
static posset
ends(const struct node *x, int i)
{
	posset all = 0;
	int k;

	switch (x->type) {
	case CHAR:
	case ANY:
	case SET:
		return i < len && matches(x, str[i]) ? BIT(i + 1) : 0;
	case EMPTY:
		return BIT(i);
	case ASSERT:
		return holds(x->chars, i) ? BIT(i) : 0;
	case GROUP:
		return ends(x->sub[0], i);
	case REPEAT:
		return remaining(x, 0, i);
	case CAT:
		return sequence(x, 0, i);
	case ALT:
		for (k = 0; k < x->n; k++)
			all |= ends(x->sub[k], i);
		return all;
	}
	return 0;
}

static int
longest(posset s)
{
	int p;

	for (p = len; p >= 0 && (s & BIT(p)) == 0; p--)
		continue;
	return p;
}

/* What do the groups in x match, if x matches from i to j? */
static void
submatches(const struct node *x, int i, int j, regmatch_t *pm)
{
	int k, p, q, count, from;
	posset s;

	switch (x->type) {
	case GROUP:
		pm[x->group].rm_so = i;
		pm[x->group].rm_eo = j;
		submatches(x->sub[0], i, j, pm);
		break;
	case ALT:
		for (k = 0; (ends(x->sub[k], i) & BIT(j)) == 0; k++)
			continue;
		submatches(x->sub[k], i, j, pm);
		break;
	case CAT:
		for (k = 0, p = i; k < x->n; k++, p = q) {
			s = ends(x->sub[k], p);
			for (q = p; q <= len; q++)
				if ((sequence(x, k + 1, q) & BIT(j)) == 0)
					s &= ~BIT(q);
			q = longest(s);
			submatches(x->sub[k], p, q, pm);
		}
		break;
	case REPEAT:
		/* The groups have what the last iteration gave them. */
		if (x->max == 0)
			break;
		if (i == j) {
			/* One iteration, if it can be empty. */
			if (x->min != 0 || (ends(x->sub[0], i) & BIT(i)) != 0)
				submatches(x->sub[0], i, i, pm);
			break;
		}
		for (count = 0, p = from = i; p != j; count++) {
			s = ends(x->sub[0], p);
			for (q = p; q <= len; q++)
				if ((remaining(x, count + 1, q) & BIT(j)) == 0)
					s &= ~BIT(q);
			from = p;
			p = longest(s);
		}
		if (count < x->min)
			from = j;
		submatches(x->sub[0], from, j, pm);
		break;
	default:
		break;
	}
}

static bool
expected(const struct node *x, regmatch_t *pm)
{
	int i, k;
	posset s;

	for (k = 0; k <= ngroups; k++)
		pm[k].rm_so = pm[k].rm_eo = -1;
	for (i = 0; i <= len; i++) {
		if ((s = ends(x, i)) == 0)
			continue;
		pm[0].rm_so = i;
		pm[0].rm_eo = longest(s);
		submatches(x, i, longest(s), pm);
		return true;
	}
	return false;
}

/* Compare count random REs, with some strings each. */
static void
compare(int which, int count, int depth)
{
	static const int cfl[] = {
		0, 0, REG_ICASE, REG_NEWLINE, REG_NEWLINE | REG_ICASE
	};
	static const int efl[] = {
		0, 0, 0, REG_NOTBOL, REG_NOTEOL, REG_NOTBOL | REG_NOTEOL
	};
	char re[1024], s[MAXLEN + 1], text[MAXLEN * 2 + 1], *t;
	size_t start;
	regmatch_t want[MAXGROUP + 1], got[MAXGROUP + 1];
	struct node *x;
	regex_t r;
	int i, k, m, error, wrong = 0, found = 0, none = 0;
	bool match;

	while (count > 0 && wrong < 10) {
		nnodes = ngroups = 0;
		x = generate(1 + pick(depth));
		cflags = which | cfl[pick(__arraycount(cfl))];
		/* In a BRE these are anchors only in some places. */
		if ((which & REG_EXTENDED) == 0 && has(x, "^$"))
			continue;
		(void)show(x, re);
		/* The second one of "(?" would be an extension's. */
		if (ngroups > MAXGROUP || strstr(re, "(?") != NULL)
			continue;
		count--;
		if ((error = regcomp(&r, re, cflags)) != 0) {
			atf_tc_fail_nonfatal("/%s/: regcomp gives %d", re,
			    error);
			wrong++;
			continue;
		}
		ATF_CHECK_EQ(r.re_nsub, (size_t)ngroups);
		for (i = 0; i < 12; i++) {
			/* Sometimes there is something before the string. */
			start = pick(3) == 0;
			len = pick(MAXLEN - 1);
			for (k = 0; k < (int)start + len; k++)
				s[k] = "aaabb\nA "[pick(8)];
			s[k] = '\0';
			str = s + start;
			before = start != 0 ? s[0] : '\0';
			eflags = efl[pick(__arraycount(efl))];
			match = expected(x, want);
			for (k = 0; k <= ngroups; k++)
				if (want[k].rm_so != -1) {
					want[k].rm_so += (regoff_t)start;
					want[k].rm_eo += (regoff_t)start;
				}
			match ? found++ : none++;
			memset(got, 0x55, sizeof(got));
			got[0].rm_so = (regoff_t)start;
			got[0].rm_eo = (regoff_t)start + len;
			error = regexec(&r, s, (size_t)ngroups + 1, got,
			    eflags | (start != 0 ? REG_STARTEND : 0));
			if (error == (match ? 0 : REG_NOMATCH) && (!match ||
			    memcmp(want, got, sizeof(got[0]) *
			    ((size_t)ngroups + 1)) == 0))
				continue;
			for (t = text, k = 0; k < (int)start + len; k++)
				if (s[k] == '\n')
					t = stpcpy(t, "\\n");
				else
					*t++ = s[k];
			*t = '\0';
			for (m = 0; match && error == 0 && m < ngroups &&
			    want[m].rm_so == got[m].rm_so &&
			    want[m].rm_eo == got[m].rm_eo; m++)
				continue;
			atf_tc_fail_nonfatal("/%s/ flags %#x, \"%s\" from %zu "
			    "flags %#x: returns %d, group %d is %d-%d, not "
			    "%d-%d", re, cflags, text, start, eflags, error, m,
			    (int)got[m].rm_so, (int)got[m].rm_eo,
			    (int)want[m].rm_so, (int)want[m].rm_eo);
			wrong++;
			break;
		}
		regfree(&r);
	}
	printf("%d matches, %d without\n", found, none);
	ATF_CHECK(found > 1000 && none > 1000);
}

#define	SPEC(name, descr, locale, which)				\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr", descr);				\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	ATF_REQUIRE(setlocale(LC_CTYPE, locale) != NULL);		\
	state = (uint64_t)atf_tc_get_config_var_as_long_wd(tc, "seed",	\
	    1);								\
	compare(which, 10000, 4);					\
}

SPEC(ere, "Random EREs match as XBD 9.1 says", "C", REG_EXTENDED)
SPEC(bre, "Random BREs match as XBD 9.1 says", "C", 0)
SPEC(ere_utf8, "Random EREs match as XBD 9.1 says, in UTF-8", "en_US.UTF-8",
    REG_EXTENDED)

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, ere);
	ATF_TP_ADD_TC(tp, bre);
	ATF_TP_ADD_TC(tp, ere_utf8);

	return atf_no_error();
}
