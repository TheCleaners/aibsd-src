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
 * The pattern: a string becomes a tree.
 *
 * What POSIX leaves undefined is an error here unless implementations
 * agree on a useful meaning; regex(3), IMPLEMENTATION CHOICES, lists it
 * all.  There is no recursion: open groups are kept on a list, so nesting
 * is limited by memory only.
 */

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "namespace.h"
#include <locale.h>
#include <stdlib.h>
#include <string.h>

#include "regimpl.h"

#if defined(_LIBC) && !HAVE_NBTOOL_CONFIG_H
#include "setlocale_local.h"
#include "collate_local.h"
#define	EQUIVALENCE_CLASSES
#endif

#define	MAXNAME		32		/* of a character class */

#define	NOSUBEXP	0		/* REG_COMPOSE's "(?:" */

/* An open group, and the branch being parsed in it. */
struct frame {
	struct frame	*up;
	struct re_node	*alts, **altp;	/* finished branches */
	struct re_node	*cat, **catp;	/* pieces of this branch */
	uint32_t	 group;
};

struct parser {
	struct re_guts	*g;
	struct re_arena	 tmp;
	const uint32_t	*p, *start, *end;
	struct frame	*f;
	uint32_t	 ngroups;	/* opened */
	uint16_t	 closed;	/* groups 1 to 9 that are complete */
	bool		 ere, icase, newline, minimal, compose;
	uint32_t	 asets;
	uint32_t	*sethash;	/* by contents; index + 1 */
	uint32_t	 nsethash;
};

/* The set under construction. */
struct setbuf {
	struct re_range	*ranges;
	wctype_t	*types;
	size_t		 nranges, aranges, ntypes, atypes;
	int		 error;
};

/*
 * The names of the portable character set that a collating symbol or an
 * equivalence class may use (XBD 6.1).
 */
static const struct {
	const char	 name[21];
	char		 code;
} names[] = {
	{ "NUL", '\0' }, { "SOH", '\001' }, { "STX", '\002' },
	{ "ETX", '\003' }, { "EOT", '\004' }, { "ENQ", '\005' },
	{ "ACK", '\006' }, { "BEL", '\007' }, { "alert", '\007' },
	{ "BS", '\010' }, { "backspace", '\010' }, { "HT", '\011' },
	{ "tab", '\011' }, { "LF", '\012' }, { "newline", '\012' },
	{ "VT", '\013' }, { "vertical-tab", '\013' }, { "FF", '\014' },
	{ "form-feed", '\014' }, { "CR", '\015' },
	{ "carriage-return", '\015' }, { "SO", '\016' }, { "SI", '\017' },
	{ "DLE", '\020' }, { "DC1", '\021' }, { "DC2", '\022' },
	{ "DC3", '\023' }, { "DC4", '\024' }, { "NAK", '\025' },
	{ "SYN", '\026' }, { "ETB", '\027' }, { "CAN", '\030' },
	{ "EM", '\031' }, { "SUB", '\032' }, { "ESC", '\033' },
	{ "IS4", '\034' }, { "FS", '\034' }, { "IS3", '\035' },
	{ "GS", '\035' }, { "IS2", '\036' }, { "RS", '\036' },
	{ "IS1", '\037' }, { "US", '\037' }, { "space", ' ' },
	{ "exclamation-mark", '!' }, { "quotation-mark", '"' },
	{ "number-sign", '#' }, { "dollar-sign", '$' },
	{ "percent-sign", '%' }, { "ampersand", '&' },
	{ "apostrophe", '\'' }, { "left-parenthesis", '(' },
	{ "right-parenthesis", ')' }, { "asterisk", '*' },
	{ "plus-sign", '+' }, { "comma", ',' }, { "hyphen", '-' },
	{ "hyphen-minus", '-' }, { "period", '.' }, { "full-stop", '.' },
	{ "slash", '/' }, { "solidus", '/' }, { "zero", '0' },
	{ "one", '1' }, { "two", '2' }, { "three", '3' }, { "four", '4' },
	{ "five", '5' }, { "six", '6' }, { "seven", '7' },
	{ "eight", '8' }, { "nine", '9' }, { "colon", ':' },
	{ "semicolon", ';' }, { "less-than-sign", '<' },
	{ "equals-sign", '=' }, { "greater-than-sign", '>' },
	{ "question-mark", '?' }, { "commercial-at", '@' },
	{ "left-square-bracket", '[' }, { "backslash", '\\' },
	{ "reverse-solidus", '\\' }, { "right-square-bracket", ']' },
	{ "circumflex", '^' }, { "circumflex-accent", '^' },
	{ "underscore", '_' }, { "low-line", '_' }, { "grave-accent", '`' },
	{ "left-brace", '{' }, { "left-curly-bracket", '{' },
	{ "vertical-line", '|' }, { "right-brace", '}' },
	{ "right-curly-bracket", '}' }, { "tilde", '~' }, { "DEL", '\177' },
};

bool
__regex_isword(uint32_t wc)
{

	return wc != RE_BADCHAR && (wc == '_' || iswalnum((wint_t)wc));
}

/* Is the pattern, n characters on, at character c? */
static inline bool
at(const struct parser *ps, size_t n, uint32_t c)
{

	return (size_t)(ps->end - ps->p) > n && ps->p[n] == c;
}

/* Is a BRE at \c? */
static inline bool
atesc(const struct parser *ps, uint32_t c)
{

	return at(ps, 0, '\\') && at(ps, 1, c);
}

/*
 * Nodes.
 */

static struct re_node *
newnode(struct parser *ps, enum re_type type, uint32_t arg)
{
	struct re_node *n;

	n = __regex_alloc(&ps->g->mem, 1, sizeof(*n));
	if (n == NULL)
		return NULL;
	n->type = (uint8_t)type;
	n->arg = arg;
	n->mingroup = UINT32_MAX;
	n->min = n->max = 1;
	switch (type) {
	case RE_EMPTY:
		n->flags = RN_NULLABLE;
		break;
	case RE_SET:
		n->size = 1;
		n->width = 1;
		break;
	case RE_ASSERT:
		n->size = 1;
		n->flags = RN_NULLABLE | RN_ASSERTS;
		if (arg == RE_BOS || (arg == RE_BOL && !ps->newline))
			n->flags |= RN_ANCHORED;
		break;
	case RE_BACKREF:
		/* The automaton takes any string for it. */
		n->size = 3;
		n->width = RE_VARIES;
		n->flags = RN_NULLABLE;
		n->refs = (uint16_t)(1U << arg);
		break;
	default:
		break;
	}
	return n;
}

static uint32_t
addsize(uint32_t a, uint64_t b)
{

	return a + b > RE_MAXPROG ? RE_MAXPROG + 1 : (uint32_t)(a + b);
}

static uint32_t
addwidth(uint32_t a, uint64_t b)
{

	return a == RE_VARIES || a + b >= RE_VARIES ? RE_VARIES :
	    (uint32_t)(a + b);
}

/* A group, sequence or alternation of the operands in sub. */
static struct re_node *
join(struct parser *ps, enum re_type type, struct re_node *sub, uint32_t arg)
{
	struct re_node *n, *s;
	bool lead = true;

	if ((n = newnode(ps, type, arg)) == NULL)
		return NULL;
	n->sub = sub;
	n->size = 0;
	n->flags = type == RE_ALT ? RN_ANCHORED : RN_NULLABLE;
	for (s = sub; s != NULL; s = s->next) {
		n->size = addsize(n->size, s->size);
		n->refs |= s->refs;
		n->groups |= s->groups;
		n->ngroups += s->ngroups;
		n->flags |= s->flags & (RN_MINIMAL | RN_ASSERTS);
		if (s->mingroup < n->mingroup)
			n->mingroup = s->mingroup;
		if (type == RE_ALT) {
			n->flags |= s->flags & RN_NULLABLE;
			if (!(s->flags & RN_ANCHORED))
				n->flags &= (uint8_t)~RN_ANCHORED;
			if (s->next != NULL)
				n->size = addsize(n->size, 2);
			if (s == sub)
				n->width = s->width;
			else if (n->width != s->width)
				n->width = RE_VARIES;
		} else {
			if (!(s->flags & RN_NULLABLE))
				n->flags &= (uint8_t)~RN_NULLABLE;
			if (lead && (s->flags & RN_ANCHORED))
				n->flags |= RN_ANCHORED;
			lead = false;
			n->width = s->width == RE_VARIES ? RE_VARIES :
			    addwidth(n->width, s->width);
		}
	}
	if (type == RE_GROUP) {
		n->mingroup = arg;
		n->ngroups++;
		if (arg < 10)
			n->groups |= (uint16_t)(1U << arg);
	}
	return n;
}

static struct re_node *
repeat(struct parser *ps, struct re_node *sub, int min, int max, bool minimal)
{
	const uint64_t b = sub->size;
	struct re_node *n;

	if ((n = newnode(ps, RE_REP, 0)) == NULL)
		return NULL;
	n->sub = sub;
	n->min = (int16_t)min;
	n->max = (int16_t)max;
	n->minimal = minimal && min != max;
	n->refs = sub->refs;
	n->groups = sub->groups;
	n->ngroups = sub->ngroups;
	n->mingroup = sub->mingroup;
	n->flags = sub->flags & (RN_ASSERTS | RN_NULLABLE | RN_MINIMAL);
	if (min == 0)
		n->flags |= RN_NULLABLE;
	else
		n->flags |= sub->flags & RN_ANCHORED;
	if (n->minimal)
		n->flags |= RN_MINIMAL;
	/* The layout is described in regprog.c. */
	n->size = 0;
	if (max == RE_INFINITE)
		n->size = addsize(0, min == 0 ? b + 2 : b * (unsigned)min + 1);
	else
		n->size = addsize(0, b * (unsigned)min +
		    (b + 1) * (unsigned)(max - min));
	if (max == 0) {
		n->width = 0;
		n->flags = RN_NULLABLE;
	} else if (sub->width == 0 || (min == max && sub->width != RE_VARIES))
		n->width = addwidth(0, (uint64_t)sub->width * (unsigned)min);
	else
		n->width = RE_VARIES;
	return n;
}

/*
 * Sets of characters.
 */

static int
compare_ranges(const void *va, const void *vb)
{
	const struct re_range *a = va, *b = vb;

	if (a->lo != b->lo)
		return a->lo < b->lo ? -1 : 1;
	return a->hi < b->hi ? -1 : a->hi > b->hi;
}

static void
addrange(struct setbuf *b, uint32_t lo, uint32_t hi)
{
	struct re_range *r;
	size_t n;

	if (b->error != 0)
		return;
	if (b->nranges != 0 && lo >= b->ranges[b->nranges - 1].lo &&
	    lo <= b->ranges[b->nranges - 1].hi + 1) {
		if (hi > b->ranges[b->nranges - 1].hi)
			b->ranges[b->nranges - 1].hi = hi;
		return;
	}
	if (b->nranges == b->aranges) {
		n = b->aranges == 0 ? 8 : b->aranges * 2;
		if ((r = realloc(b->ranges, n * sizeof(*r))) == NULL) {
			b->error = REG_ESPACE;
			return;
		}
		b->ranges = r;
		b->aranges = n;
	}
	b->ranges[b->nranges++] = (struct re_range){ lo, hi };
}

/* One character, with its case counterparts under REG_ICASE. */
static void
addchar(const struct parser *ps, struct setbuf *b, uint32_t wc)
{
	uint32_t lower, upper;

	addrange(b, wc, wc);
	if (!ps->icase)
		return;
	lower = (uint32_t)towlower((wint_t)wc);
	upper = (uint32_t)towupper((wint_t)wc);
	if (lower != wc)
		addrange(b, lower, lower);
	if (upper != wc)
		addrange(b, upper, upper);
}

static void
addtype(struct setbuf *b, wctype_t t)
{
	wctype_t *types;
	size_t n;

	if (b->error != 0)
		return;
	if (b->ntypes == b->atypes) {
		n = b->atypes == 0 ? 4 : b->atypes * 2;
		if ((types = realloc(b->types, n * sizeof(*types))) == NULL) {
			b->error = REG_ESPACE;
			return;
		}
		b->types = types;
		b->atypes = n;
	}
	b->types[b->ntypes++] = t;
}

static uint32_t
hashset(const struct re_set *s)
{
	uint32_t h = 2166136261U, i;

	h = (h ^ (s->negated | s->icase << 1 | s->nonewline << 2 |
	    s->all << 3)) * 16777619U;
	for (i = 0; i < s->nranges; i++) {
		h = (h ^ s->ranges[i].lo) * 16777619U;
		h = (h ^ s->ranges[i].hi) * 16777619U;
	}
	return h ^ (h >> 15);
}

static bool
sameset(const struct re_set *a, const struct re_set *b)
{

	return a->nranges == b->nranges && a->ntypes == b->ntypes &&
	    a->negated == b->negated && a->icase == b->icase &&
	    a->nonewline == b->nonewline && a->all == b->all &&
	    (a->nranges == 0 || memcmp(a->ranges, b->ranges,
	    a->nranges * sizeof(*a->ranges)) == 0) &&
	    (a->ntypes == 0 || memcmp(a->types, b->types,
	    a->ntypes * sizeof(*a->types)) == 0);
}

/* Enter *s, unless an equal set is there; give its number. */
static int
internset(struct parser *ps, struct re_set *s, uint32_t *no)
{
	struct re_guts *g = ps->g;
	struct re_range *ranges = NULL;
	wctype_t *types = NULL;
	struct re_set *sets;
	uint32_t h, i, n, *hash;

	if (g->nsets * 2 >= ps->nsethash) {
		n = ps->nsethash == 0 ? 32 : ps->nsethash * 2;
		if ((hash = calloc(n, sizeof(*hash))) == NULL)
			return REG_ESPACE;
		for (i = 0; i < g->nsets; i++) {
			h = hashset(&g->sets[i]);
			while (hash[h & (n - 1)] != 0)
				h++;
			hash[h & (n - 1)] = i + 1;
		}
		free(ps->sethash);
		ps->sethash = hash;
		ps->nsethash = n;
	}
	for (h = hashset(s); (i = ps->sethash[h & (ps->nsethash - 1)]) != 0;
	    h++)
		if (sameset(&g->sets[i - 1], s)) {
			*no = i - 1;
			return 0;
		}
	if (s->nranges != 0) {
		ranges = __regex_alloc(&g->mem, s->nranges, sizeof(*ranges));
		if (ranges == NULL)
			return REG_ESPACE;
		memcpy(ranges, s->ranges, s->nranges * sizeof(*ranges));
	}
	if (s->ntypes != 0) {
		types = __regex_alloc(&g->mem, s->ntypes, sizeof(*types));
		if (types == NULL)
			return REG_ESPACE;
		memcpy(types, s->types, s->ntypes * sizeof(*types));
	}
	if (g->nsets == ps->asets) {
		n = ps->asets == 0 ? 16 : ps->asets * 2;
		if ((sets = realloc(g->sets, n * sizeof(*sets))) == NULL)
			return REG_ESPACE;
		g->sets = sets;
		ps->asets = n;
	}
	g->sets[g->nsets] = *s;
	g->sets[g->nsets].ranges = ranges;
	g->sets[g->nsets].types = types;
	ps->sethash[h & (ps->nsethash - 1)] = ++g->nsets;
	*no = g->nsets - 1;
	return 0;
}

/* Make a node of the set in b, and free b. */
static int
setnode(struct parser *ps, struct setbuf *b, bool negated, bool icase,
    struct re_node **np)
{
	struct re_set s;
	uint32_t no = 0;
	size_t i, n;
	int error = b->error;

	if (error == 0) {
		if (b->nranges > 1)
			qsort(b->ranges, b->nranges, sizeof(*b->ranges),
			    compare_ranges);
		for (i = n = 0; i < b->nranges; i++) {
			if (n != 0 && b->ranges[i].lo <=
			    (uint64_t)b->ranges[n - 1].hi + 1) {
				if (b->ranges[i].hi > b->ranges[n - 1].hi)
					b->ranges[n - 1].hi = b->ranges[i].hi;
			} else
				b->ranges[n++] = b->ranges[i];
		}
		memset(&s, 0, sizeof(s));
		s.ranges = b->ranges;
		s.nranges = (uint32_t)n;
		s.types = b->types;
		s.ntypes = (uint32_t)b->ntypes;
		s.negated = negated;
		s.icase = icase;
		/* "any form of a non-matching list", regcomp(3p) */
		s.nonewline = negated && ps->newline;
		error = internset(ps, &s, &no);
	}
	free(b->ranges);
	free(b->types);
	if (error == 0 && (*np = newnode(ps, RE_SET, no)) == NULL)
		error = REG_ESPACE;
	return error;
}

static int
charnode(struct parser *ps, uint32_t wc, struct re_node **np)
{
	struct setbuf b;

	memset(&b, 0, sizeof(b));
	addchar(ps, &b, wc);
	return setnode(ps, &b, false, false, np);
}

/* [:name:] by name, negated for \W and the like; '_' for \w. */
static int
typenode(struct parser *ps, const char *name, bool negated, bool underscore,
    struct re_node **np)
{
	struct setbuf b;

	memset(&b, 0, sizeof(b));
	addtype(&b, wctype(name));
	if (underscore)
		addrange(&b, '_', '_');
	return setnode(ps, &b, negated, false, np);
}

/*
 * One character of a bracket expression, maybe as a collating symbol
 * "[.x.]" or an equivalence class "[=x=]".  Only collating elements of
 * one character exist.
 */
static int
element(struct parser *ps, uint32_t *wc, bool *equiv)
{
	const uint32_t *beg, *q;
	size_t i, j, len;
	uint32_t delim;

	*equiv = false;
	if (!at(ps, 0, '[') || !(at(ps, 1, '.') || at(ps, 1, '='))) {
		*wc = *ps->p++;
		return 0;
	}
	delim = ps->p[1];
	beg = ps->p + 2;
	/* The name has one character at least: "[=]=]", "[...]". */
	for (q = beg + 1; ; q++) {
		if (q >= ps->end || ps->end - q < 2)
			return REG_EBRACK;
		if (q[0] == delim && q[1] == ']')
			break;
	}
	len = (size_t)(q - beg);
	if (len == 1)
		*wc = *beg;
	else {
		for (i = 0; i < __arraycount(names); i++) {
			for (j = 0; j < len && names[i].name[j] != '\0' &&
			    beg[j] == (unsigned char)names[i].name[j]; j++)
				continue;
			if (j == len && names[i].name[j] == '\0')
				break;
		}
		if (i == __arraycount(names))
			return REG_ECOLLATE;
		*wc = (unsigned char)names[i].code;
	}
	*equiv = delim == '=';
	ps->p = q + 2;
	return 0;
}

#ifdef EQUIVALENCE_CLASSES
struct equivarg {
	const struct parser *ps;
	struct setbuf	*b;
};

static void
addequiv(wchar_t wc, void *v)
{
	struct equivarg *a = v;

	addchar(a->ps, a->b, (uint32_t)wc);
}
#endif

/* "[=x=]": the characters with x's primary weight (XBD 9.3.5). */
static void
equivalents(const struct parser *ps, struct setbuf *b, uint32_t c)
{
#ifdef EQUIVALENCE_CLASSES
	locale_t loc = _current_locale();
	struct equivarg a = { ps, b };
	wchar_t wc = (wchar_t)c;
	int ec;

	if (_COLLATE_LOCALE(loc) != NULL &&
	    (ec = __collate_equiv_value(loc, &wc, 1)) > 0)
		__collate_equiv_foreach(ec, addequiv, &a, loc);
#endif
	addchar(ps, b, c);
}

/* "[:name:]", ps->p at its '['. */
static int
chartype(struct parser *ps, struct setbuf *b)
{
	char name[MAXNAME];
	const uint32_t *q;
	size_t n = 0;
	bool bad = false;
	wctype_t t;

	for (q = ps->p + 2; ; q++) {
		if (q >= ps->end)
			return REG_EBRACK;
		if (*q == ':')
			break;
		if (n == sizeof(name) - 1 || *q == 0 || *q > 0x7f)
			bad = true;
		else
			name[n++] = (char)*q;
	}
	if (ps->end - q < 2 || q[1] != ']')
		return REG_EBRACK;
	name[n] = '\0';
	if (bad || (t = wctype(name)) == (wctype_t)0)
		return REG_ECTYPE;
	addtype(b, t);
	ps->p = q + 2;
	return 0;
}

/* A bracket expression; ps->p is just past the '['. */
static int
bracket(struct parser *ps, struct re_node **np)
{
	const uint32_t *first;
	struct setbuf b;
	bool negated = false, equiv;
	uint32_t lo, hi;
	int error = 0;

	memset(&b, 0, sizeof(b));
	if (at(ps, 0, '^')) {
		negated = true;
		ps->p++;
	}
	for (first = ps->p; ; ) {
		if (ps->p >= ps->end) {
			error = REG_EBRACK;
			break;
		}
		if (*ps->p == ']' && ps->p != first) {
			ps->p++;
			break;
		}
		if (at(ps, 0, '[') && at(ps, 1, ':')) {
			if ((error = chartype(ps, &b)) != 0)
				break;
			continue;
		}
		/*
		 * A '-' that is neither first, last nor an end of a range
		 * would start a range where another one ends.
		 */
		if (*ps->p == '-' && ps->p != first && !at(ps, 1, ']') &&
		    !at(ps, 1, '-')) {
			error = ps->end - ps->p < 2 ? REG_EBRACK : REG_ERANGE;
			break;
		}
		if ((error = element(ps, &lo, &equiv)) != 0)
			break;
		if (equiv) {
			equivalents(ps, &b, lo);
			continue;
		}
		if (!at(ps, 0, '-') || ps->end - ps->p < 2 ||
		    at(ps, 1, ']')) {
			addchar(ps, &b, lo);
			continue;
		}
		ps->p++;
		if (at(ps, 0, '[') && (at(ps, 1, ':') || at(ps, 1, '='))) {
			error = REG_ERANGE;
			break;
		}
		if ((error = element(ps, &hi, &equiv)) != 0)
			break;
		if (hi < lo) {
			error = REG_ERANGE;
			break;
		}
		addrange(&b, lo, hi);
	}
	if (error == 0)
		error = b.error;
	if (error != 0) {
		free(b.ranges);
		free(b.types);
		return error;
	}
	return setnode(ps, &b, negated, ps->icase, np);
}

/*
 * Repetitions.
 */

/* Is the pattern at a repetition operator? */
static bool
atrepeat(const struct parser *ps)
{

	if (at(ps, 0, '*'))
		return true;
	if (ps->ere)
		return at(ps, 0, '+') || at(ps, 0, '?') || at(ps, 0, '{');
	return atesc(ps, '{') || atesc(ps, '+') || atesc(ps, '?');
}

static bool
number(struct parser *ps, int *n)
{
	const uint32_t *first = ps->p;

	for (*n = 0; ps->p < ps->end && *ps->p >= '0' && *ps->p <= '9';
	    ps->p++)
		if (*n <= RE_DUP_MAX)
			*n = *n * 10 + (int)(*ps->p - '0');
	return ps->p != first;
}

/* An interval expression, ps->p just past its opening. */
static int
interval(struct parser *ps, int *min, int *max)
{
	bool havemin, havemax = false, comma = false;

	havemin = number(ps, min);
	if (at(ps, 0, ',')) {
		comma = true;
		ps->p++;
		havemax = number(ps, max);
	}
	if (!havemin && !comma)
		return ps->p >= ps->end ? REG_EBRACE : REG_BADBR;
	if (!havemin)
		*min = 0;
	if (!comma)
		*max = *min;
	else if (!havemax)
		*max = RE_INFINITE;
	if (ps->p >= ps->end)
		return REG_EBRACE;
	if (ps->ere) {
		if (!at(ps, 0, '}'))
			return REG_BADBR;
		ps->p++;
	} else {
		if (!atesc(ps, '}'))
			return ps->end - ps->p == 1 && *ps->p == '\\' ?
			    REG_EBRACE : REG_BADBR;
		ps->p += 2;
	}
	if (*min > RE_DUP_MAX || *max > RE_DUP_MAX ||
	    (*max != RE_INFINITE && *min > *max))
		return REG_BADBR;
	return 0;
}

/* The repetition after *np, if there is one. */
static int
repetition(struct parser *ps, struct re_node **np)
{
	bool minimal = ps->minimal;
	int min = 0, max = RE_INFINITE, error;
	uint32_t c;

	if (!atrepeat(ps))
		return 0;
	/* Repeating an anchor is undefined; a group may hold anything. */
	if ((*np)->type == RE_ASSERT)
		return REG_BADRPT;
	if (*ps->p == '\\')
		ps->p++;
	c = *ps->p++;
	if (c == '{') {
		if ((error = interval(ps, &min, &max)) != 0)
			return error;
	} else if (c == '+')
		min = 1;
	else if (c == '?')
		max = 1;
	if (ps->ere && at(ps, 0, '?')) {
		minimal = !minimal;
		ps->p++;
	}
	if (atrepeat(ps))
		return REG_BADRPT;
	*np = repeat(ps, *np, min, max, minimal);
	return *np == NULL ? REG_ESPACE : 0;
}

/*
 * Atoms.
 */

static int
hexdigit(uint32_t c)
{

	if (c >= '0' && c <= '9')
		return (int)(c - '0');
	if (c >= 'a' && c <= 'f')
		return (int)(c - 'a') + 10;
	if (c >= 'A' && c <= 'F')
		return (int)(c - 'A') + 10;
	return -1;
}

/* "\xHH" or "\x{H...}", ps->p past the 'x'. */
static int
hexadecimal(struct parser *ps, struct re_node **np)
{
	uint32_t wc = 0;
	size_t n = 0;

	if (at(ps, 0, '{')) {
		for (ps->p++; ps->p < ps->end && hexdigit(*ps->p) >= 0 &&
		    n < 8; ps->p++, n++)
			wc = wc << 4 | (uint32_t)hexdigit(*ps->p);
		if (!at(ps, 0, '}'))
			return REG_EBRACE;
		ps->p++;
	} else
		for (; ps->p < ps->end && hexdigit(*ps->p) >= 0 && n < 2;
		    ps->p++, n++)
			wc = wc << 4 | (uint32_t)hexdigit(*ps->p);
	if (n == 0 || wc > (uint32_t)WCHAR_MAX)
		return REG_EESCAPE;
	return charnode(ps, wc, np);
}

/* REG_COMPOSE: "\b{start-half}" and "\b{end-half}", ps->p past the 'b'. */
static bool
halfboundary(struct parser *ps, enum re_assert *which)
{
	static const struct {
		const char	*name;
		enum re_assert	 which;
	} halves[] = {
		{ "{start-half}", RE_NOWORDL }, { "{end-half}", RE_NOWORDR }
	};
	const uint32_t *p;
	const char *q;
	size_t i;

	for (i = 0; i < __arraycount(halves); i++) {
		for (p = ps->p, q = halves[i].name; *q != '\0'; q++) {
			/* The braces of BREs have a backslash. */
			if (!ps->ere && (*q == '{' || *q == '}') &&
			    (p >= ps->end || *p++ != '\\'))
				break;
			if (p >= ps->end || *p++ != (unsigned char)*q)
				break;
		}
		if (*q == '\0') {
			ps->p = p;
			*which = halves[i].which;
			return true;
		}
	}
	return false;
}

/* Everything after a '\' that BREs and EREs have in common. */
static int
escape(struct parser *ps, struct re_node **np)
{
	enum re_assert which = RE_WB;
	uint32_t c;

	if (ps->p >= ps->end)
		return REG_EESCAPE;
	switch (c = *ps->p++) {
	case 'a':	return charnode(ps, '\a', np);
	case 'e':	return charnode(ps, '\033', np);
	case 'f':	return charnode(ps, '\f', np);
	case 'n':	return charnode(ps, '\n', np);
	case 'r':	return charnode(ps, '\r', np);
	case 't':	return charnode(ps, '\t', np);
	case 'v':	return charnode(ps, '\v', np);
	case 'x':	return hexadecimal(ps, np);
	case 'w':	return typenode(ps, "alnum", false, true, np);
	case 'W':	return typenode(ps, "alnum", true, true, np);
	case 's':	return typenode(ps, "space", false, false, np);
	case 'S':	return typenode(ps, "space", true, false, np);
	case 'd':	return typenode(ps, "digit", false, false, np);
	case 'D':	return typenode(ps, "digit", true, false, np);
	case 'b':
		if (ps->compose)
			(void)halfboundary(ps, &which);
		*np = newnode(ps, RE_ASSERT, which);
		break;
	case 'B':	*np = newnode(ps, RE_ASSERT, RE_NWB);	break;
	case '<':	*np = newnode(ps, RE_ASSERT, RE_BOW);	break;
	case '>':	*np = newnode(ps, RE_ASSERT, RE_EOW);	break;
	case '`':	*np = newnode(ps, RE_ASSERT, RE_BOS);	break;
	case '\'':	*np = newnode(ps, RE_ASSERT, RE_EOS);	break;
	default:
		if (c >= '0' && c <= '9') {
			/* The group must be complete (XBD 9.3.6). */
			if (c == '0' || !(ps->closed & (1U << (c - '0'))))
				return REG_ESUBREG;
			ps->g->refs |= (uint16_t)(1U << (c - '0'));
			*np = newnode(ps, RE_BACKREF, c - '0');
			break;
		}
		/*
		 * Letters without a meaning are kept for later ones, so
		 * that no RE changes what it matches without a word.
		 */
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))
			return REG_EESCAPE;
		return charnode(ps, c, np);
	}
	return *np == NULL ? REG_ESPACE : 0;
}

static int
opengroup(struct parser *ps, uint32_t group)
{
	struct frame *f;

	if ((f = __regex_alloc(&ps->tmp, 1, sizeof(*f))) == NULL)
		return REG_ESPACE;
	f->group = group;
	f->altp = &f->alts;
	f->catp = &f->cat;
	f->up = ps->f;
	ps->f = f;
	return 0;
}

/* The branch being parsed is complete. */
static int
endbranch(struct parser *ps)
{
	struct frame *f = ps->f;
	struct re_node *n = f->cat;

	if (n == NULL)
		n = newnode(ps, RE_EMPTY, 0);
	else if (n->next != NULL)
		n = join(ps, RE_CAT, n, 0);
	if (n == NULL)
		return REG_ESPACE;
	*f->altp = n;
	f->altp = &n->next;
	f->cat = NULL;
	f->catp = &f->cat;
	return 0;
}

/* So is the innermost group; give its node. */
static int
endgroup(struct parser *ps, struct re_node **np)
{
	struct frame *f = ps->f;
	struct re_node *n;
	int error;

	if ((error = endbranch(ps)) != 0)
		return error;
	n = f->alts;
	if (n->next != NULL && (n = join(ps, RE_ALT, n, 0)) == NULL)
		return REG_ESPACE;
	if (f->up != NULL) {
		n = f->group == NOSUBEXP ? join(ps, RE_CAT, n, 0) :
		    join(ps, RE_GROUP, n, f->group);
		if (n == NULL)
			return REG_ESPACE;
		if (f->group != NOSUBEXP && f->group < 10)
			ps->closed |= (uint16_t)(1U << f->group);
	}
	ps->f = f->up;
	*np = n;
	return 0;
}

/* '^' and '$' of a BRE are anchors in some places only (XBD 9.3.8). */
static bool
isanchor(const struct parser *ps)
{

	if (ps->ere)
		return true;
	if (*ps->p == '^')
		return ps->f->cat == NULL;
	return ps->p + 1 == ps->end || (at(ps, 1, '\\') &&
	    (at(ps, 2, ')') || at(ps, 2, '|')));
}

/*
 * One atom.  *np stays NULL if the branch or the group ends here, or a
 * group begins.
 */
static int
atom(struct parser *ps, struct re_node **np)
{
	const struct re_node *cat = ps->f->cat;
	struct setbuf b;
	uint32_t c;

	/* A '*' that a BRE's branch starts with is an ordinary character. */
	if (atrepeat(ps) && (ps->ere || !at(ps, 0, '*')))
		return REG_BADRPT;

	c = *ps->p;
	if (c == '\\' && !ps->ere) {
		if (at(ps, 1, '(')) {
			ps->p += 2;
			if (ps->compose && atesc(ps, '?') && at(ps, 2, ':')) {
				ps->p += 3;
				return opengroup(ps, NOSUBEXP);
			}
			return opengroup(ps, ++ps->ngroups);
		}
		if (at(ps, 1, ')')) {
			if (ps->f->up == NULL)
				return REG_EPAREN;
			ps->p += 2;
			return endgroup(ps, np);
		}
		if (at(ps, 1, '|')) {
			ps->p += 2;
			return endbranch(ps);
		}
	}
	ps->p++;
	switch (c) {
	case '\\':
		return escape(ps, np);
	case '[':
		/* "[[:<:]]" and "[[:>:]]": the ends of a word */
		if (at(ps, 0, '[') && at(ps, 1, ':') &&
		    (at(ps, 2, '<') || at(ps, 2, '>')) && at(ps, 3, ':') &&
		    at(ps, 4, ']') && at(ps, 5, ']')) {
			*np = newnode(ps, RE_ASSERT,
			    ps->p[2] == '<' ? RE_BOW : RE_EOW);
			ps->p += 6;
			return *np == NULL ? REG_ESPACE : 0;
		}
		return bracket(ps, np);
	case '.':
		/* Any character: the opposite of the empty set. */
		memset(&b, 0, sizeof(b));
		return setnode(ps, &b, true, false, np);
	case '^':
	case '$':
		ps->p--;
		if (!isanchor(ps)) {
			ps->p++;
			break;
		}
		ps->p++;
		*np = newnode(ps, RE_ASSERT, c == '^' ? RE_BOL : RE_EOL);
		if (*np == NULL)
			return REG_ESPACE;
		/* In a BRE, a '*' after the '^' is ordinary (XBD 9.3.3). */
		if (!ps->ere && c == '^' && cat == NULL && at(ps, 0, '*')) {
			*ps->f->catp = *np;
			ps->f->catp = &(*np)->next;
			*np = NULL;
			c = '*';
			ps->p++;
			break;
		}
		return 0;
	case '(':
		if (ps->ere && ps->compose && at(ps, 0, '?') &&
		    at(ps, 1, ':')) {
			ps->p += 2;
			return opengroup(ps, NOSUBEXP);
		}
		if (ps->ere)
			return opengroup(ps, ++ps->ngroups);
		break;
	case ')':
		/* Without a '(' it is ordinary (XBD 9.4.3). */
		if (ps->ere && ps->f->up != NULL)
			return endgroup(ps, np);
		break;
	case '|':
		if (ps->ere)
			return endbranch(ps);
		break;
	}
	return charnode(ps, c, np);
}

/* The string as characters. */
static int
decode(struct parser *ps, const char *s, size_t len)
{
	const enum re_mode mode = ps->g->mode;
	mbstate_t mbs;
	uint32_t *w;
	wchar_t wc;
	size_t i, n, k;

	if ((w = __regex_alloc(&ps->tmp, len + 1, sizeof(*w))) == NULL)
		return REG_ESPACE;
	memset(&mbs, 0, sizeof(mbs));
	for (i = n = 0; i < len; i += k) {
		k = 1;
		if (mode == RE_BYTES || (mode == RE_UTF8 &&
		    (unsigned char)s[i] < 0x80)) {
			w[n++] = (unsigned char)s[i];
			continue;
		}
		k = mbrtowc(&wc, s + i, len - i, &mbs);
		if (k == (size_t)-1 || k == (size_t)-2)
			return REG_ILLSEQ;
		if (k == 0) {
			k = 1;
			wc = L'\0';
		}
		w[n++] = (uint32_t)wc;
	}
	ps->p = ps->start = w;
	ps->end = w + n;
	return 0;
}

int
__regex_parse(struct re_guts *g, const char *pattern, size_t len, int cflags)
{
	struct parser ps;
	struct re_node *n;
	int error;

	memset(&ps, 0, sizeof(ps));
	ps.g = g;
	ps.ere = (cflags & REG_EXTENDED) != 0;
	ps.icase = (cflags & REG_ICASE) != 0;
	ps.newline = (cflags & REG_NEWLINE) != 0;
	ps.minimal = ps.ere && (cflags & REG_MINIMAL) != 0;
	ps.compose = (cflags & REG_COMPOSE) != 0;
	if ((error = decode(&ps, pattern, len)) != 0 ||
	    (error = opengroup(&ps, 0)) != 0)
		goto out;
	while (ps.p < ps.end) {
		n = NULL;
		if (cflags & REG_NOSPEC)
			error = charnode(&ps, *ps.p++, &n);
		else if ((error = atom(&ps, &n)) == 0 && n != NULL)
			error = repetition(&ps, &n);
		if (error != 0)
			goto out;
		if (n != NULL) {
			*ps.f->catp = n;
			ps.f->catp = &n->next;
		}
	}
	if (ps.f->up != NULL) {
		error = REG_EPAREN;
		goto out;
	}
	if ((error = endgroup(&ps, &g->root)) != 0)
		goto out;
	g->nsub = ps.ngroups;
	if (g->root->size > RE_MAXPROG)
		error = REG_ESPACE;
out:
	free(ps.sethash);
	__regex_free(&ps.tmp);
	return error;
}
