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
 * What each subexpression matched.
 *
 * XBD 9.1 wants each subpattern, from left to right, to match the longest
 * possible string, where the match as a whole comes first.  So this goes
 * down the tree with the string that a node is known to match: a sequence
 * shares it out among its operands, a repetition among its iterations,
 * the first as long as possible, and so on.  Only the last iteration goes
 * further down, as only that is reported.
 *
 * How long an operand can be depends on whether the rest can match what
 * it leaves.  A table answers that: one pass backwards over the string
 * notes, for every position, from which instructions the end can be
 * reached.  Running the operand's instructions forward, but only through
 * those, stops by itself at the longest string it can have.  So the time
 * is linear in the string for each level of the tree.
 *
 * A shortest repetition ("*?", REG_MINIMAL) takes the shortest string that
 * lets the rest match.  What has such operands prefers, in a sequence, what
 * its operands prefer, from left to right, where operands without any
 * count as one; in an alternation, the longest that any alternative
 * prefers; and in a longest repetition, what its operand prefers, again
 * and again while that is not empty.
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

#define	SMALL		1024	/* positions kept in one block */
#define	KEEP		65536	/* entries kept after use */
#define	MAXDEPTH	500	/* of shortest repetitions in the tree */

/*
 * Tables.
 */

static void
drop(struct re_layers *l)
{

	free(l->pcs);
	free(l->end);
	memset(l, 0, sizeof(*l));
}

void
__regex_freetable(struct re_table *tb)
{

	drop(&tb->check);
	drop(&tb->now);
	free(tb->in);
	tb->in = NULL;
}

static int
push(struct re_layers *l, const uint32_t *pcs, uint32_t n)
{
	size_t a, *end;
	uint32_t *p;

	if (l->apcs - l->npcs < n) {
		a = l->apcs * 2 + n + 64;
		if ((p = realloc(l->pcs, a * sizeof(*p))) == NULL)
			return REG_ESPACE;
		l->pcs = p;
		l->apcs = a;
	}
	if (l->n == l->a) {
		a = l->a * 2 + 64;
		if ((end = realloc(l->end, a * sizeof(*end))) == NULL)
			return REG_ESPACE;
		l->end = end;
		l->a = a;
	}
	if (n != 0)
		memcpy(l->pcs + l->npcs, pcs, n * sizeof(*pcs));
	l->npcs += n;
	l->end[l->n++] = l->npcs;
	return 0;
}

static const uint32_t *
layer(const struct re_layers *l, size_t i, uint32_t *n)
{
	const size_t from = i == 0 ? 0 : l->end[i - 1];

	*n = (uint32_t)(l->end[i] - from);
	return l->pcs + from;
}

static uint8_t
context(const struct re_cache *c, const struct re_text *t, size_t i)
{

	return c->g->context == 0 ? 0 : re_context(c, t, i);
}

/*
 * The instructions from which the table's end can be reached at position
 * i, given the n of them for position i + 1.
 */
static uint32_t
back(struct re_cache *c, const struct re_table *tb, const uint32_t *in,
    uint32_t n, size_t i, uint32_t *out)
{
	const struct re_guts *g = c->g;
	const struct re_inst *prog = g->prog;
	const uint32_t lo = tb->lo, hi = tb->hi;
	const uint8_t ctx = context(c, tb->t, i);
	uint32_t *stack = c->stack, sp, cls, m = 0, k = 0, j, pc, q;

	if (i == tb->e) {
		if (tb->open) {
			for (pc = lo; pc <= hi; pc++)
				out[m++] = pc;
			return m;
		}
		n = 0;
		cls = 0;
	} else
		cls = tb->t->cls[i];
	re_newgen(c);
	sp = 0;
	if (i == tb->e || tb->anywhere)
		stack[sp++] = hi;
	for (;;) {
		while (sp != 0) {
			pc = stack[--sp];
			if (c->seen[pc] == c->gen)
				continue;
			c->seen[pc] = c->gen;
			out[m++] = pc;
			if (pc > lo) {
				q = pc - 1;
				if (c->seen[q] != c->gen &&
				    (prog[q].op == RI_SPLIT ||
				    (prog[q].op == RI_ASSERT &&
				    re_holds(prog[q].x, ctx))))
					stack[sp++] = q;
			}
			for (j = g->from[pc]; j < g->from[pc + 1]; j++) {
				q = g->jump[j];
				if (q >= lo && q < hi && c->seen[q] != c->gen)
					stack[sp++] = q;
			}
		}
		/* The next one that reads the character. */
		for (;;) {
			if (k == n)
				return m;
			pc = in[k++];
			if (pc > lo && prog[pc - 1].op == RI_SET &&
			    c->seen[pc - 1] != c->gen &&
			    re_member(c, cls, prog[pc - 1].x))
				break;
		}
		stack[sp++] = pc - 1;
	}
}

/* Begin a table; "anywhere" and "open" are explained with its type. */
static int
table(struct re_cache *c, struct re_table *tb, const struct re_text *t,
    uint32_t lo, uint32_t hi, size_t s, size_t e, bool anywhere, bool open)
{
	uint32_t *a = c->list, *b = c->list2, *x, n;
	size_t p;
	int error;

	if (tb->in == NULL) {
		tb->in = calloc((size_t)c->g->nprog + 1, sizeof(*tb->in));
		if (tb->in == NULL)
			return REG_ESPACE;
		tb->gen = 0;
	}
	tb->t = t;
	tb->lo = lo;
	tb->hi = hi;
	tb->s = s;
	tb->e = e;
	tb->anywhere = anywhere;
	tb->open = open;
	tb->cur = tb->at = RE_NONE;
	tb->now.n = tb->now.npcs = tb->check.n = tb->check.npcs = 0;
	if (e - s < SMALL) {
		tb->block = SMALL;
		return 0;
	}
	/*
	 * A long string: keep the table at some positions only, and compute
	 * the block between two of them again when it is needed.
	 */
	for (tb->block = SMALL / 4; tb->block < (e - s) / tb->block;)
		tb->block *= 2;
	n = back(c, tb, NULL, 0, e, a);
	for (p = e; ; p--) {
		if ((p - s) % tb->block == 0) {
			if ((error = push(&tb->check, a, n)) != 0)
				return error;
			if (p - s == tb->block)
				return 0;
		}
		n = back(c, tb, a, n, p - 1, b);
		x = a;
		a = b;
		b = x;
	}
}

/* Make tb->in say what holds for position i. */
static int
load(struct re_cache *c, struct re_table *tb, size_t i)
{
	const size_t k = (i - tb->s) / tb->block;
	const uint32_t *in;
	uint32_t n, j;
	size_t first, p;
	int error;

	if (tb->at == i)
		return 0;
	if (k != tb->cur) {
		first = tb->s + k * tb->block;
		tb->cur = RE_NONE;
		tb->now.n = tb->now.npcs = 0;
		if (tb->e - first < tb->block) {
			p = tb->e;
			n = back(c, tb, NULL, 0, p, c->list3);
		} else {
			p = first + tb->block - 1;
			in = layer(&tb->check, tb->check.n - 1 - k, &n);
			n = back(c, tb, in, n, p, c->list3);
		}
		tb->top = p;
		for (;;) {
			if ((error = push(&tb->now, c->list3, n)) != 0)
				return error;
			if (p == first)
				break;
			in = layer(&tb->now, tb->now.n - 1, &n);
			n = back(c, tb, in, n, --p, c->list3);
		}
		tb->cur = k;
	}
	if (++tb->gen == 0) {
		memset(tb->in, 0, ((size_t)c->g->nprog + 1) *
		    sizeof(*tb->in));
		tb->gen = 1;
	}
	in = layer(&tb->now, tb->top - i, &n);
	for (j = 0; j < n; j++)
		tb->in[in[j]] = tb->gen;
	tb->at = i;
	return 0;
}

static void
endtable(struct re_table *tb)
{

	if (tb->now.apcs > KEEP)
		drop(&tb->now);
	if (tb->check.apcs > KEEP)
		drop(&tb->check);
}

/*
 * Walking through the program.
 */

struct walk {
	struct re_cache	*c;
	const struct re_text *t;
	int		 ntables;	/* 2: with and without what may follow */
	int		 error;
	int		 depth;
};

/*
 * Add the instructions that read a character and can be reached from pc
 * at the position loaded in tb, if the end can be reached from them.  b
 * is where the operand's instructions end.  Without a table, all count.
 */
static uint32_t
follow(struct re_cache *c, const struct re_table *tb, uint32_t pc, uint32_t b,
    uint8_t ctx, uint32_t *out, uint32_t n, bool *end)
{
	const struct re_inst *prog = c->g->prog;
	uint32_t *stack = c->stack, sp = 0;

	stack[sp++] = pc;
	while (sp != 0) {
		pc = stack[--sp];
		if (c->seen[pc] == c->gen ||
		    (tb != NULL && tb->in[pc] != tb->gen))
			continue;
		c->seen[pc] = c->gen;
		if (pc == b) {
			*end = true;
			continue;
		}
		switch (prog[pc].op) {
		case RI_SET:
			out[n++] = pc;
			break;
		case RI_ASSERT:
			if (re_holds(prog[pc].x, ctx))
				stack[sp++] = pc + 1;
			break;
		case RI_SPLIT:
			stack[sp++] = pc + 1;
			/* FALLTHROUGH */
		default:
			stack[sp++] = prog[pc].x;
			break;
		}
	}
	return n;
}

/*
 * Where can the instructions from a to b, started at position i, end so
 * that what follows matches: the last such position, or the first.
 * RE_UNKNOWN: maybe after the text at hand.
 */
static size_t
extreme(struct walk *w, struct re_table *tb, uint32_t a, uint32_t b, size_t i,
    bool first)
{
	struct re_cache *c = w->c;
	const struct re_inst *prog = c->g->prog;
	uint32_t *now = c->list, *next = c->list2, *x, n, m, k, cls;
	size_t best = RE_NONE;
	uint8_t ctx;
	bool end = false;

	if ((w->error = load(c, tb, i)) != 0)
		return RE_NONE;
	re_newgen(c);
	n = follow(c, tb, a, b, context(c, w->t, i), now, 0, &end);
	for (;;) {
		if (end) {
			best = i;
			if (first)
				break;
		}
		if (n == 0)
			break;
		if (i == tb->e) {
			best = RE_UNKNOWN;
			break;
		}
		cls = w->t->cls[i++];
		if ((w->error = load(c, tb, i)) != 0)
			return RE_NONE;
		re_newgen(c);
		ctx = context(c, w->t, i);
		end = false;
		for (k = m = 0; k < n; k++)
			if (re_member(c, cls, prog[now[k]].x))
				m = follow(c, tb, now[k] + 1, b, ctx, next, m,
				    &end);
		x = now;
		now = next;
		next = x;
		n = m;
	}
	return best;
}

/* The same with all tables, which have to agree. */
static size_t
operand(struct walk *w, uint32_t a, uint32_t b, size_t i, bool first)
{
	size_t p, q;

	p = extreme(w, &w->c->table[0], a, b, i, first);
	if (w->ntables == 1 || w->error != 0 || p == RE_UNKNOWN)
		return p;
	q = extreme(w, &w->c->table[1], a, b, i, first);
	return p == q ? p : RE_UNKNOWN;
}

/* Can the end be reached from pc at i?  1, 0, or -1 for unknown. */
static int
possible(struct walk *w, uint32_t pc, size_t i)
{
	struct re_table *tb = w->c->table;
	bool yes[2] = { false, false };
	int k;

	for (k = 0; k < w->ntables; k++) {
		if ((w->error = load(w->c, &tb[k], i)) != 0)
			return -1;
		yes[k] = tb[k].in[pc] == tb[k].gen;
	}
	return w->ntables == 2 && yes[0] != yes[1] ? -1 : yes[0];
}

static size_t prefer(struct walk *, const struct re_node *, uint32_t, size_t);

/*
 * The operands from *np on, up to stop, that are chosen together, as
 * described at the top.  Give their end, and move *np and *pcp past them.
 */
static size_t
preferpart(struct walk *w, const struct re_node **np,
    const struct re_node *stop, uint32_t *pcp, size_t i)
{
	const struct re_node *n = *np;
	const uint32_t pc = *pcp;
	uint32_t b = pc;

	if (n->flags & RN_MINIMAL) {
		*np = n->next;
		*pcp = pc + n->size;
		return prefer(w, n, pc, i);
	}
	for (; n != stop && !(n->flags & RN_MINIMAL); n = n->next)
		b += n->size;
	*np = n;
	*pcp = b;
	return operand(w, pc, b, i, false);
}

/* Where a node that starts at i prefers to end. */
static size_t
prefer(struct walk *w, const struct re_node *n, uint32_t pc, size_t i)
{
	const uint32_t end = pc + n->size;
	const struct re_node *s;
	size_t best = RE_NONE, q;
	uint32_t a;
	int count, yes;

	if (!(n->flags & RN_MINIMAL) || (n->type == RE_REP && n->minimal))
		return operand(w, pc, end, i, (n->flags & RN_MINIMAL) != 0);
	if (++w->depth > MAXDEPTH) {
		w->error = REG_ESPACE;
		return RE_NONE;
	}
	switch (n->type) {
	case RE_ALT:
		for (s = n->sub; s != NULL; s = s->next) {
			if (s->next != NULL)
				pc++;
			if ((yes = possible(w, pc, i)) < 0)
				goto unknown;
			if (yes) {
				q = prefer(w, s, pc, i);
				if (w->error != 0 || q == RE_UNKNOWN)
					goto unknown;
				if (q != RE_NONE && (best == RE_NONE ||
				    q > best))
					best = q;
			}
			pc += s->size + 1;
		}
		break;
	case RE_REP:
		for (count = 0; n->max == RE_INFINITE || count < n->max;
		    count++) {
			a = __regex_copy(n, pc, count);
			if ((yes = possible(w, a, i)) < 0)
				goto unknown;
			if (!yes)
				break;
			q = prefer(w, n->sub, a, i);
			if (w->error != 0 || q == RE_UNKNOWN)
				goto unknown;
			if (q == i && count >= n->min) {
				if ((yes = possible(w, end, i)) < 0)
					goto unknown;
				if (yes)
					break;
				q = operand(w, a, a + n->sub->size, i, false);
				if (w->error != 0 || q == RE_UNKNOWN)
					goto unknown;
			}
			if (q == RE_NONE || (q == i && count >= n->min))
				break;
			i = q;
		}
		best = i;
		break;
	default:
		for (s = n->sub; s != NULL;) {
			i = preferpart(w, &s, NULL, &pc, i);
			if (w->error != 0 || i == RE_UNKNOWN)
				goto unknown;
			if (i == RE_NONE)
				break;
		}
		best = i;
		break;
	}
	w->depth--;
	return best;
unknown:
	w->depth--;
	return RE_UNKNOWN;
}

/*
 * The end of the match that starts at the start of the text, for an RE
 * with shortest repetitions.  If the subject goes on after the text, that
 * may be unknown.
 */
int
__regex_shortest(struct re_cache *c, const struct re_text *t, bool final,
    size_t *end)
{
	const struct re_guts *g = c->g;
	struct walk w = { c, t, final ? 1 : 2, 0, 0 };
	int k, error = 0;

	for (k = 0; k < w.ntables && error == 0; k++)
		error = table(c, &c->table[k], t, 0, g->nprog, 0, t->n, true,
		    k == 1);
	if (error == 0) {
		*end = prefer(&w, g->root, 0, 0);
		error = w.error;
	}
	for (k = 0; k < w.ntables; k++)
		endtable(&c->table[k]);
	return error;
}

/* The first position from which the whole RE matches up to the end. */
int
__regex_first(struct re_cache *c, const struct re_text *t, size_t *start)
{
	const struct re_guts *g = c->g;
	const struct re_table tb = {
		.t = t, .lo = 0, .hi = g->nprog, .s = 0, .e = t->n
	};
	uint32_t *a = c->list, *b = c->list2, *x, n;
	size_t p;

	*start = RE_NONE;
	n = back(c, &tb, NULL, 0, t->n, a);
	for (p = t->n; ; p--) {
		/* Instruction 0 was reached if it was seen. */
		if (c->seen[0] == c->gen)
			*start = p;
		if (p == 0 || n == 0)
			return 0;
		n = back(c, &tb, a, n, p - 1, b);
		x = a;
		a = b;
		b = x;
	}
}

/*
 * All positions, in order, where the instructions from a to b, started at
 * i, can end; there is room for all.
 */
int
__regex_ends(struct re_cache *c, const struct re_text *t, uint32_t a,
    uint32_t b, size_t i, size_t *ends, size_t *nends)
{
	const struct re_inst *prog = c->g->prog;
	uint32_t *now = c->list, *next = c->list2, *x, n, m, k, cls;
	bool end = false;
	uint8_t ctx;

	*nends = 0;
	re_newgen(c);
	n = follow(c, NULL, a, b, context(c, t, i), now, 0, &end);
	for (;;) {
		if (end) {
			if (ends != NULL)
				ends[*nends] = i;
			(*nends)++;
			if (ends == NULL)
				return 0;
		}
		if (n == 0 || i == t->n)
			return 0;
		cls = t->cls[i++];
		re_newgen(c);
		ctx = context(c, t, i);
		end = false;
		for (k = m = 0; k < n; k++)
			if (re_member(c, cls, prog[now[k]].x))
				m = follow(c, NULL, now[k] + 1, b, ctx, next,
				    m, &end);
		x = now;
		now = next;
		next = x;
		n = m;
	}
}

/*
 * Going down the tree.
 */

/* A node, or operands of a sequence up to stop, and what they matched. */
struct part {
	struct part		*link;
	const struct re_node	*n, *stop;
	uint32_t		 pc;
	size_t			 s, e;
	bool			 seq;
};

struct parts {
	struct part	*todo, *spare;
	size_t		 nmatch;
};

static void
later(struct walk *w, struct parts *ps, const struct part *new)
{
	struct part *p = ps->spare;

	if (p != NULL)
		ps->spare = p->link;
	else if ((p = __regex_alloc(&w->c->tmp, 1, sizeof(*p))) == NULL) {
		w->error = REG_ESPACE;
		return;
	}
	*p = *new;
	p->link = ps->todo;
	ps->todo = p;
}

/* Note one node, if it has groups that are asked for. */
static void
descend(struct walk *w, struct parts *ps, const struct re_node *n,
    uint32_t pc, size_t s, size_t e)
{

	if (n->mingroup < ps->nmatch)
		later(w, ps, &(struct part){ .n = n, .pc = pc, .s = s,
		    .e = e });
}

/* Share out s to e among the operands from first up to stop. */
static void
sequence(struct walk *w, struct parts *ps, const struct re_node *first,
    const struct re_node *stop, uint32_t pc, size_t s, size_t e)
{
	const struct re_node *n, *m;
	uint32_t varying = 0, end = pc, a;
	size_t fixed = 0, i = s, q;
	bool minimal = false, ready = false;

	for (n = first; n != stop; n = n->next) {
		end += n->size;
		if (n->width == RE_VARIES)
			varying++;
		else
			fixed += n->width;
		if (n->flags & RN_MINIMAL)
			minimal = true;
	}
	for (n = first; n != stop && w->error == 0; i = q) {
		/* Are there groups in the rest? */
		for (m = n; m != stop && m->mingroup >= ps->nmatch;)
			m = m->next;
		if (m == stop)
			return;

		a = pc;
		if (n->width != RE_VARIES) {
			fixed -= n->width;
			q = i + n->width;
		} else if (varying == 1)
			q = e - fixed;
		else {
			if (!ready) {
				ready = true;
				w->error = table(w->c, &w->c->table[0], w->t,
				    pc, end, i, e, false, false);
				if (w->error != 0)
					return;
			}
			if (minimal && !(n->flags & RN_MINIMAL)) {
				/* What is chosen together is shared later. */
				m = n;
				q = preferpart(w, &n, stop, &pc, i);
				if (w->error != 0 || q == RE_NONE)
					return;
				later(w, ps, &(struct part){ .n = m,
				    .stop = n, .pc = a, .s = i, .e = q,
				    .seq = true });
				for (; m != n; m = m->next)
					if (m->width == RE_VARIES)
						varying--;
					else
						fixed -= m->width;
				continue;
			}
			q = prefer(w, n, pc, i);
			varying--;
		}
		if (w->error != 0 || q == RE_NONE)
			return;
		descend(w, ps, n, a, i, q);
		pc += n->size;
		n = n->next;
	}
}

/* Which alternative matched s to e?  The first one that can. */
static void
alternation(struct walk *w, struct parts *ps, const struct re_node *n,
    uint32_t pc, size_t s, size_t e)
{
	struct re_cache *c = w->c;
	const struct re_table tb = {
		.t = w->t, .lo = pc, .hi = pc + n->size, .s = s, .e = e
	};
	uint32_t *a = c->list, *b = c->list2, *x, k;
	size_t p;

	k = back(c, &tb, NULL, 0, e, a);
	for (p = e; p > s; p--) {
		k = back(c, &tb, a, k, p - 1, b);
		x = a;
		a = b;
		b = x;
	}
	for (n = n->sub; n != NULL; n = n->next) {
		if (n->next != NULL)
			pc++;
		if (c->seen[pc] == c->gen) {
			descend(w, ps, n, pc, s, e);
			return;
		}
		pc += n->size + 1;
	}
}

/* The last iteration that s to e needs. */
static void
repetition(struct walk *w, struct parts *ps, const struct re_node *n,
    uint32_t pc, size_t s, size_t e)
{
	const struct re_node *body = n->sub;
	struct re_cache *c = w->c;
	size_t i = s, last = s, q;
	uint32_t a;
	int count;

	if (n->max == 0)
		return;
	if (s == e) {
		if (n->min == 0) {
			const struct re_table tb = {
				.t = w->t, .lo = pc + 1,
				.hi = pc + 1 + body->size, .s = s, .e = e
			};

			/* Matching "" once is better than not at all. */
			if (n->minimal || !(body->flags & RN_NULLABLE))
				return;
			(void)back(c, &tb, NULL, 0, e, c->list);
			if (c->seen[tb.lo] != c->gen)
				return;
		}
	} else if (body->width != RE_VARIES && body->width != 0)
		last = e - body->width;
	else {
		w->error = table(c, &c->table[0], w->t, pc, pc + n->size, s, e,
		    false, false);
		for (count = 0; w->error == 0 && i < e; count++) {
			a = __regex_copy(n, pc, count);
			q = prefer(w, body, a, i);
			if (w->error == 0 && q == i && count >= n->min)
				q = operand(w, a, a + body->size, i, false);
			if (w->error != 0 || q == RE_NONE ||
			    (q == i && count >= n->min))
				return;
			last = i;
			i = q;
		}
		/* What is left of the minimum matches "" at the end. */
		if (count < n->min)
			last = e;
	}
	descend(w, ps, body, __regex_copy(n, pc, 0), last, e);
}

/*
 * What the groups inside of node n, whose instructions are at pc, matched,
 * if n matched the characters from s to e.  Groups that took no part are
 * left alone.
 */
int
__regex_submatch(struct re_cache *c, const struct re_text *t,
    const struct re_node *n, uint32_t pc, size_t s, size_t e, size_t nmatch,
    regmatch_t *pmatch)
{
	const struct re_mark mark = __regex_mark(&c->tmp);
	struct walk w = { c, t, 1, 0, 0 };
	struct parts ps = { NULL, NULL, nmatch };
	struct part p, *pp;

	descend(&w, &ps, n, pc, s, e);
	while (w.error == 0 && (pp = ps.todo) != NULL) {
		p = *pp;
		ps.todo = pp->link;
		pp->link = ps.spare;
		ps.spare = pp;
		if (p.seq) {
			sequence(&w, &ps, p.n, p.stop, p.pc, p.s, p.e);
			continue;
		}
		switch (p.n->type) {
		case RE_GROUP:
			if (p.n->arg < nmatch) {
				pmatch[p.n->arg].rm_so =
				    (regoff_t)re_offset(t, p.s);
				pmatch[p.n->arg].rm_eo =
				    (regoff_t)re_offset(t, p.e);
			}
			descend(&w, &ps, p.n->sub, p.pc, p.s, p.e);
			break;
		case RE_CAT:
			sequence(&w, &ps, p.n->sub, NULL, p.pc, p.s, p.e);
			break;
		case RE_ALT:
			alternation(&w, &ps, p.n, p.pc, p.s, p.e);
			break;
		case RE_REP:
			repetition(&w, &ps, p.n, p.pc, p.s, p.e);
			break;
		default:
			break;
		}
	}
	endtable(&c->table[0]);
	__regex_release(&c->tmp, mark);
	return w.error;
}
