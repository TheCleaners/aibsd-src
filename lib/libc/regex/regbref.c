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
 * Expressions with back-references.
 *
 * What "\1" matches depends on what the group matched, so no automaton
 * can do this, and in general nothing can do it fast.  This is a search
 * through all ways to match, but one that never goes through the same
 * place twice: a place is what is still to be matched, the position, and
 * what the groups that back-references name have matched.
 *
 * What is still to be matched is a list of goals.  Equal lists are the
 * same object, so that places can be compared.  Parts of the RE that
 * neither contain back-references nor groups that these name are matched
 * by the automaton, in one step.
 *
 * The first search is for the end of the longest match.  In the second
 * the end is known, and it tries what operands may match from the longest
 * string to the shortest, so that what it finds first is what XBD 9.1 asks
 * for.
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

#define	MAXPLACES	(1U << 22)
#define	KEEPPLACES	(1U << 14)	/* from one start to the next */
#define	NREFS		9

/* Tables of unique objects. */
struct entry {
	struct entry	*link;
	uint32_t	 hash;
};
struct table {
	struct entry	**bucket;
	size_t		 nbucket, n;
};

enum goaltype { G_NODE, G_SEQUENCE, G_REPEAT, G_CLOSE };

struct goalkey {
	const struct re_node	*n;	/* not for G_CLOSE */
	const struct goal	*next;
	size_t			 start;	/* of the iteration or the group */
	size_t			 end;	/* where n has to end; or RE_NONE */
	uint32_t		 pc;	/* of n; G_CLOSE: the group */
	uint16_t		 count;	/* iterations done */
	uint16_t		 type;
};
struct goal {
	struct entry		 e;
	struct goalkey		 k;
};

/* What the groups that back-references name have matched. */
struct capskey {
	size_t			 so[NREFS], eo[NREFS];
};
struct caps {
	struct entry		 e;
	struct capskey		 k;
};

struct placekey {
	const struct goal	*goal;
	const struct caps	*caps;
	size_t			 pos;
};

/* How a place was reached, for what the groups matched. */
struct event {
	struct event		*prev;
	const struct re_node	*n;	/* matched as a whole, or repeated */
	size_t			 s, e;	/* RE_NONE: n's groups are void */
	uint32_t		 pc;	/* n == NULL: the group */
};

struct todo {
	struct todo		*link;
	struct placekey		 k;
	struct event		*log;
};

struct search {
	struct re_cache		*c;
	const struct re_text	*t;
	const unsigned char	*s;
	struct table		 goals, caps, places;
	struct todo		*todo, *spare;
	size_t			*ends;
	size_t			 end;	/* of the match, if known */
	uint32_t		 nplaces;
	int			 error;
};

static uint32_t
hash(const void *key, size_t size)
{
	const unsigned char *p = key;
	uint64_t h = 0, w;

	for (; size >= sizeof(w); size -= sizeof(w), p += sizeof(w)) {
		memcpy(&w, p, sizeof(w));
		h = (h ^ w) * 0x9e3779b97f4a7c15ULL;
		h ^= h >> 32;
	}
	if (size != 0) {
		w = 0;
		memcpy(&w, p, size);
		h = (h ^ w) * 0x9e3779b97f4a7c15ULL;
		h ^= h >> 32;
	}
	return (uint32_t)h;
}

/* The object that has the key, made if there is none; *isnew says so. */
static void *
intern(struct search *sr, struct table *tb, const void *key, size_t size,
    bool *isnew)
{
	const size_t head = offsetof(struct goal, k);
	const uint32_t h = hash(key, size);
	struct entry *e, *next, **b;
	size_t i, n;

	if (tb->n >= tb->nbucket) {
		n = tb->nbucket == 0 ? 16 : tb->nbucket * 4;
		if ((b = __regex_alloc(&sr->c->tmp, n, sizeof(*b))) == NULL) {
			sr->error = REG_ESPACE;
			return NULL;
		}
		memset(b, 0, n * sizeof(*b));
		for (i = 0; i < tb->nbucket; i++)
			for (e = tb->bucket[i]; e != NULL; e = next) {
				next = e->link;
				e->link = b[e->hash & (n - 1)];
				b[e->hash & (n - 1)] = e;
			}
		tb->bucket = b;
		tb->nbucket = n;
	}
	b = &tb->bucket[h & (tb->nbucket - 1)];
	for (e = *b; e != NULL; e = e->link)
		if (e->hash == h && memcmp((char *)e + head, key, size) == 0) {
			if (isnew != NULL)
				*isnew = false;
			return e;
		}
	if ((e = __regex_alloc(&sr->c->tmp, 1, head + size)) == NULL) {
		sr->error = REG_ESPACE;
		return NULL;
	}
	memcpy((char *)e + head, key, size);
	e->hash = h;
	e->link = *b;
	*b = e;
	tb->n++;
	if (isnew != NULL)
		*isnew = true;
	return e;
}

static const struct goal *
goal(struct search *sr, enum goaltype type, const struct re_node *n,
    uint32_t pc, int count, size_t start, size_t end, const struct goal *next)
{
	struct goalkey k;

	memset(&k, 0, sizeof(k));
	k.n = n;
	k.next = next;
	k.start = start;
	k.end = end;
	k.pc = pc;
	k.count = (uint16_t)count;
	k.type = (uint16_t)type;
	return intern(sr, &sr->goals, &k, sizeof(k), NULL);
}

/* Is a certain character wanted next, and not there? */
static bool
hopeless(const struct search *sr, const struct goal *g, size_t pos)
{
	const struct re_node *n;

	while (g != NULL && g->k.type == G_CLOSE)
		g = g->k.next;
	if (g == NULL)
		return sr->end != RE_NONE && pos != sr->end;
	if (g->k.type == G_REPEAT)
		return false;
	for (n = g->k.n; n->type == RE_CAT || n->type == RE_GROUP;)
		n = n->sub;
	return n->type == RE_SET && (pos == sr->t->n ||
	    !re_member(sr->c, sr->t->cls[pos], n->arg));
}

/* What is noted last is tried first. */
static void
later(struct search *sr, const struct goal *g, const struct caps *caps,
    size_t pos, struct event *log)
{
	struct todo *td = sr->spare;

	if (sr->error != 0 || hopeless(sr, g, pos))
		return;
	if (td != NULL)
		sr->spare = td->link;
	else if ((td = __regex_alloc(&sr->c->tmp, 1, sizeof(*td))) == NULL) {
		sr->error = REG_ESPACE;
		return;
	}
	memset(&td->k, 0, sizeof(td->k));
	td->k.goal = g;
	td->k.caps = caps;
	td->k.pos = pos;
	td->log = log;
	td->link = sr->todo;
	sr->todo = td;
}

static struct event *
event(struct search *sr, struct event *prev, const struct re_node *n,
    uint32_t pc, size_t s, size_t e)
{
	struct event *ev;

	if ((ev = __regex_alloc(&sr->c->tmp, 1, sizeof(*ev))) == NULL) {
		sr->error = REG_ESPACE;
		return NULL;
	}
	*ev = (struct event){ prev, n, s, e, pc };
	return ev;
}

/* Can the automaton match the node in one step? */
static bool
simple(const struct search *sr, const struct re_node *n)
{

	return n->refs == 0 && (n->groups & sr->c->g->refs) == 0 &&
	    (!(n->flags & RN_MINIMAL) || (n->type == RE_REP && n->minimal));
}

static bool
samecase(uint32_t a, uint32_t b)
{

	if (a == b)
		return true;
	if (a == RE_BADCHAR || b == RE_BADCHAR)
		return false;
	return towlower((wint_t)a) == towlower((wint_t)b) ||
	    towupper((wint_t)a) == towupper((wint_t)b);
}

/* The end of a back-reference to s..e at pos, or RE_NONE. */
static size_t
reference(const struct search *sr, size_t s, size_t e, size_t pos)
{
	const struct re_text *t = sr->t;
	const size_t n = e - s;
	size_t i, from, to, len;

	if (t->n - pos < n)
		return RE_NONE;
	if (t->chars != NULL) {
		for (i = 0; i < n; i++)
			if (!samecase(t->chars[s + i], t->chars[pos + i]))
				return RE_NONE;
		return pos + n;
	}
	from = re_offset(t, s);
	to = re_offset(t, pos);
	len = re_offset(t, e) - from;
	/* Bytes that are no characters may end up in one here. */
	if (re_offset(t, pos + n) - to != len ||
	    memcmp(sr->s + from, sr->s + to, len) != 0)
		return RE_NONE;
	return pos + n;
}

/*
 * Where can node n, or what an automaton takes it for, end?  The result
 * is in sr->ends.
 */
static size_t
ends(struct search *sr, const struct re_node *n, uint32_t pc, size_t pos,
    size_t limit)
{
	size_t count = 0;

	sr->error = __regex_ends(sr->c, sr->t, pc, pc + n->size, pos,
	    sr->ends, &count);
	if (sr->error != 0)
		return 0;
	if (limit != RE_NONE)
		while (count != 0 && sr->ends[count - 1] > limit)
			count--;
	return count;
}

/* Go on with a repetition after count iterations. */
static void
repeat(struct search *sr, const struct goalkey *k, int count,
    const struct caps *caps, size_t pos, struct event *log)
{
	const struct re_node *n = k->n, *body = n->sub;
	const bool more = n->max == RE_INFINITE || count < n->max;
	const bool enough = count >= n->min &&
	    (k->end == RE_NONE || pos == k->end);
	const uint32_t pc = __regex_copy(n, k->pc, 0);
	const struct re_guts *g = sr->c->g;
	const uint16_t void_ = body->groups & g->refs;
	const struct goal *after;
	const struct caps *c2 = caps;
	struct event *l2 = log;
	struct capskey ck;
	size_t start, i, nends;
	int left;

	if (enough && !n->minimal)
		later(sr, k->next, caps, pos, log);
	if (more) {
		if (void_ != 0) {
			ck = caps->k;
			for (i = 0; i < NREFS; i++)
				if (void_ & (2U << i))
					ck.so[i] = ck.eo[i] = RE_NONE;
			c2 = intern(sr, &sr->caps, &ck, sizeof(ck), NULL);
		}
		if (body->ngroups != 0)
			l2 = event(sr, log, body, 0, RE_NONE, RE_NONE);
		/* Without an upper bound, count no further than matters. */
		left = count + 1;
		if (n->max == RE_INFINITE && left > n->min + 2)
			left = n->min + 2;
		start = body->flags & RN_NULLABLE ? pos : 0;
		after = goal(sr, G_REPEAT, n, k->pc, left, start, k->end,
		    k->next);
		if (sr->error != 0)
			return;
		if (k->end == RE_NONE)
			later(sr, goal(sr, G_NODE, body, pc, 0, 0, RE_NONE,
			    after), c2, pos, l2);
		else {
			nends = ends(sr, body, pc, pos, k->end);
			for (i = 0; i < nends && sr->error == 0; i++)
				later(sr, goal(sr, G_NODE, body, pc, 0, 0,
				    sr->ends[i], after), c2, pos, l2);
		}
	}
	if (enough && n->minimal)
		later(sr, k->next, caps, pos, log);
}

/* Match one node, then go on with next. */
static void
node(struct search *sr, const struct re_node *n, uint32_t pc, size_t end,
    const struct goal *next, const struct caps *caps, size_t pos,
    struct event *log)
{
	const struct re_text *t = sr->t;
	const struct re_node *s;
	const struct goal **branch;
	struct event *l2;
	size_t i, count, q;

	if (simple(sr, n) && n->type != RE_ASSERT) {
		count = ends(sr, n, pc, pos, end);
		for (i = 0; i < count && sr->error == 0; i++) {
			/* In the reverse order of preference. */
			q = sr->ends[(n->flags & RN_MINIMAL) ? count - 1 - i :
			    i];
			if (end != RE_NONE && q != end)
				continue;
			l2 = n->ngroups == 0 ? log :
			    event(sr, log, n, pc, pos, q);
			later(sr, next, caps, q, l2);
		}
		return;
	}
	switch (n->type) {
	case RE_ASSERT:
		if ((end == RE_NONE || end == pos) &&
		    re_holds(n->arg, re_context(sr->c, t, pos)))
			later(sr, next, caps, pos, log);
		break;
	case RE_BACKREF:
		if (caps->k.so[n->arg - 1] == RE_NONE)
			break;
		q = reference(sr, caps->k.so[n->arg - 1],
		    caps->k.eo[n->arg - 1], pos);
		if (q != RE_NONE && (end == RE_NONE || q == end))
			later(sr, next, caps, q, log);
		break;
	case RE_GROUP:
		next = goal(sr, G_CLOSE, NULL, n->arg, 0, pos, 0, next);
		if (sr->error == 0)
			later(sr, goal(sr, G_NODE, n->sub, pc, 0, 0, end,
			    next), caps, pos, log);
		break;
	case RE_CAT:
		later(sr, goal(sr, G_SEQUENCE, n->sub, pc, 0, 0, end, next),
		    caps, pos, log);
		break;
	case RE_REP:
		repeat(sr, &(struct goalkey){ .n = n, .pc = pc, .end = end,
		    .next = next }, 0, caps, pos, log);
		break;
	case RE_ALT:
		for (count = 0, s = n->sub; s != NULL; s = s->next)
			count++;
		branch = __regex_alloc(&sr->c->tmp, count, sizeof(*branch));
		if (branch == NULL) {
			sr->error = REG_ESPACE;
			return;
		}
		for (i = 0, s = n->sub; s != NULL; s = s->next) {
			if (s->next != NULL)
				pc++;
			branch[i++] = goal(sr, G_NODE, s, pc, 0, 0, end, next);
			pc += s->size + 1;
		}
		while (i-- > 0)
			later(sr, branch[i], caps, pos, log);
		break;
	default:
		break;
	}
}

/* Go on from one place. */
static void
expand(struct search *sr, const struct goalkey *k, const struct caps *caps,
    size_t pos, struct event *log)
{
	const struct re_node *n = k->n;
	const struct goal *rest;
	struct capskey ck;
	size_t count, i;

	switch (k->type) {
	case G_NODE:
		node(sr, n, k->pc, k->end, k->next, caps, pos, log);
		break;
	case G_SEQUENCE:
		if (n->next == NULL) {
			node(sr, n, k->pc, k->end, k->next, caps, pos, log);
			break;
		}
		rest = goal(sr, G_SEQUENCE, n->next, k->pc + n->size, 0, 0,
		    k->end, k->next);
		if (sr->error != 0)
			break;
		if (k->end == RE_NONE || simple(sr, n)) {
			node(sr, n, k->pc, RE_NONE, rest, caps, pos, log);
			break;
		}
		count = ends(sr, n, k->pc, pos, k->end);
		for (i = 0; i < count && sr->error == 0; i++)
			later(sr, goal(sr, G_NODE, n, k->pc, 0, 0,
			    sr->ends[(n->type == RE_REP && n->minimal) ?
			    count - 1 - i : i], rest), caps, pos, log);
		break;
	case G_REPEAT:
		/*
		 * An iteration beyond the minimum that matched "" is of use
		 * only if it is the only one.
		 */
		if ((n->sub->flags & RN_NULLABLE) && pos == k->start &&
		    k->count > n->min) {
			if (k->count == 1 && !n->minimal &&
			    (k->end == RE_NONE || pos == k->end))
				later(sr, k->next, caps, pos, log);
			break;
		}
		repeat(sr, k, k->count, caps, pos, log);
		break;
	case G_CLOSE:
		if (k->pc <= NREFS && (sr->c->g->refs & (1U << k->pc))) {
			ck = caps->k;
			ck.so[k->pc - 1] = k->start;
			ck.eo[k->pc - 1] = pos;
			caps = intern(sr, &sr->caps, &ck, sizeof(ck), NULL);
		}
		log = event(sr, log, NULL, k->pc, k->start, pos);
		later(sr, k->next, caps, pos, log);
		break;
	default:
		break;
	}
}

/* Forget all places, and give back the memory. */
static void
forget(struct search *sr, struct re_mark mark)
{

	__regex_release(&sr->c->tmp, mark);
	memset(&sr->goals, 0, sizeof(sr->goals));
	memset(&sr->caps, 0, sizeof(sr->caps));
	memset(&sr->places, 0, sizeof(sr->places));
	sr->todo = sr->spare = NULL;
	sr->nplaces = 0;
}

/*
 * One search from start: for the end sr->end, or for the last one.  With
 * any, any match will do, and so does the first for shortest repetitions.
 *
 * What was tried from an earlier start and led nowhere doesn't lead
 * anywhere from this one, so those places are not visited again.
 */
static size_t
run(struct search *sr, size_t start, bool any, struct event **log)
{
	const struct goal *g;
	const struct caps *caps;
	struct todo *td, now;
	struct capskey ck;
	size_t best = RE_NONE, i;
	bool isnew;

	*log = NULL;
	memset(&ck, 0, sizeof(ck));
	for (i = 0; i < NREFS; i++)
		ck.so[i] = ck.eo[i] = RE_NONE;
	caps = intern(sr, &sr->caps, &ck, sizeof(ck), NULL);
	g = goal(sr, G_NODE, sr->c->g->root, 0, 0, 0, sr->end, NULL);
	later(sr, g, caps, start, NULL);
	while (sr->error == 0 && (td = sr->todo) != NULL) {
		now = *td;
		sr->todo = td->link;
		td->link = sr->spare;
		sr->spare = td;
		if (now.k.goal == NULL) {
			if (best == RE_NONE || now.k.pos > best) {
				best = now.k.pos;
				*log = now.log;
			}
			if (any || sr->end != RE_NONE || best == sr->t->n)
				break;
			continue;
		}
		(void)intern(sr, &sr->places, &now.k, sizeof(now.k), &isnew);
		if (sr->error != 0 || !isnew)
			continue;
		if (++sr->nplaces > MAXPLACES) {
			sr->error = REG_ESPACE;
			break;
		}
		expand(sr, &now.k.goal->k, now.k.caps, now.k.pos, now.log);
	}
	return best;
}

/* Tell what the groups matched, from the events in the order they came. */
static int
report(struct search *sr, struct event *log, size_t nmatch,
    regmatch_t *pmatch)
{
	struct event *ev, *prev;
	struct event *next = NULL;
	uint32_t i;
	int error = 0;

	/* Turn the list around. */
	for (ev = log; ev != NULL; ev = prev) {
		prev = ev->prev;
		ev->prev = next;
		next = ev;
	}
	for (; next != NULL && error == 0; next = next->prev) {
		if (next->n == NULL) {
			if (next->pc < nmatch) {
				pmatch[next->pc].rm_so =
				    (regoff_t)re_offset(sr->t, next->s);
				pmatch[next->pc].rm_eo =
				    (regoff_t)re_offset(sr->t, next->e);
			}
		} else if (next->s == RE_NONE) {
			for (i = next->n->mingroup; i < next->n->mingroup +
			    next->n->ngroups && i < nmatch; i++)
				pmatch[i].rm_so = pmatch[i].rm_eo = -1;
		} else
			error = __regex_submatch(sr->c, sr->t, next->n,
			    next->pc, next->s, next->e, nmatch, pmatch);
	}
	return error;
}

/*
 * Match the text t of the subject s, which starts no later than the first
 * match and goes on to the end of the subject.
 */
int
__regex_backref(struct re_cache *c, const struct re_text *t,
    const unsigned char *s, size_t nmatch, regmatch_t *pmatch)
{
	const struct re_guts *g = c->g;
	struct event *log;
	const bool minimal = (g->root->flags & RN_MINIMAL) != 0;
	struct search sr;
	struct re_mark mark;
	size_t start, end = RE_NONE, n;

	memset(&sr, 0, sizeof(sr));
	sr.c = c;
	sr.t = t;
	sr.s = s;
	sr.ends = __regex_alloc(&c->tmp, t->n + 1, sizeof(*sr.ends));
	if (sr.ends == NULL)
		return REG_ESPACE;
	mark = __regex_mark(&c->tmp);
	sr.end = RE_NONE;
	for (start = 0; ; start++) {
		/* Would an automaton match here? */
		sr.error = __regex_ends(c, t, 0, g->root->size, start, NULL,
		    &n);
		if (sr.error == 0 && n != 0)
			end = run(&sr, start, nmatch == 0 || minimal, &log);
		if (sr.error != 0)
			return sr.error;
		if (end != RE_NONE)
			break;
		if (start == t->n || (g->root->flags & RN_ANCHORED))
			return REG_NOMATCH;
		if (sr.nplaces > KEEPPLACES)
			forget(&sr, mark);
	}
	if (nmatch > 1) {
		forget(&sr, mark);
		sr.end = end;
		(void)run(&sr, start, false, &log);
		if (sr.error == 0)
			sr.error = report(&sr, log, nmatch, pmatch);
		if (sr.error != 0)
			return sr.error;
	}
	if (nmatch != 0) {
		pmatch[0].rm_so = (regoff_t)re_offset(t, start);
		pmatch[0].rm_eo = (regoff_t)re_offset(t, end);
	}
	return 0;
}
