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
 * Finding a match: a deterministic automaton, made as the subject needs
 * it.
 *
 * A state stands for all places in the program that could be reached with
 * the characters read so far.  They are kept in groups, one for each
 * place in the subject where the match may have started, the earliest
 * first; a place already in an earlier group is left out of the later
 * ones, whose matches could never win.  When a group reaches the end of
 * the program, all later groups are dropped, and no new ones are started.
 * So the last match seen is the longest one of those that start first
 * (XBD 9.1), found in one pass.
 *
 * Whether '$' or a word boundary holds depends on the next character.  A
 * state keeps such assertions unanswered, and the transition answers
 * them: it can report a match before the character it is for.
 */

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "namespace.h"
#include <stdlib.h>
#include <string.h>

#include "regimpl.h"

/*
 * A transition is the index of the next state's row, with what is to be
 * known at once about that state.  0: not computed yet.
 */
#define	T_BEFORE	0x80000000U	/* a match ends before the character */
#define	T_BFIRST	0x40000000U	/* ... with the earliest start alive */
#define	T_MATCH		0x20000000U	/* a match ends here */
#define	T_FIRST		0x10000000U	/* ... with the earliest start alive */
#define	T_DEAD		0x08000000U	/* nothing can match any more */
#define	T_FRESH		0x04000000U	/* no match has begun before */
#define	T_FLAGS		0xfc000000U
#define	T_KNOWN		0x02000000U	/* never 0 */
#define	T_ROW		0x01ffffffU

#define	MARK		UINT32_MAX	/* ends a group */

#define	MAXTRANS	(1U << 18)	/* before the states are dropped */
#define	MAXPOOL		(1U << 20)
#define	MINROWS		16

struct re_state {
	uint32_t	 off, len;	/* its list in the pool */
	uint32_t	 word;		/* what transitions to it say */
	uint32_t	 hash;
	uint16_t	 key;		/* the rest of its identity: */
	bool		 open;		/* has unanswered assertions */
};
#define	K_CONTEXT	0x00ffU		/* RC_*, for open assertions */
#define	K_SEEDING	0x0100U		/* later matches may still begin */
#define	K_FRESH		0x0200U		/* no earlier one is alive */

/*
 * Classes of characters.
 */

static int
addclass(struct re_cache *c, uint32_t wc, uint8_t ctx, bool real,
    uint32_t *cls)
{
	const struct re_guts *g = c->g;
	const uint32_t sw = c->sigwords;
	uint32_t i, n, *sig, *new;
	uint8_t *nctx;

	if (c->nsig == c->asig) {
		n = c->asig == 0 ? 32 : c->asig * 2;
		if (n > T_ROW / MINROWS ||
		    (sig = calloc(n, sw * sizeof(*sig))) == NULL)
			return REG_ESPACE;
		if ((nctx = realloc(c->ctx, n)) == NULL) {
			free(sig);
			return REG_ESPACE;
		}
		c->ctx = nctx;
		if (c->nsig != 0)
			memcpy(sig, c->sig, (size_t)c->nsig * sw *
			    sizeof(*sig));
		free(c->sig);
		c->sig = sig;
		c->asig = n;
	}
	new = &c->sig[(size_t)c->nsig * sw];
	memset(new, 0, sw * sizeof(*new));
	if (real) {
		for (i = 0; i < g->nsets; i++)
			if (__regex_inset(&g->sets[i], wc))
				new[i >> 5] |= 1U << (i & 31);
		for (i = RE_CLASS_FIRST; i < c->nsig; i++)
			if (c->ctx[i] == ctx && memcmp(new,
			    &c->sig[(size_t)i * sw], sw * sizeof(*new)) == 0) {
				*cls = i;
				return 0;
			}
	}
	c->ctx[c->nsig] = ctx;
	*cls = c->nsig++;
	return 0;
}

/* The class of a character. */
int
__regex_class(struct re_cache *c, uint32_t wc, uint32_t *cls)
{
	const struct re_guts *g = c->g;
	const uint32_t slot = (wc ^ (wc >> 8)) & (RE_WCACHE - 1);
	uint8_t ctx = 0;
	int error;

	if (wc == RE_BADCHAR && c->bad != 0) {
		*cls = c->bad;
		return 0;
	}
	if (c->wide[slot].wc == wc && c->wide[slot].cls != 0) {
		*cls = c->wide[slot].cls;
		return 0;
	}
	if ((g->context & RC_NWORD) && __regex_isword(wc))
		ctx |= RC_NWORD;
	if ((g->context & (RC_BOL | RC_EOL)) && wc == '\n' &&
	    (g->cflags & REG_NEWLINE))
		ctx |= RC_EOL;
	if ((error = addclass(c, wc, ctx, true, cls)) != 0)
		return error;
	if (wc == RE_BADCHAR)
		c->bad = *cls;
	else {
		c->wide[slot].wc = wc;
		c->wide[slot].cls = *cls;
	}
	return 0;
}

struct re_cache *
__regex_newcache(const struct re_guts *g)
{
	struct re_cache *c;
	uint32_t i, cls;
	int error;

	if ((c = calloc(1, sizeof(*c))) == NULL)
		return NULL;
	c->g = g;
	c->sigwords = (g->nsets + 31) / 32;
	if (c->sigwords == 0)
		c->sigwords = 1;
	error = addclass(c, 0, RC_EOL | RC_EOS, false, &cls);
	if (error == 0)
		error = addclass(c, 0, RC_EOS, false, &cls);
	for (i = 0; error == 0 && i < (g->mode == RE_BYTES ? 256 : 128); i++)
		error = __regex_class(c, i, &c->byte[i]);
	c->list = malloc(((size_t)g->nprog * 2 + 4) * sizeof(*c->list));
	c->list2 = malloc(((size_t)g->nprog * 2 + 4) * sizeof(*c->list2));
	c->stack = malloc(((size_t)g->nprog * 2 + 4) * sizeof(*c->stack));
	c->list3 = malloc(((size_t)g->nprog * 2 + 4) * sizeof(*c->list3));
	c->seen = calloc((size_t)g->nprog + 1, sizeof(*c->seen));
	if (error != 0 || c->list == NULL || c->list2 == NULL ||
	    c->list3 == NULL || c->stack == NULL || c->seen == NULL) {
		__regex_freecache(c);
		return NULL;
	}
	return c;
}

void
__regex_freecache(struct re_cache *c)
{

	if (c == NULL)
		return;
	free(c->sig);
	free(c->ctx);
	free(c->trans);
	free(c->states);
	free(c->hash);
	free(c->pool);
	free(c->list);
	free(c->list2);
	free(c->list3);
	free(c->stack);
	free(c->seen);
	__regex_freetable(&c->table[0]);
	__regex_freetable(&c->table[1]);
	__regex_free(&c->tmp);
	free(c);
}

/* Decode the character at s: its value, and its length in *k. */
static inline uint32_t
utf8(const unsigned char *s, size_t len, size_t *k)
{
	uint32_t wc = s[0];
	size_t n, i;

	*k = 1;
	if (wc < 0x80)
		return wc;
	if (wc >= 0xc2 && wc <= 0xdf) {
		n = 2;
		wc &= 0x1f;
	} else if ((wc & 0xf0) == 0xe0) {
		n = 3;
		wc &= 0x0f;
	} else if (wc >= 0xf0 && wc <= 0xf4) {
		n = 4;
		wc &= 0x07;
	} else
		return RE_BADCHAR;
	if (len < n)
		return RE_BADCHAR;
	for (i = 1; i < n; i++) {
		if ((s[i] & 0xc0) != 0x80)
			return RE_BADCHAR;
		wc = wc << 6 | (s[i] & 0x3f);
	}
	/* No overlong forms, no surrogates, nothing beyond Unicode. */
	if ((n == 3 && (wc < 0x800 || (wc >= 0xd800 && wc <= 0xdfff))) ||
	    (n == 4 && (wc < 0x10000 || wc > 0x10ffff)))
		return RE_BADCHAR;
	*k = n;
	return wc;
}

/* The class and the length of the character at s. */
static inline int
nextclass(struct re_cache *c, const unsigned char *s, size_t len,
    mbstate_t *mbs, uint32_t *cls, size_t *k, uint32_t *wcp)
{
	uint32_t wc;
	wchar_t w;

	switch (c->g->mode) {
	case RE_BYTES:
		*k = 1;
		*wcp = *s;
		*cls = c->byte[*s];
		return 0;
	case RE_UTF8:
		if (*s < 0x80) {
			*k = 1;
			*wcp = *s;
			*cls = c->byte[*s];
			return 0;
		}
		wc = utf8(s, len, k);
		break;
	default:
		*k = mbrtowc(&w, (const char *)s, len, mbs);
		if (*k == (size_t)-1 || *k == (size_t)-2) {
			memset(mbs, 0, sizeof(*mbs));
			*k = 1;
			wc = RE_BADCHAR;
		} else if (*k == 0) {
			*k = 1;
			wc = 0;
		} else
			wc = (uint32_t)w;
		break;
	}
	*wcp = wc;
	return __regex_class(c, wc, cls);
}

/* What the character that ends before s[p] means for the position p. */
static int
passed(struct re_cache *c, const unsigned char *s, size_t p, uint8_t *ctx)
{
	mbstate_t mbs;
	uint32_t cls, wc;
	size_t q, k;
	int error;

	*ctx = 0;
	if (p == 0)
		return 0;
	if (c->g->mode == RE_BYTES)
		cls = c->byte[s[p - 1]];
	else if (c->g->mode == RE_MULTIBYTE) {
		/* There is no way back: go there from the start. */
		memset(&mbs, 0, sizeof(mbs));
		for (q = 0; q < p; q += k) {
			error = nextclass(c, s + q, p - q, &mbs, &cls, &k,
			    &wc);
			if (error != 0)
				return error;
		}
	} else {
		for (q = p - 1; q > 0 && p - q < 4 && (s[q] & 0xc0) == 0x80;)
			q--;
		wc = utf8(s + q, p - q, &k);
		if (q + k != p)
			wc = RE_BADCHAR;
		if ((error = __regex_class(c, wc, &cls)) != 0)
			return error;
	}
	*ctx = re_passed(c->ctx[cls]);
	return 0;
}

/*
 * States.
 */

/*
 * Add what can be reached from pc without reading a character to the n
 * entries of list.  Assertions about the next character are entries too,
 * unless known says that ctx has the answer.  Reaching the end of the
 * program sets *match.
 */
static uint32_t
closure(struct re_cache *c, uint32_t pc, uint8_t ctx, bool known,
    uint32_t *list, uint32_t n, bool *match)
{
	const struct re_guts *g = c->g;
	const struct re_inst *in;
	uint32_t *stack = c->stack, sp = 0;

	stack[sp++] = pc;
	while (sp != 0) {
		pc = stack[--sp];
		if (c->seen[pc] == c->gen)
			continue;
		c->seen[pc] = c->gen;
		if (pc == g->nprog) {
			*match = true;
			continue;
		}
		in = &g->prog[pc];
		switch (in->op) {
		case RI_SET:
			list[n++] = pc;
			break;
		case RI_ASSERT:
			if (!known && in->x != RE_BOL && in->x != RE_BOS &&
			    in->x != RE_NOWORDL)
				list[n++] = pc;
			else if (re_holds(in->x, ctx))
				stack[sp++] = pc + 1;
			break;
		case RI_SPLIT:
			stack[sp++] = pc + 1;
			/* FALLTHROUGH */
		case RI_JMP:
			stack[sp++] = in->x;
			break;
		}
	}
	return n;
}

static int
compare(const void *va, const void *vb)
{
	const uint32_t *a = va, *b = vb;

	return *a < *b ? -1 : *a > *b;
}

/* Groups are sets: give equal ones the same form. */
static void
sort(uint32_t *a, uint32_t n)
{
	uint32_t i, j, x;

	if (n > 24) {
		qsort(a, n, sizeof(*a), compare);
		return;
	}
	for (i = 1; i < n; i++) {
		x = a[i];
		for (j = i; j > 0 && a[j - 1] > x; j--)
			a[j] = a[j - 1];
		a[j] = x;
	}
}

/* Drop all states.  Rows get wide enough for the classes known. */
static int
reset(struct re_cache *c)
{
	uint32_t stride = c->stride == 0 ? 8 : c->stride, rows, *trans;

	while (stride < c->nsig + 1)
		stride *= 2;
	rows = stride > MAXTRANS / MINROWS ? MINROWS : 0;
	if (stride > T_ROW / MINROWS)
		return REG_ESPACE;
	if (rows * stride > c->atrans || c->trans == NULL) {
		if (rows == 0)
			rows = MINROWS;
		trans = realloc(c->trans, (size_t)rows * stride *
		    sizeof(*trans));
		if (trans == NULL)
			return REG_ESPACE;
		c->trans = trans;
		c->atrans = rows * stride;
	}
	c->stride = stride;
	c->nstates = 0;
	c->npool = 0;
	memset(c->start, 0, sizeof(c->start));
	if (c->nhash != 0)
		memset(c->hash, 0, c->nhash * sizeof(*c->hash));
	return 0;
}

static int
growhash(struct re_cache *c)
{
	uint32_t n = c->nhash == 0 ? 64 : c->nhash * 2, *hash, i, h;

	if ((hash = calloc(n, sizeof(*hash))) == NULL)
		return REG_ESPACE;
	for (i = 0; i < c->nstates; i++) {
		for (h = c->states[i].hash; hash[h & (n - 1)] != 0; h++)
			continue;
		hash[h & (n - 1)] = i + 1;
	}
	free(c->hash);
	c->hash = hash;
	c->nhash = n;
	return 0;
}

/*
 * The state with the given list, made if it is new; *word gets the
 * transition to it.  *dropped is set if there was no room, and all other
 * states are gone.
 */
static int
intern(struct re_cache *c, const uint32_t *list, uint32_t len, uint32_t key,
    uint32_t *word, bool *dropped)
{
	const struct re_guts *g = c->g;
	struct re_state *st, *states;
	uint32_t h = 2166136261U, i, n, *p, groups = 0;
	bool open = false, match = false, full;
	int error;

	for (i = 0; i < len; i++) {
		h = (h ^ list[i]) * 16777619U;
		if (list[i] == MARK)
			groups++;
		else if (list[i] == g->nprog)
			match = true;
		else if (g->prog[list[i]].op == RI_ASSERT)
			open = true;
	}
	/* What came before matters only to open assertions. */
	if (!open)
		key &= ~K_CONTEXT;
	h = (h ^ key) * 16777619U;
	h ^= h >> 15;

	if (c->nhash != 0)
		for (i = h; (n = c->hash[i & (c->nhash - 1)]) != 0; i++) {
			st = &c->states[n - 1];
			if (st->hash == h && st->len == len &&
			    st->key == key && (len == 0 ||
			    memcmp(&c->pool[st->off], list,
			    len * sizeof(*list)) == 0)) {
				*word = st->word;
				return 0;
			}
		}

	full = ((size_t)c->nstates + 1) * c->stride > c->atrans;
	if (c->nstates >= MINROWS && ((full && c->atrans >= MAXTRANS) ||
	    (size_t)c->npool + len > MAXPOOL)) {
		if ((error = reset(c)) != 0)
			return error;
		*dropped = true;
	} else if (full) {
		p = realloc(c->trans, (size_t)c->atrans * 2 * sizeof(*p));
		if (p == NULL)
			return REG_ESPACE;
		c->trans = p;
		c->atrans *= 2;
	}
	if (c->nstates == c->astates) {
		n = c->astates == 0 ? 16 : c->astates * 2;
		if ((states = realloc(c->states, n * sizeof(*states))) == NULL)
			return REG_ESPACE;
		c->states = states;
		c->astates = n;
	}
	if (c->apool - c->npool < len) {
		n = c->apool == 0 ? 256 : c->apool;
		while (n - c->npool < len)
			n *= 2;
		if ((p = realloc(c->pool, (size_t)n * sizeof(*p))) == NULL)
			return REG_ESPACE;
		c->pool = p;
		c->apool = n;
	}
	if (c->nstates * 2 >= c->nhash && (error = growhash(c)) != 0)
		return error;

	n = c->nstates++;
	st = &c->states[n];
	st->off = c->npool;
	st->len = len;
	st->hash = h;
	st->key = (uint16_t)key;
	st->open = open;
	st->word = n * c->stride | T_KNOWN;
	if (match)
		st->word |= T_MATCH | (groups == 1 ? T_FIRST : 0);
	if (len == 0 && !(key & K_SEEDING))
		st->word |= T_DEAD;
	if (key & K_FRESH)
		st->word |= T_FRESH;
	if (len != 0)
		memcpy(&c->pool[c->npool], list, len * sizeof(*list));
	c->npool += len;
	memset(&c->trans[n * c->stride], 0, c->stride * sizeof(*c->trans));
	for (i = h; c->hash[i & (c->nhash - 1)] != 0; i++)
		continue;
	c->hash[i & (c->nhash - 1)] = n + 1;
	*word = st->word;
	return 0;
}

/* The state that a search starts in.  here: no match may begin later. */
static int
startstate(struct re_cache *c, uint8_t ctx, bool here, uint32_t *word)
{
	const struct re_guts *g = c->g;
	const uint8_t used = ctx & g->context & (RC_WORD | RC_BOL | RC_BOS);
	bool match = false, dropped = false;
	uint32_t n;
	int error;

	if (c->stride <= c->nsig && (error = reset(c)) != 0)
		return error;
	if ((*word = c->start[here][used]) != 0)
		return 0;
	re_newgen(c);
	n = closure(c, 0, ctx, false, c->list, 0, &match);
	if (match)
		c->list[n++] = g->nprog;
	sort(c->list, n);
	if (n != 0)
		c->list[n++] = MARK;
	error = intern(c, c->list, n, used | K_FRESH | (match || here ||
	    (g->root->flags & RN_ANCHORED) ? 0 : K_SEEDING), word, &dropped);
	if (error == 0)
		c->start[here][used] = *word;
	return error;
}

/*
 * From the state with the row in from, reading a character of class cls:
 * compute the transition.
 */
static int
step(struct re_cache *c, uint32_t from, uint32_t cls, uint32_t *word)
{
	const struct re_guts *g = c->g;
	const struct re_state *st = &c->states[(from & T_ROW) / c->stride];
	const uint32_t slot = (from & T_ROW) + cls;
	const uint32_t *in = &c->pool[st->off];
	uint32_t *out, n, len = st->len, key = st->key, groups, i, first;
	uint32_t before = 0, pc;
	bool match = false, dropped = false;
	uint8_t ctx;
	int error;

	/* Answer the open assertions. */
	if (st->open) {
		re_newgen(c);
		ctx = (uint8_t)(key & K_CONTEXT) | c->ctx[cls];
		out = c->list2;
		for (i = n = groups = 0; i < len && !match; i++) {
			if (in[i] == MARK) {
				out[n++] = MARK;
				groups++;
			} else if (in[i] == g->nprog)
				;	/* reported already */
			else {
				n = closure(c, in[i], ctx, true, out, n,
				    &match);
				if (!match)
					continue;
				/* The rest of this group, but no other. */
				while (in[++i] != MARK)
					if (in[i] != g->nprog)
						n = closure(c, in[i], ctx,
						    true, out, n, &match);
				out[n++] = MARK;
				before = T_BEFORE;
				if (groups == 0)
					before |= T_BFIRST;
			}
		}
		in = out;
		len = n;
	}

	/* Read the character. */
	re_newgen(c);
	ctx = re_passed(c->ctx[cls]);
	out = c->list;
	match = false;
	for (i = n = first = 0; i < len && !match; i++) {
		if ((pc = in[i]) != MARK) {
			if (pc != g->nprog && g->prog[pc].op == RI_SET &&
			    re_member(c, cls, g->prog[pc].x))
				n = closure(c, pc + 1, ctx, false, out, n,
				    &match);
			if (!match)
				continue;
			/* The rest of this group, but no other. */
			while ((pc = in[++i]) != MARK)
				if (pc != g->nprog &&
				    g->prog[pc].op == RI_SET &&
				    re_member(c, cls, g->prog[pc].x))
					n = closure(c, pc + 1, ctx, false,
					    out, n, &match);
			out[n++] = g->nprog;
		}
		if (n != first) {
			sort(out + first, n - first);
			out[n++] = MARK;
			first = n;
		}
	}
	key = ctx & g->context;
	if (!match && before == 0 && (st->key & K_SEEDING) &&
	    cls >= RE_CLASS_FIRST) {
		key |= K_SEEDING;
		if (n == 0)
			key |= K_FRESH;
		n = closure(c, 0, ctx, false, out, n, &match);
		if (match) {
			out[n++] = g->nprog;
			key &= ~K_SEEDING;
		}
		if (n != first) {
			sort(out + first, n - first);
			out[n++] = MARK;
		}
	}
	if ((error = intern(c, out, n, key, word, &dropped)) != 0)
		return error;
	*word |= before;
	if (!dropped)
		c->trans[slot] = *word;
	return 0;
}

/* Make room in the rows for new classes, keeping only the state w. */
static int
widen(struct re_cache *c, uint32_t *w)
{
	const struct re_state *st = &c->states[(*w & T_ROW) / c->stride];
	const uint32_t len = st->len, key = st->key;
	bool dropped;
	int error;

	if (len != 0)
		memcpy(c->list, &c->pool[st->off], len * sizeof(*c->list));
	if ((error = reset(c)) != 0)
		return error;
	return intern(c, c->list, len, key, w, &dropped);
}

/*
 * Search the len bytes at s.  *low gets a position at or before the start
 * of the match and at or after all characters that cannot matter to it,
 * *end the end of the match.  With settle, end the search when no
 * other start can win, with test on any match; *end is then where that
 * was known, and a match with the same start may be longer.
 */
int
__regex_search(struct re_cache *c, const unsigned char *s, size_t len,
    int eflags, uint8_t before, bool settle, bool test, size_t *low,
    size_t *end)
{
	const uint32_t limit = c->g->mode == RE_BYTES ? 256 :
	    c->g->mode == RE_UTF8 ? 128 : 0;
	const uint32_t eos = (eflags & REG_NOTEOL) ? RE_CLASS_NOTEOL :
	    RE_CLASS_EOS;
	const uint32_t *row;
	uint32_t w, t, cls, wc;
	size_t p = 0, q, k;
	mbstate_t mbs;
	int error;

	*low = 0;
	*end = RE_NONE;
	memset(&mbs, 0, sizeof(mbs));
	if ((error = startstate(c, before, false, &w)) != 0)
		return error;
	for (;;) {
		/* In state w at p. */
		if (w & (T_MATCH | T_FRESH | T_DEAD)) {
			if (w & T_FRESH)
				*low = p;
			if (w & T_MATCH) {
				*end = p;
				if (test || (settle && (w & T_FIRST)))
					return 0;
			}
			if (w & T_DEAD)
				break;
		}
		w &= ~(T_BEFORE | T_BFIRST);

		/*
		 * Run while the state stays the same, or while there is
		 * nothing to be noted.
		 */
		for (q = p; p < len && s[p] < limit; p++) {
			t = c->trans[(w & T_ROW) + c->byte[s[p]]];
			if (t == w)
				continue;
			if (t == 0 || ((t | w) & T_FLAGS) != 0)
				break;
			w = t;
		}
		if (p != q && (w & T_FLAGS) != 0) {
			/* Note where the state was left. */
			if (w & T_FRESH)
				*low = p;
			if (w & T_MATCH)
				*end = p;
		}

		if (p == len) {
			cls = eos;
			k = 0;
		} else if (s[p] < limit) {
			cls = c->byte[s[p]];
			k = 1;
		} else {
			error = nextclass(c, s + p, len - p, &mbs, &cls, &k,
			    &wc);
			if (error != 0)
				return error;
			if (cls >= c->stride && (error = widen(c, &w)) != 0)
				return error;
		}
		row = &c->trans[w & T_ROW];
		if ((t = row[cls]) == 0 &&
		    (error = step(c, w, cls, &t)) != 0)
			return error;
		if (t & T_BEFORE) {
			*end = p;
			if (test || (settle && (t & T_BFIRST)))
				return 0;
		}
		if (p == len)
			break;
		w = t;
		p += k;
	}
	return *end == RE_NONE ? REG_NOMATCH : 0;
}

/*
 * Where does the match start that __regex_search() has found?  No earlier
 * than low, and nothing matches from a place before it.  So try one place
 * after the other: mostly the first is right, or it takes a few characters
 * to see that it is not.  If it takes many, *start gets RE_UNKNOWN.
 */
int
__regex_start(struct re_cache *c, const unsigned char *s, size_t len,
    size_t low, size_t end, int eflags, uint8_t before, size_t *start)
{
	const uint32_t eos = (eflags & REG_NOTEOL) ? RE_CLASS_NOTEOL :
	    RE_CLASS_EOS;
	size_t p, k, next, steps = 0;
	uint32_t w, t, cls, wc;
	mbstate_t mbs;
	int error;

	memset(&mbs, 0, sizeof(mbs));
	for (*start = low; *start < end; *start = next) {
		if ((error = startstate(c, before, true, &w)) != 0)
			return error;
		/* What the next place to try needs. */
		error = nextclass(c, s + *start, len - *start, &mbs, &cls, &k,
		    &wc);
		if (error != 0)
			return error;
		next = *start + k;
		before = re_passed(c->ctx[cls]);

		for (p = *start; !(w & (T_MATCH | T_DEAD)); p += k) {
			if (p == len) {
				cls = eos;
				k = 0;
			} else {
				error = nextclass(c, s + p, len - p, &mbs,
				    &cls, &k, &wc);
				if (error != 0)
					return error;
				if (cls >= c->stride &&
				    (error = widen(c, &w)) != 0)
					return error;
			}
			if ((t = c->trans[(w & T_ROW) + cls]) == 0 &&
			    (error = step(c, w, cls, &t)) != 0)
				return error;
			w = t;
			if (w & T_BEFORE)
				return 0;
			if (p >= end)
				break;
			if (++steps > 2 * (end - low) + 16) {
				*start = RE_UNKNOWN;
				return 0;
			}
		}
		if (w & T_MATCH)
			return 0;
	}
	return 0;
}

/*
 * The characters from offset from up to offset to of the len bytes at s
 * as classes, in the cache's temporary memory.  before is the context at
 * offset from.
 */
int
__regex_decode(struct re_cache *c, const unsigned char *s, size_t len,
    size_t from, size_t to, int eflags, uint8_t before, struct re_text *t)
{
	size_t p, k, n = 0, i;
	mbstate_t mbs;
	uint32_t cls, wc;
	int error;

	memset(&mbs, 0, sizeof(mbs));
	t->base = from;
	t->off = NULL;
	t->chars = NULL;
	t->before = before;
	t->cls = __regex_alloc(&c->tmp, to - from + 1, sizeof(*t->cls));
	if (t->cls == NULL)
		return REG_ESPACE;
	if (c->g->refs != 0 && (c->g->cflags & REG_ICASE)) {
		t->chars = __regex_alloc(&c->tmp, to - from + 1,
		    sizeof(*t->chars));
		if (t->chars == NULL)
			return REG_ESPACE;
	}
	for (p = from; p < to; p += k) {
		error = nextclass(c, s + p, len - p, &mbs, &cls, &k, &wc);
		if (error != 0)
			return error;
		if (t->chars != NULL)
			t->chars[n] = wc;
		if (k != 1 && t->off == NULL) {
			t->off = __regex_alloc(&c->tmp, to - from + 2,
			    sizeof(*t->off));
			if (t->off == NULL)
				return REG_ESPACE;
			for (i = 0; i <= n; i++)
				t->off[i] = from + i;
		}
		t->cls[n++] = cls;
		if (t->off != NULL)
			t->off[n] = p + k;
	}
	t->n = n;
	if (p >= len)
		t->after = c->ctx[(eflags & REG_NOTEOL) ? RE_CLASS_NOTEOL :
		    RE_CLASS_EOS];
	else {
		error = nextclass(c, s + p, len - p, &mbs, &cls, &k, &wc);
		if (error != 0)
			return error;
		t->after = c->ctx[cls];
	}
	return 0;
}

/* The context at offset p, from the character before it. */
int
__regex_before(struct re_cache *c, const unsigned char *s, size_t p,
    uint8_t *ctx)
{

	return passed(c, s, p, ctx);
}
