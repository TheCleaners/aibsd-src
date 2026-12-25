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
 * The program: the tree's nodes as instructions of an automaton.
 *
 * Execution enters a node's code at its first instruction and leaves it
 * by reaching the instruction after its last, so that the code of any
 * node can be run alone.
 *
 *	set, assertion	RI_SET or RI_ASSERT
 *	group, sequence	the operands, one after another
 *	a|b|c		SPLIT 1f; a; JMP 9f; 1: SPLIT 2f; b; JMP 9f; 2: c; 9:
 *	a{0,}		1: SPLIT 9f; a; JMP 1b; 9:
 *	a{m,}		m copies of a, the last one 1:; SPLIT 1b; 9:
 *	a{m,n}		m copies of a; n - m times: SPLIT 9f; a; 9:
 *	\1		.* for any character: regbref.c does the rest
 *
 * SPLIT goes on with the next instruction and at its target.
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
 * Memory.
 */

#define	ALIGNMENT	(sizeof(union { void *p; uint64_t u; }))
#define	CHUNKHEAD	roundup2(sizeof(struct re_chunk), ALIGNMENT)
#define	CHUNKSIZE	4000

#ifndef roundup2
#define	roundup2(x, m)	(((x) + ((m) - 1)) & ~((m) - 1))
#endif

/* n zeroed objects of the given size. */
void *
__regex_alloc(struct re_arena *a, size_t n, size_t size)
{
	struct re_chunk *c = a->chunk;
	size_t want;
	void *p;

	if (n > (SIZE_MAX / 2 - CHUNKSIZE) / size)
		return NULL;
	want = roundup2(n * size, ALIGNMENT);
	if (c == NULL || c->size - c->used < want) {
		size = want > CHUNKSIZE ? want : CHUNKSIZE;
		if ((c = malloc(CHUNKHEAD + size)) == NULL)
			return NULL;
		c->size = size;
		c->used = 0;
		c->next = a->chunk;
		a->chunk = c;
	}
	p = (char *)c + CHUNKHEAD + c->used;
	c->used += want;
	return memset(p, 0, want);
}

struct re_mark
__regex_mark(struct re_arena *a)
{

	return (struct re_mark){ a->chunk,
	    a->chunk == NULL ? 0 : a->chunk->used };
}

/* Give back what was allocated since the mark, but keep one chunk. */
void
__regex_release(struct re_arena *a, struct re_mark m)
{
	struct re_chunk *c;

	while ((c = a->chunk) != m.chunk) {
		if (c->next == NULL && c->size <= CHUNKSIZE) {
			c->used = 0;
			return;
		}
		a->chunk = c->next;
		free(c);
	}
	if (c != NULL)
		c->used = m.used;
}

void
__regex_free(struct re_arena *a)
{
	struct re_chunk *c;

	while ((c = a->chunk) != NULL) {
		a->chunk = c->next;
		free(c);
	}
}

/*
 * Sets.
 */

static bool
listed(const struct re_set *s, uint32_t wc)
{
	uint32_t lo = 0, hi = s->nranges, mid, i;

	while (lo < hi) {
		mid = lo + (hi - lo) / 2;
		if (wc > s->ranges[mid].hi)
			lo = mid + 1;
		else if (wc < s->ranges[mid].lo)
			hi = mid;
		else
			return true;
	}
	for (i = 0; i < s->ntypes; i++)
		if (iswctype((wint_t)wc, s->types[i]))
			return true;
	return false;
}

bool
__regex_inset(const struct re_set *s, uint32_t wc)
{
	wint_t lower, upper;
	bool in;

	if (s->all)
		return true;
	if (wc == RE_BADCHAR || (s->nonewline && wc == '\n'))
		return false;
	in = listed(s, wc);
	if (!in && s->icase) {
		lower = towlower((wint_t)wc);
		upper = towupper((wint_t)wc);
		in = listed(s, (uint32_t)lower) || listed(s, (uint32_t)upper) ||
		    listed(s, (uint32_t)towlower(upper));
	}
	return in != s->negated;
}

/*
 * Code.
 */

/* Where copy number i (from 0) of a repetition's operand starts. */
uint32_t
__regex_copy(const struct re_node *n, uint32_t pc, int i)
{
	const uint32_t b = n->sub->size;

	if (n->max == RE_INFINITE) {
		if (n->min == 0)
			return pc + 1;
		return pc + b * (uint32_t)(i < n->min ? i : n->min - 1);
	}
	if (i < n->min)
		return pc + b * (uint32_t)i;
	return pc + b * (uint32_t)n->min + (b + 1) * (uint32_t)(i - n->min) + 1;
}

struct work {
	struct work		*next;
	const struct re_node	*n;
	uint32_t		 pc;
};

struct assembler {
	struct re_arena	 tmp;
	struct work	*todo, *spare;
	int		 error;
};

static void
later(struct assembler *as, const struct re_node *n, uint32_t pc)
{
	struct work *w = as->spare;

	if (n->size == 0)
		return;
	if (w != NULL)
		as->spare = w->next;
	else if ((w = __regex_alloc(&as->tmp, 1, sizeof(*w))) == NULL) {
		as->error = REG_ESPACE;
		return;
	}
	*w = (struct work){ as->todo, n, pc };
	as->todo = w;
}

static void
emit(struct re_guts *g, uint32_t pc, enum re_op op, uint32_t x)
{

	g->prog[pc].op = op;
	g->prog[pc].x = x;
}

/* The instructions of one node, without those of its operands. */
static void
assemble(struct re_guts *g, struct assembler *as, const struct re_node *n,
    uint32_t pc, uint32_t any)
{
	const uint32_t end = pc + n->size;
	const struct re_node *s;
	uint32_t at;
	int i, copies;

	switch (n->type) {
	case RE_SET:
		emit(g, pc, RI_SET, n->arg);
		break;
	case RE_ASSERT:
		emit(g, pc, RI_ASSERT, n->arg);
		if (n->arg == RE_BOW || n->arg == RE_EOW || n->arg == RE_WB ||
		    n->arg == RE_NWB || n->arg == RE_NOWORDL ||
		    n->arg == RE_NOWORDR)
			g->context |= RC_WORD | RC_NWORD;
		else if (n->arg == RE_BOL)
			g->context |= RC_BOL;
		else if (n->arg == RE_EOL)
			g->context |= RC_EOL;
		else
			g->context |= n->arg == RE_BOS ? RC_BOS : RC_EOS;
		break;
	case RE_BACKREF:
		emit(g, pc, RI_SPLIT, pc + 3);
		emit(g, pc + 1, RI_SET, any);
		emit(g, pc + 2, RI_JMP, pc);
		break;
	case RE_GROUP:
	case RE_CAT:
		for (s = n->sub; s != NULL; s = s->next) {
			later(as, s, pc);
			pc += s->size;
		}
		break;
	case RE_ALT:
		for (s = n->sub; s != NULL; s = s->next) {
			if (s->next != NULL) {
				at = pc + s->size + 2;
				emit(g, pc++, RI_SPLIT, at);
			}
			later(as, s, pc);
			pc += s->size;
			if (s->next != NULL)
				emit(g, pc++, RI_JMP, end);
		}
		break;
	case RE_REP:
		if (n->max == RE_INFINITE) {
			if (n->min == 0) {
				emit(g, pc, RI_SPLIT, end);
				emit(g, end - 1, RI_JMP, pc);
				copies = 1;
			} else {
				copies = n->min;
				emit(g, end - 1, RI_SPLIT,
				    __regex_copy(n, pc, copies - 1));
			}
		} else {
			copies = n->max;
			for (i = n->min; i < n->max; i++)
				emit(g, __regex_copy(n, pc, i) - 1, RI_SPLIT,
				    end);
		}
		for (i = 0; i < copies; i++) {
			at = __regex_copy(n, pc, i);
			later(as, n->sub, at);
		}
		break;
	default:
		break;
	}
}

/* The character of a set that has just one, or RE_BADCHAR. */
static uint32_t
single(const struct re_set *s)
{

	return s->nranges == 1 && s->ranges[0].lo == s->ranges[0].hi &&
	    s->ntypes == 0 && !s->negated && !s->icase && !s->all ?
	    s->ranges[0].lo : RE_BADCHAR;
}

/*
 * The longest string that every match contains: characters that follow
 * one another in the top-level sequence, also where groups interrupt it.
 * regexec(3) looks for its bytes first, which is far faster than any
 * automaton.  Bytes stand for characters only if no character's bytes
 * occur inside another's.
 */
static int
findmust(struct re_guts *g, struct re_arena *tmp)
{
	struct open {
		struct open		*up;
		const struct re_node	*n;
	} *stack = NULL, *spare = NULL, *o;
	const struct re_node *n = g->root;
	char *buf, *run, *best = NULL;
	size_t used = 0, len = 0, bestlen = 0, size, k;
	mbstate_t mbs;
	uint32_t wc;
	bool all = true;

	if (g->mode == RE_MULTIBYTE)
		return 0;
	/* Every character of the run is an instruction. */
	size = (size_t)g->nprog * 4 + MB_LEN_MAX;
	if ((buf = malloc(size)) == NULL)
		return REG_ESPACE;
	run = buf;
	for (;;) {
		if (n == NULL) {
			if (stack == NULL)
				break;
			o = stack;
			n = o->n->next;
			stack = o->up;
			o->up = spare;
			spare = o;
			/* The root has no brothers. */
			if (stack == NULL)
				break;
			continue;
		}
		switch (n->type) {
		case RE_GROUP:
		case RE_CAT:
			if ((o = spare) != NULL)
				spare = o->up;
			else if ((o = __regex_alloc(tmp, 1, sizeof(*o))) ==
			    NULL) {
				free(buf);
				return REG_ESPACE;
			}
			*o = (struct open){ stack, n };
			stack = o;
			if (n->type == RE_GROUP)
				all = false;
			n = n->sub;
			continue;
		case RE_SET:
			if ((wc = single(&g->sets[n->arg])) != RE_BADCHAR &&
			    size - used >= MB_LEN_MAX) {
				if (g->mode == RE_BYTES) {
					buf[used] = (char)wc;
					k = 1;
				} else {
					memset(&mbs, 0, sizeof(mbs));
					k = wcrtomb(buf + used, (wchar_t)wc,
					    &mbs);
				}
				if (k != (size_t)-1) {
					used += k;
					len += k;
					if (len > bestlen) {
						best = run;
						bestlen = len;
					}
					break;
				}
			}
			/* FALLTHROUGH */
		default:
			all = false;
			run = buf + used;
			len = 0;
			break;
		case RE_EMPTY:
			break;
		}
		if (stack == NULL)
			break;
		n = n->next;
	}
	if (bestlen != 0) {
		g->must = __regex_alloc(&g->mem, bestlen, 1);
		if (g->must == NULL) {
			free(buf);
			return REG_ESPACE;
		}
		memcpy(g->must, best, bestlen);
		g->mustlen = bestlen;
		g->literal = all;
	}
	free(buf);
	return 0;
}

/* Note where jumps come from, to run the program backwards. */
static int
findjumps(struct re_guts *g)
{
	uint32_t pc, n = 0, x;

	g->from = __regex_alloc(&g->mem, (size_t)g->nprog + 2,
	    sizeof(*g->from));
	if (g->from == NULL)
		return REG_ESPACE;
	for (pc = 0; pc < g->nprog; pc++)
		if (g->prog[pc].op >= RI_JMP) {
			g->from[g->prog[pc].x]++;
			n++;
		}
	g->jump = __regex_alloc(&g->mem, (size_t)n + 1, sizeof(*g->jump));
	if (g->jump == NULL)
		return REG_ESPACE;
	/* from[x]: first the end of x's part, then its start */
	for (pc = 1; pc <= g->nprog + 1; pc++)
		g->from[pc] += g->from[pc - 1];
	for (pc = g->nprog; pc-- > 0;)
		if (g->prog[pc].op >= RI_JMP) {
			x = g->prog[pc].x;
			g->jump[--g->from[x]] = pc;
		}
	return 0;
}

int
__regex_assemble(struct re_guts *g)
{
	struct assembler as;
	struct re_set *sets;
	struct work *w;
	uint32_t any = 0, i;

	memset(&as, 0, sizeof(as));
	for (i = 0; i < g->nsets && !__regex_inset(&g->sets[i], '\n'); i++)
		continue;
	g->oneline = i == g->nsets;
	g->nprog = g->root->size;
	g->prog = __regex_alloc(&g->mem, (size_t)g->nprog + 1,
	    sizeof(*g->prog));
	if (g->prog == NULL)
		return REG_ESPACE;
	if (g->refs != 0) {
		/* What a back-reference may match: any bytes at all. */
		any = g->nsets;
		sets = realloc(g->sets, (any + 1) * sizeof(*sets));
		if (sets == NULL)
			return REG_ESPACE;
		g->sets = sets;
		memset(&sets[any], 0, sizeof(sets[any]));
		sets[any].all = true;
		g->nsets++;
	}
	later(&as, g->root, 0);
	while (as.error == 0 && (w = as.todo) != NULL) {
		const struct re_node *n = w->n;
		const uint32_t pc = w->pc;

		as.todo = w->next;
		w->next = as.spare;
		as.spare = w;
		assemble(g, &as, n, pc, any);
	}
	if (as.error == 0)
		as.error = findjumps(g);
	if (as.error == 0)
		as.error = findmust(g, &as.tmp);
	__regex_free(&as.tmp);
	return as.error;
}
