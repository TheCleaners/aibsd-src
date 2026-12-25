/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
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
 * The patterns, and looking for lines that match.
 *
 * All patterns together are made into as few regular expressions as
 * possible, and those go over many lines at once: regexec(3) takes the same
 * time for each byte whether it looks for one thing or for a thousand, and
 * passes quickly over what cannot match.
 *
 * Patterns without special characters are kept apart, whether they came
 * with -F or not.  They are strings of bytes, so that the locale does not
 * matter unless -i or -w is given, and what they have in common at the start
 * is written once: "foobar" and "foot" become "foo(?:bar|t)".  With -x, a
 * table of them tells whether a line is one.
 *
 * These have to be asked about one line at a time:
 *  - patterns with back-references, each on its own, as the numbers would
 *    be wrong and the time not linear otherwise;
 *  - patterns with "\`" or "\'", which match at the ends of the subject;
 *  - any that turn out to match across the end of a line;
 *  - all but strings with -z, where newlines are ordinary characters;
 *  - all in the multibyte encodings in which one cannot tell from the
 *    middle of a text where a character starts.
 */

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <err.h>
#include <errno.h>
#include <langinfo.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "grep.h"

/* A pattern as given. */
struct pat {
	const char	*p;
	size_t		 len;
};

struct list {
	struct pat	*v;
	size_t		 n, size;
};

/* A regular expression under construction. */
struct text {
	char		*p;
	size_t		 len, size;
	bool		 ere;
};

/* Something that finds matches. */
struct matcher {
	regex_t		 re;
	bool		 table;		/* look in the table instead */
	bool		 byline;	/* one line at a time */
	/* find_lines(): no line before pos matches; does the one there? */
	const char	*pos, *to;
	bool		 hit;
	/* find_match(): the next match in this line */
	const char	*so, *eo;
	enum { UNKNOWN, NONE, FOUND } next;
};

static struct list	 given;
static struct matcher	*matchers;
static size_t		 nmatchers;
static bool		 matchall;	/* there is an empty pattern */
static bool		 marks;		/* which part of a line matches? */
static bool		 multibyte;	/* neither single bytes nor UTF-8 */

/* The table for -x: a power of two in size, at most half full. */
static struct pat	*table;
static size_t		 tablemask, longest;

static void
append(struct list *l, const char *p, size_t len)
{

	if (l->n == l->size) {
		l->size = l->size * 2 + 16;
		if (l->size > SIZE_MAX / sizeof(*l->v))
			errc(2, ENOMEM, NULL);
		l->v = grep_realloc(l->v, l->size * sizeof(*l->v));
	}
	l->v[l->n++] = (struct pat){ p, len };
}

/*
 * Add the patterns in a string, one on each line.  The string must stay.
 */
void
add_patterns(const char *p, size_t len)
{
	const char *const end = p + len;
	const char *nl;

	while ((nl = memchr(p, '\n', (size_t)(end - p))) != NULL) {
		append(&given, p, (size_t)(nl - p));
		p = nl + 1;
	}
	append(&given, p, (size_t)(end - p));
}

/*
 * The length of the character at p, or 0 if there is none.
 */
static size_t
charlen(const char *p, const char *end)
{
	mbstate_t st;
	size_t n;

	if ((unsigned char)*p < 0x80 && !multibyte)
		return 1;
	memset(&st, 0, sizeof(st));
	n = mbrlen(p, (size_t)(end - p), &st);
	return n == (size_t)-1 || n == (size_t)-2 ? 0 : n == 0 ? 1 : n;
}

static bool
isvalid(const char *p, size_t len)
{
	const char *const end = p + len;
	size_t n;

	for (; p < end; p += n)
		if ((n = charlen(p, end)) == 0)
			return false;
	return true;
}

/*
 * Writing regular expressions.
 */

static void
put(struct text *t, const char *p, size_t len)
{

	if (t->size - t->len < len) {
		if (len > SIZE_MAX / 4 || t->size > SIZE_MAX / 4)
			errc(2, ENOMEM, NULL);
		t->size = t->size * 2 + len + 64;
		t->p = grep_realloc(t->p, t->size);
	}
	if (len != 0)
		memcpy(t->p + t->len, p, len);
	t->len += len;
}

/* Write an operator, which in a basic one has some backslashes. */
static void
op(struct text *t, const char *s)
{

	for (; *s != '\0'; s++) {
		if (!t->ere && strchr("(?)|{}", *s) != NULL)
			put(t, "\\", 1);
		put(t, s, 1);
	}
}

/* What goes before and after everything. */
static void
prologue(struct text *t)
{

	if (xflag)
		op(t, "^(?:");
	else if (wflag)
		op(t, "\\b{start-half}(?:");
}

static void
epilogue(struct text *t)
{

	if (xflag)
		op(t, ")$");
	else if (wflag)
		op(t, ")\\b{end-half}");
}

/* Write the characters of a string that stand for themselves. */
static void
quote(struct text *t, const char *p, size_t len)
{
	const char *const end = p + len;
	size_t n;

	for (; p < end; p += n) {
		n = charlen(p, end);
		if (n <= 1) {
			n = 1;
			if (*p != '\0' && strchr("\\.[*^$+?{|()", *p) != NULL)
				put(t, "\\", 1);
		}
		put(t, p, n);
	}
}

/*
 * Compile what t has.  flags are those that differ.
 */
static int
compile(struct text *t, int flags, bool byline)
{
	struct matcher *m;
	int error;

	matchers = grep_realloc(matchers, (nmatchers + 1) * sizeof(*matchers));
	m = &matchers[nmatchers];
	memset(m, 0, sizeof(*m));
	m->byline = byline || multibyte;
	put(t, "", 1);		/* not a null pointer */
	m->re.re_endp = t->p + --t->len;
	error = regcomp(&m->re, t->p, flags | REG_PEND | REG_COMPOSE |
	    (t->ere ? REG_EXTENDED : 0) | (iflag ? REG_ICASE : 0) |
	    (fileeol == '\n' ? REG_NEWLINE : 0));
	if (error == 0)
		nmatchers++;
	return error;
}

static void __dead
badpattern(int error, const regex_t *re, const struct pat *p)
{
	char msg[256];

	regerror(error, re, msg, sizeof(msg));
	if (p != NULL && p->len < 256)
		errx(2, "%.*s: %s", (int)p->len, p->p, msg);
	errx(2, "%s", msg);
}

/*
 * Patterns that are strings.
 */

static int
compare(const void *va, const void *vb)
{
	const struct pat *a = va, *b = vb;
	const int c = memcmp(a->p, b->p, a->len < b->len ? a->len : b->len);

	return c != 0 ? c : a->len < b->len ? -1 : a->len > b->len;
}

/* Sort, and leave out what is there twice. */
static void
sort(struct list *l)
{
	size_t i, n;

	if (l->n < 2)
		return;
	qsort(l->v, l->n, sizeof(*l->v), compare);
	for (i = n = 1; i < l->n; i++)
		if (compare(&l->v[n - 1], &l->v[i]) != 0)
			l->v[n++] = l->v[i];
	l->n = n;
}

/* Strings from lo to hi that are the same up to len. */
struct branch {
	size_t		 lo, hi, len;
	bool		 first;		/* no alternative written yet */
};

/*
 * Write the sorted strings from lo to hi as one RE, where what several start
 * with comes once.
 */
static void
tree(struct text *t, const struct list *l, size_t lo, size_t hi)
{
	struct branch *stack = NULL, *b;
	const struct pat *v = l->v;
	size_t depth = 0, size = 0, len = 0, end, n, i;

	for (;;) {
		/* All from lo to hi agree on what the first and last do. */
		for (end = len; end < v[lo].len; end += n) {
			n = charlen(v[lo].p + end, v[lo].p + v[lo].len);
			if (n == 0)
				n = 1;
			if (v[hi - 1].len - end < n || memcmp(v[lo].p + end,
			    v[hi - 1].p + end, n) != 0)
				break;
		}
		quote(t, v[lo].p + len, end - len);
		/* A line with a longer one has the shorter one as well. */
		if (hi - lo > 1 && !(v[lo].len == end && !marks && !wflag &&
		    !xflag)) {
			if (depth == size) {
				size = size * 2 + 16;
				stack = grep_realloc(stack, size *
				    sizeof(*stack));
			}
			op(t, "(?:");
			b = &stack[depth++];
			*b = (struct branch){ lo, hi, end, true };
			if (v[lo].len == end) {
				/* One is all of it: an empty alternative. */
				b->lo++;
				b->first = false;
			}
		}
		/* Go on with the next alternative of the last branch. */
		while (depth != 0 && stack[depth - 1].lo ==
		    stack[depth - 1].hi) {
			op(t, ")");
			depth--;
		}
		if (depth == 0)
			break;
		b = &stack[depth - 1];
		if (!b->first)
			op(t, "|");
		b->first = false;
		len = b->len;
		lo = b->lo;
		n = charlen(v[lo].p + len, v[lo].p + v[lo].len);
		if (n == 0)
			n = 1;
		for (i = lo + 1; i < b->hi && v[i].len - len >= n &&
		    memcmp(v[i].p + len, v[lo].p + len, n) == 0; i++)
			continue;
		b->lo = hi = i;
	}
	free(stack);
}

/* Compile sorted strings, in several parts if they are too many. */
static void
strings(const struct list *l, size_t lo, size_t hi, bool byline)
{
	struct text t = { .ere = true };
	int error;

	prologue(&t);
	tree(&t, l, lo, hi);
	epilogue(&t);
	error = compile(&t, 0, byline);
	free(t.p);
	if (error == REG_ESPACE && hi - lo > 1) {
		strings(l, lo, lo + (hi - lo) / 2, byline);
		strings(l, lo + (hi - lo) / 2, hi, byline);
	} else if (error != 0)
		badpattern(error, NULL, NULL);
}

/* The same, but as bytes. */
static void
bytestrings(struct list *l)
{
	const bool was = multibyte;
	char *old;

	if (l->n == 0)
		return;
	old = grep_strdup(setlocale(LC_CTYPE, NULL));
	(void)setlocale(LC_CTYPE, "C");
	multibyte = false;
	sort(l);
	strings(l, 0, l->n, fileeol != '\n' && (xflag || wflag));
	multibyte = was;
	(void)setlocale(LC_CTYPE, old);
	free(old);
}

static size_t
hash(const char *p, size_t len)
{
	uint32_t h = 2166136261U;

	while (len-- > 0)
		h = (h ^ (unsigned char)*p++) * 16777619U;
	return h ^ (h >> 15);
}

static struct pat *
lookup(const char *p, size_t len)
{
	size_t i;

	for (i = hash(p, len) & tablemask; table[i].p != NULL;
	    i = (i + 1) & tablemask)
		if (table[i].len == len && memcmp(table[i].p, p, len) == 0)
			break;
	return &table[i];
}

static void
maketable(const struct list *l)
{
	size_t i, size;

	if (l->n > SIZE_MAX / 4 / sizeof(*table))
		errc(2, ENOMEM, NULL);
	for (size = 16; size / 2 < l->n; size *= 2)
		continue;
	table = grep_malloc(size * sizeof(*table));
	memset(table, 0, size * sizeof(*table));
	tablemask = size - 1;
	for (i = 0; i < l->n; i++) {
		*lookup(l->v[i].p, l->v[i].len) = l->v[i];
		if (l->v[i].len > longest)
			longest = l->v[i].len;
	}
	matchers = grep_realloc(matchers, (nmatchers + 1) * sizeof(*matchers));
	memset(&matchers[nmatchers], 0, sizeof(*matchers));
	matchers[nmatchers].table = true;
	matchers[nmatchers++].byline = true;
}

/*
 * Patterns that are regular expressions.
 */

/*
 * Is the pattern just a string?  Then write that.
 */
static bool
isstring(const struct pat *p, struct text *t)
{
	const char *const end = p->p + p->len;
	const char *s;
	size_t n;

	t->len = 0;
	for (s = p->p; s < end; s += n) {
		if ((n = charlen(s, end)) == 0)
			n = 1;
		if (n == 1 && *s != '\0') {
			if (strchr(t->ere ? ".[*^$+?{|()" : ".[*^$", *s) !=
			    NULL)
				return false;
			if (*s == '\\') {
				if (++s == end || *s == '\0' || strchr(t->ere ?
				    "\\.[]*^$+?{}|()/-\"#%&,:;=@~!" :
				    "\\.[]*^$/-\"#%&,:;=@~!", *s) == NULL)
					return false;
			}
		}
		put(t, s, n);
	}
	return true;
}

/*
 * Copy a valid RE.  In an extended one, a ')' without its '(' is an ordinary
 * character, but would not be one in parentheses, so write it as "\)".
 * Look for back-references and for "\`" and "\'" on the way; to find some
 * where there are none does no harm.
 */
static void
copy(struct text *t, const struct pat *p, bool *backref, bool *ends)
{
	const char *const end = p->p + p->len;
	const char *s, *start;
	size_t n, depth = 0;
	char c;

	*backref = *ends = false;
	t->len = 0;
	for (s = p->p; s < end; s += n) {
		if ((n = charlen(s, end)) != 1) {
			put(t, s, n == 0 ? ++n : n);
			continue;
		}
		switch (*s) {
		case '\\':
			if (end - s == 1)
				break;
			if (s[1] >= '1' && s[1] <= '9')
				*backref = true;
			if (s[1] == '`' || s[1] == '\'')
				*ends = true;
			n += charlen(s + 1, end);
			break;
		case '[':
			start = s++;
			if (s < end && *s == '^')
				s++;
			if (s < end && *s == ']')
				s++;
			while (s < end && *s != ']') {
				if (*s == '[' && end - s > 1 &&
				    (s[1] == ':' || s[1] == '.' ||
				    s[1] == '=')) {
					/* The name may be ']' itself. */
					c = s[1];
					for (s += 3; s < end - 1 &&
					    !(s[0] == c && s[1] == ']'); s++)
						continue;
					s += 2;
				} else {
					n = charlen(s, end);
					s += n == 0 ? 1 : n;
				}
			}
			n = (size_t)(end - start);
			if (s < end)
				n = (size_t)(s + 1 - start);
			s = start;
			break;
		case '(':
			depth++;
			break;
		case ')':
			if (t->ere && depth == 0)
				put(t, "\\", 1);
			else if (depth != 0)
				depth--;
			break;
		}
		put(t, s, n);
	}
}

/* Compile some of the REs as one, or in several parts if that is too much. */
static void
join(const struct list *l, size_t lo, size_t hi, bool ere, bool byline)
{
	struct text t = { .ere = ere };
	const bool group = hi - lo > 1;
	size_t i;
	int error;

	prologue(&t);
	for (i = lo; i < hi; i++) {
		if (group)
			op(&t, i == lo ? "(?:" : "|(?:");
		put(&t, l->v[i].p, l->v[i].len);
		if (group)
			op(&t, ")");
	}
	epilogue(&t);
	error = compile(&t, 0, byline);
	free(t.p);
	if (error == REG_ESPACE && group) {
		join(l, lo, lo + (hi - lo) / 2, ere, byline);
		join(l, lo + (hi - lo) / 2, hi, ere, byline);
	} else if (error != 0)
		badpattern(error, NULL, &l->v[lo]);
}

void
compile_patterns(void)
{
	struct list bytes = { 0 }, chars = { 0 }, res = { 0 }, ends = { 0 };
	struct text t = { .ere = grepbehave == GREP_EXTENDED };
	struct pat p;
	const char *cs;
	char *s;
	regex_t re;
	size_t i;
	bool backref, buffer, string;
	int error;

	cs = nl_langinfo(CODESET);
	multibyte = MB_CUR_MAX > 1 && (cs == NULL || strcmp(cs, "UTF-8") != 0);
	marks = printing && !vflag && (oflag || color != NULL);

	for (i = 0; i < given.n; i++) {
		p = given.v[i];
		if (p.len == 0 && !wflag && !xflag) {
			matchall = true;
			continue;
		}
		string = grepbehave == GREP_FIXED;
		if (!string && (string = isstring(&p, &t))) {
			s = grep_malloc(t.len + 1);
			if (t.len != 0)
				memcpy(s, t.p, t.len);
			p = (struct pat){ s, t.len };
		}
		if (string) {
			/* No line contains what ends lines. */
			if (memchr(p.p, fileeol, p.len) != NULL)
				continue;
			if ((iflag || ((wflag || multibyte) && !xflag)) &&
			    isvalid(p.p, p.len))
				append(&chars, p.p, p.len);
			else
				append(&bytes, p.p, p.len);
			continue;
		}
		/* Report errors in the pattern itself. */
		re.re_endp = p.p + p.len;
		if ((error = regcomp(&re, p.p, REG_PEND |
		    (t.ere ? REG_EXTENDED : 0) | (iflag ? REG_ICASE : 0) |
		    (fileeol == '\n' ? REG_NEWLINE : 0))) != 0)
			badpattern(error, &re, &p);
		regfree(&re);
		copy(&t, &p, &backref, &buffer);
		s = memcpy(grep_malloc(t.len + 1), t.p, t.len);
		if (backref) {
			struct list one = { 0 };

			append(&one, s, t.len);
			join(&one, 0, 1, t.ere, true);
			free(one.v);
		} else
			append(buffer ? &ends : &res, s, t.len);
	}
	free(t.p);
	if (matchall && !marks)
		return;

	if (chars.n != 0) {
		sort(&chars);
		strings(&chars, 0, chars.n, fileeol != '\n');
	}
	if (xflag && !iflag && bytes.n != 0)
		maketable(&bytes);
	else
		bytestrings(&bytes);
	if (res.n != 0)
		join(&res, 0, res.n, t.ere, fileeol != '\n');
	if (ends.n != 0)
		join(&ends, 0, ends.n, t.ere, true);
	free(bytes.v);
	free(chars.v);
	free(res.v);
	free(ends.v);
}

/*
 * Matching.
 */

static bool
search(const struct matcher *m, const char *line, const char *from,
    const char *end, size_t nmatch, regmatch_t *pm)
{
	int error;

	pm->rm_so = from - line;
	pm->rm_eo = end - line;
	error = regexec(&m->re, line, nmatch, pm, REG_STARTEND |
	    (from != line ? REG_NOTBOL : 0));
	if (error != 0 && error != REG_NOMATCH)
		badpattern(error, &m->re, NULL);
	return error == 0;
}

/* Look for a line from pos on that matches, but only up to end. */
static bool
advance(struct matcher *m, const char *end)
{
	const char *beg = m->pos, *p;
	regmatch_t pm;

	while (beg < end && !m->byline) {
		if (!search(m, beg, beg, end - 1, 1, &pm)) {
			beg = end;
			break;
		}
		for (p = beg + pm.rm_so; p != beg && p[-1] != fileeol; p--)
			continue;
		m->to = memchr(beg + pm.rm_so, fileeol,
		    (size_t)(end - beg - pm.rm_so));
		m->pos = p;
		if (beg + pm.rm_eo <= m->to++)
			return m->hit = true;
		/* That was no match in a line, but there may be one. */
		m->byline = true;
		beg = p;
	}
	for (; beg < end; beg = m->to) {
		p = memchr(beg, fileeol, (size_t)(end - beg));
		m->to = p + 1;
		if (m->table ? (size_t)(p - beg) <= longest &&
		    lookup(beg, (size_t)(p - beg))->p != NULL :
		    search(m, beg, beg, p, 0, &pm)) {
			m->pos = beg;
			return m->hit = true;
		}
	}
	m->pos = end;
	return false;
}

/* The next lines are somewhere else in memory. */
void
new_text(void)
{
	size_t i;

	for (i = 0; i < nmatchers; i++) {
		matchers[i].pos = NULL;
		matchers[i].hit = false;
	}
}

/*
 * Find the first lines that match between beg and end, both of which are
 * starts of lines.  beg must not go back without new_text().
 */
bool
find_lines(const char *beg, const char *end, const char **from,
    const char **to)
{
	struct matcher *m, *best = NULL;

	if (matchall) {
		*from = beg;
		*to = end;
		return true;
	}
	for (m = matchers; m < matchers + nmatchers; m++) {
		if (m->pos == NULL || m->pos < beg) {
			m->pos = beg;
			m->hit = false;
		}
		/* What the others found is as far as it matters. */
		if (m->pos < end && (m->hit || advance(m, end))) {
			best = m;
			end = m->pos;
		}
	}
	if (best == NULL)
		return false;
	*from = best->pos;
	*to = best->to;
	return true;
}

/* find_match() will be asked about another line. */
void
new_line(void)
{
	size_t i;

	for (i = 0; i < nmatchers; i++)
		matchers[i].next = UNKNOWN;
}

/*
 * Find the first match in a line that starts at or after from and is not
 * empty, the longest if there are several.
 */
bool
find_match(const char *line, const char *end, const char *from,
    const char **so, const char **eo)
{
	struct matcher *m, *best;
	regmatch_t pm;
	size_t n;

	for (;;) {
		best = NULL;
		for (m = matchers; m < matchers + nmatchers; m++) {
			if (m->next == NONE)
				continue;
			if (m->next == UNKNOWN || m->so < from) {
				if (m->table) {
					pm.rm_so = 0;
					pm.rm_eo = end - line;
					m->next = from == line &&
					    (size_t)(end - line) <= longest &&
					    lookup(line, (size_t)(end - line))
					    ->p != NULL ? FOUND : NONE;
				} else
					m->next = search(m, line, from, end, 1,
					    &pm) ? FOUND : NONE;
				if (m->next == NONE)
					continue;
				m->so = line + pm.rm_so;
				m->eo = line + pm.rm_eo;
			}
			if (best == NULL || m->so < best->so ||
			    (m->so == best->so && m->eo > best->eo))
				best = m;
		}
		if (best == NULL)
			return false;
		if (best->so != best->eo) {
			*so = best->so;
			*eo = best->eo;
			return true;
		}
		if (best->so == end)
			return false;
		n = charlen(best->so, end);
		from = best->so + (n == 0 ? 1 : n);
	}
}
