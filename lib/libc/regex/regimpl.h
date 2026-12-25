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
 * The regular expression matcher behind regcomp(3) and regexec(3).
 *
 * regparse.c turns the pattern into a tree, regprog.c the tree into a
 * small program (a nondeterministic automaton) whose layout follows from
 * the tree: the code of a node is one contiguous range that is entered at
 * its first instruction and left by reaching the instruction after its
 * last.
 *
 * regdfa.c finds where a match is, with a deterministic automaton built
 * from the program as the subject needs it.  regpath.c finds what each
 * subexpression matched, by applying the rule of XBD 9.1 to the tree.
 * regbref.c matches expressions with back-references, which no automaton
 * can.
 */

#ifndef _REGIMPL_H_
#define	_REGIMPL_H_

#include <sys/types.h>
#include <limits.h>
#include <regex.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>
#include <wctype.h>

#ifndef __dso_hidden
#define	__dso_hidden
#endif

#ifndef RE_DUP_MAX
#define	RE_DUP_MAX	255
#endif

#define	RE_NONE		((size_t)-1)	/* no position */
#define	RE_UNKNOWN	((size_t)-2)	/* more of the subject is needed */
#define	RE_BADCHAR	((uint32_t)-1)	/* a byte that is no character */
#define	RE_VARIES	((uint32_t)-1)	/* no fixed width */
#define	RE_INFINITE	(-1)		/* no upper bound */
#define	RE_MAXPROG	(1U << 22)	/* instructions */

/* Memory that lives as long as its owner. */
struct re_chunk {
	struct re_chunk	*next;
	size_t		 size, used;
};
struct re_arena {
	struct re_chunk	*chunk;
};
struct re_mark {
	struct re_chunk	*chunk;
	size_t		 used;
};

/* A set of characters: a bracket expression, '.', or one character. */
struct re_range {
	uint32_t	 lo, hi;
};
struct re_set {
	struct re_range	*ranges;	/* sorted, disjoint */
	wctype_t	*types;
	uint32_t	 nranges, ntypes;
	bool		 negated;
	bool		 icase;
	bool		 nonewline;	/* never '\n' */
	bool		 all;		/* even RE_BADCHAR */
};

enum re_type {
	RE_EMPTY, RE_SET, RE_ASSERT, RE_BACKREF,
	RE_GROUP, RE_CAT, RE_ALT, RE_REP
};

enum re_assert {
	RE_BOL, RE_EOL, RE_BOS, RE_EOS, RE_BOW, RE_EOW, RE_WB, RE_NWB,
	RE_NOWORDL,	/* no word character on the left, */
	RE_NOWORDR	/* on the right */
};

/* What a node contains. */
#define	RN_MINIMAL	0x01		/* a shortest repetition */
#define	RN_NULLABLE	0x02		/* matches "", if asserts hold */
#define	RN_ASSERTS	0x04
#define	RN_ANCHORED	0x08		/* only at the subject's start */

struct re_node {
	struct re_node	*sub;		/* first operand */
	struct re_node	*next;		/* next operand of the same parent */
	uint32_t	 size;		/* instructions */
	uint32_t	 width;		/* characters, or RE_VARIES */
	uint32_t	 arg;		/* set, assertion or group number */
	uint32_t	 mingroup;	/* lowest group inside, or UINT32_MAX */
	uint32_t	 ngroups;	/* groups inside, with adjacent numbers */
	uint16_t	 refs;		/* groups that \1 to \9 inside name */
	uint16_t	 groups;	/* which of groups 1 to 9 are inside */
	int16_t		 min, max;	/* RE_REP */
	uint8_t		 type;
	uint8_t		 flags;
	bool		 minimal;	/* RE_REP: as few as possible */
};

enum re_op { RI_SET, RI_ASSERT, RI_JMP, RI_SPLIT };

struct re_inst {
	uint32_t	 op;
	uint32_t	 x;		/* set, assertion, or target */
};

/* How the subject's bytes become characters. */
enum re_mode { RE_BYTES, RE_UTF8, RE_MULTIBYTE };

/* What is known of the characters around a position. */
#define	RC_WORD		0x01		/* before: a word character */
#define	RC_BOL		0x02		/* a line starts here */
#define	RC_BOS		0x04		/* the subject starts here */
#define	RC_NWORD	0x08		/* after: a word character */
#define	RC_EOL		0x10		/* a line ends here */
#define	RC_EOS		0x20		/* the subject ends here */

struct re_cache;

struct re_guts {
	struct re_arena	 mem;		/* tree, sets, program */
	struct re_node	*root;
	struct re_inst	*prog;
	uint32_t	*from, *jump;	/* jumps to pc: jump[from[pc]...] */
	struct re_set	*sets;
	char		*must;		/* bytes that every match contains */
	size_t		 mustlen;
	size_t		 nsub;
	uint32_t	 nprog;
	uint32_t	 nsets;
	uint16_t	 refs;		/* groups with back-references */
	uint8_t		 mode;
	uint8_t		 context;	/* the RC_* that assertions ask for */
	bool		 literal;	/* the RE is just its must */
	bool		 oneline;	/* no match contains a newline */
	bool		 nosub;
	int		 cflags;
	struct re_cache	*cache;		/* see regexec.c */
};

/*
 * A subject, or the part of it that matters, as character classes: two
 * characters are of the same class if no set and no assertion of the RE
 * tells them apart.
 */
struct re_text {
	uint32_t	*cls;		/* n classes */
	size_t		*off;		/* n + 1 offsets; NULL: 1 byte each */
	uint32_t	*chars;		/* n characters, if refs and REG_ICASE */
	size_t		 base;		/* offset of the first */
	size_t		 n;
	uint8_t		 before;	/* RC_* at the first, */
	uint8_t		 after;		/* and at the last position */
};

#define	RE_CLASS_EOS	0		/* the end of the subject */
#define	RE_CLASS_NOTEOL	1		/* ... under REG_NOTEOL */
#define	RE_CLASS_FIRST	2
#define	RE_WCACHE	256		/* a power of two */

/*
 * From which instructions, at each position of a part of a text, can the
 * end of a part of the program be reached?  See regpath.c.
 */
struct re_layers {
	uint32_t	*pcs;
	size_t		*end;		/* of each layer in pcs */
	size_t		 npcs, apcs, n, a;
};
struct re_table {
	const struct re_text *t;
	uint32_t	 lo, hi;	/* the instructions; hi is the end */
	size_t		 s, e;		/* the positions */
	bool		 anywhere;	/* the end counts at any position */
	bool		 open;		/* the text goes on after e */
	size_t		 block;		/* positions in memory at a time */
	size_t		 cur, top;	/* the block in now; its last one */
	struct re_layers check, now;
	size_t		 at;		/* the position that in is about */
	uint32_t	*in, gen;
};

/*
 * What matching learns: classes and automaton states.  One regexec(3)
 * uses it at a time.
 */
struct re_cache {
	const struct re_guts *g;
	/* classes */
	uint32_t	 byte[256];	/* of single-byte characters */
	uint32_t	 bad;		/* of RE_BADCHAR */
	struct {
		uint32_t wc, cls;
	}		 wide[RE_WCACHE];
	uint32_t	*sig;		/* the sets each class is in */
	uint8_t		*ctx;		/* RC_NWORD, RC_EOL of each class */
	uint32_t	 nsig, asig, sigwords;
	/* automaton */
	uint32_t	*trans;		/* state * stride + class */
	struct re_state	*states;
	uint32_t	*hash;
	uint32_t	*pool;		/* the states' lists */
	uint32_t	 stride, nstates, astates, atrans, nhash;
	uint32_t	 npool, apool;
	uint32_t	 start[2][8];	/* by RC_WORD | RC_BOL | RC_BOS */
	/* scratch */
	uint32_t	*list, *list2, *list3, *stack;
	uint32_t	*seen;
	uint32_t	 gen;
	struct re_table	 table[2];	/* regpath.c */
	struct re_arena	 tmp;
};

/* regparse.c */
int	__regex_parse(struct re_guts *, const char *, size_t, int)
	    __dso_hidden;
bool	__regex_isword(uint32_t) __dso_hidden;

/* regprog.c */
int	__regex_assemble(struct re_guts *) __dso_hidden;
uint32_t __regex_copy(const struct re_node *, uint32_t, int) __dso_hidden;
bool	__regex_inset(const struct re_set *, uint32_t) __dso_hidden;
void	*__regex_alloc(struct re_arena *, size_t, size_t) __dso_hidden;
void	__regex_free(struct re_arena *) __dso_hidden;
struct re_mark __regex_mark(struct re_arena *) __dso_hidden;
void	__regex_release(struct re_arena *, struct re_mark) __dso_hidden;

/* regdfa.c */
struct re_cache *__regex_newcache(const struct re_guts *) __dso_hidden;
void	__regex_freecache(struct re_cache *) __dso_hidden;
int	__regex_class(struct re_cache *, uint32_t, uint32_t *) __dso_hidden;
int	__regex_search(struct re_cache *, const unsigned char *, size_t,
	    int, uint8_t, bool, bool, size_t *, size_t *) __dso_hidden;
int	__regex_start(struct re_cache *, const unsigned char *, size_t, size_t,
	    size_t, int, uint8_t, size_t *) __dso_hidden;
int	__regex_before(struct re_cache *, const unsigned char *, size_t,
	    uint8_t *) __dso_hidden;
int	__regex_decode(struct re_cache *, const unsigned char *, size_t,
	    size_t, size_t, int, uint8_t, struct re_text *) __dso_hidden;

/* regpath.c */
void	__regex_freetable(struct re_table *) __dso_hidden;
int	__regex_first(struct re_cache *, const struct re_text *, size_t *)
	    __dso_hidden;
int	__regex_shortest(struct re_cache *, const struct re_text *, bool,
	    size_t *) __dso_hidden;
int	__regex_submatch(struct re_cache *, const struct re_text *,
	    const struct re_node *, uint32_t, size_t, size_t, size_t,
	    regmatch_t *) __dso_hidden;
int	__regex_ends(struct re_cache *, const struct re_text *, uint32_t,
	    uint32_t, size_t, size_t *, size_t *) __dso_hidden;

/* regbref.c */
int	__regex_backref(struct re_cache *, const struct re_text *,
	    const unsigned char *, size_t, regmatch_t *) __dso_hidden;

/* regcomp.c, for regexec(3) */
struct re_cache *__regex_takecache(struct re_guts *) __dso_hidden;
void	__regex_givecache(struct re_guts *, struct re_cache *) __dso_hidden;

static inline bool
re_member(const struct re_cache *c, uint32_t cls, uint32_t set)
{

	return (c->sig[(size_t)cls * c->sigwords + (set >> 5)] >>
	    (set & 31)) & 1;
}

/* Forget which instructions have been seen. */
static inline void
re_newgen(struct re_cache *c)
{
	uint32_t i;

	if (++c->gen == 0) {
		for (i = 0; i <= c->g->nprog; i++)
			c->seen[i] = 0;
		c->gen = 1;
	}
}

/* Does an assertion hold, given everything known of its position? */
static inline bool
re_holds(uint32_t assertion, uint8_t ctx)
{
	const bool before = (ctx & RC_WORD) != 0;
	const bool after = (ctx & RC_NWORD) != 0;

	switch (assertion) {
	case RE_BOL:	return (ctx & RC_BOL) != 0;
	case RE_EOL:	return (ctx & RC_EOL) != 0;
	case RE_BOS:	return (ctx & RC_BOS) != 0;
	case RE_EOS:	return (ctx & RC_EOS) != 0;
	case RE_BOW:	return !before && after;
	case RE_EOW:	return before && !after;
	case RE_WB:	return before != after;
	case RE_NOWORDL: return !before;
	case RE_NOWORDR: return !after;
	default:	return before == after;
	}
}

/* The context a character leaves for the position after it. */
static inline uint8_t
re_passed(uint8_t ctx)
{

	return (uint8_t)(((ctx & RC_NWORD) ? RC_WORD : 0) |
	    ((ctx & RC_EOL) ? RC_BOL : 0));
}

/* The byte offset of position i of a text. */
static inline size_t
re_offset(const struct re_text *t, size_t i)
{

	return t->off != NULL ? t->off[i] : t->base + i;
}

/* All that is known at position i of a text. */
static inline uint8_t
re_context(const struct re_cache *c, const struct re_text *t, size_t i)
{

	return (uint8_t)((i == 0 ? t->before : re_passed(c->ctx[t->cls[i - 1]]))
	    | (i == t->n ? t->after : c->ctx[t->cls[i]]));
}

#endif /* _REGIMPL_H_ */
