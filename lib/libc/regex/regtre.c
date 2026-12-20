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
 * regcomp(3) and friends on TRE: the flags and error codes of <regex.h>
 * translated to TRE's, REG_PEND and REG_STARTEND done here.  TRE is
 * built with its own regex_t (tre/config.h); its compiled form is kept,
 * with the literal prefilter, in re_g.
 */

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#include <sys/cdefs.h>

#include "namespace.h"
#include <sys/types.h>
#include <langinfo.h>
#include <limits.h>
#include <regex.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#ifdef __weak_alias
__weak_alias(regcomp,_regcomp)
__weak_alias(regexec,_regexec)
__weak_alias(regfree,_regfree)
#endif

#include "tre/tre-names.h"

/* TRE's regex_t and regmatch_t (tre.h without TRE_USE_SYSTEM_REGEX_H). */
struct tre_regex {
	size_t re_nsub;
	void *value;
};
struct tre_regmatch {
	int rm_so;
	int rm_eo;
};
int	tre_regncomp(struct tre_regex *, const char *, size_t, int);
int	tre_regnexec(const struct tre_regex *, const char *, size_t, size_t,
	    struct tre_regmatch *, int);
void	tre_regfree(struct tre_regex *);

/* TRE's flags (tre.h). */
#define	TRE_EXTENDED	0x01
#define	TRE_ICASE	0x02
#define	TRE_NEWLINE	0x04
#define	TRE_NOSUB	0x08
#define	TRE_LITERAL	0x10
#define	TRE_UNGREEDY	0x40
#define	TRE_NOTBOL	0x01
#define	TRE_NOTEOL	0x02
#define	TRE_BACKTRACKING_MATCHER	0x08

/* TRE's errors follow POSIX's order, then add REG_BADMAX. */
#define	TRE_BADMAX	14

/* re_magic also records REG_NOSUB, under which pmatch is left alone. */
#define	MAGIC		((('t' ^ 0200) << 8) | 'r')
#define	MAGIC_NOSUB	((('T' ^ 0200) << 8) | 'R')

#define	PMATCH_STACK	16

/*
 * What re_g points to: TRE's compiled RE and a literal that every match
 * contains.  A subject without the literal cannot match, and memmem(3)
 * says so much faster than the automaton does; most lines grep(1) and
 * sed(1) look at are rejected that way.
 */
struct re_guts {
	void	*tre;
	char	*must;
	size_t	 mustlen;
};

/*
 * Is the byte sequence of a character unambiguous inside a string, so
 * that a byte search for a literal can stand for a character search?
 * True for single-byte encodings and UTF-8, not for SJIS and the like.
 */
static bool
bytes_are_characters(void)
{
	const char *cs;

	if (MB_CUR_MAX == 1)
		return true;
	cs = nl_langinfo(CODESET);
	return cs != NULL && strcmp(cs, "UTF-8") == 0;
}

/* Is p, in an ERE (ere) or a BRE, at a repetition operator? */
static bool
at_repetition(const char *p, const char *end, bool ere)
{
	if (p >= end)
		return false;
	if (*p == '*')
		return true;
	if (ere)
		return *p == '+' || *p == '?' || *p == '{';
	return *p == '\\' && p + 1 < end &&
	    (p[1] == '{' || p[1] == '+' || p[1] == '?');
}

/* Skip a bracket expression; p is just past the '['. */
static const char *
skip_bracket(const char *p, const char *end)
{
	if (p < end && *p == '^')
		p++;
	if (p < end && *p == ']')
		p++;
	while (p < end && *p != ']') {
		if (*p == '[' && p + 1 < end &&
		    (p[1] == ':' || p[1] == '.' || p[1] == '=')) {
			char d = p[1];

			for (p += 2; p + 1 < end; p++)
				if (p[0] == d && p[1] == ']')
					break;
			p += 2;
			continue;
		}
		p++;
	}
	return p < end ? p + 1 : end;
}

/* Skip the bounds of an interval; p is just past the '{' or "\\{". */
static const char *
skip_bounds(const char *p, const char *end, bool ere)
{
	for (; p < end; p++) {
		if (ere && *p == '}')
			return p + 1;
		if (!ere && *p == '\\' && p + 1 < end && p[1] == '}')
			return p + 2;
	}
	return end;
}

/*
 * TRE reads "(?" in an ERE as its own inline options; for POSIX a '?'
 * at the start of a subexpression is undefined (XBD 9.4.6), and here it
 * is an error, as regex(3) says.
 */
static bool
ere_has_inline_options(const char *p, const char *end)
{
	while (p < end) {
		if (*p == '[')
			p = skip_bracket(p + 1, end);
		else if (*p == '\\')
			p += 2;
		else if (*p == '(' && p + 1 < end && p[1] == '?')
			return true;
		else
			p++;
	}
	return false;
}

/*
 * The longest run of ordinary characters in the top-level concatenation
 * of the RE, none of them repeated or optional: every match contains it.
 * Nothing when the RE has a top-level alternation.  Conservative: any
 * construct not understood here ends the run.
 */
static void
find_must(struct re_guts *g, const char *pat, size_t len, int cflags)
{
	const char *p = pat, *end = pat + len, *best = NULL;
	char *buf = NULL, *run;
	size_t n = 0, bestn = 0;
	bool ere = (cflags & REG_EXTENDED) != 0;
	int depth = 0;

	if ((cflags & REG_ICASE) || len == 0 || !bytes_are_characters())
		return;
	if (cflags & REG_NOSPEC) {
		best = pat;
		bestn = len;
		goto keep;
	}
	if ((buf = malloc(len)) == NULL)
		return;
	run = buf;
	while (p < end) {
		const char *lit = NULL;
		size_t litn = 0;

		if (*p == '[') {
			p = skip_bracket(p + 1, end);
		} else if (*p == '\\' && p + 1 < end) {
			char e = p[1];

			p += 2;
			if (!ere && e == '(')
				depth++;
			else if (!ere && e == ')')
				depth--;
			else if (e == '|') {
				if (depth == 0)
					goto out;
			} else if (!ere && e == '{')
				p = skip_bounds(p, end, ere);
			else if (strchr(ere ? "^.[$()|*+?{\\" : ".[\\*^$", e)
			    != NULL) {
				lit = p - 1;
				litn = 1;
			}
		} else if (ere && *p == '(') {
			depth++;
			p++;
		} else if (ere && *p == ')' && depth > 0) {
			/* an unmatched ')' is ordinary (XBD 9.4.3): below */
			depth--;
			p++;
		} else if (ere && *p == '|') {
			if (depth == 0)
				goto out;
			p++;
		} else if (ere && *p == '{') {
			p = skip_bounds(p + 1, end, ere);
		} else if (strchr(ere ? ".*+?^$" : ".*^$", *p) != NULL) {
			p++;
		} else {
			/* A whole character: UTF-8 continuation bytes too. */
			lit = p++;
			if ((unsigned char)*lit >= 0xc0)
				while (p < end && ((unsigned char)*p & 0xc0) ==
				    0x80)
					p++;
			litn = (size_t)(p - lit);
		}
		if (lit != NULL && depth == 0 && !at_repetition(p, end, ere)) {
			memcpy(run + n, lit, litn);
			n += litn;
			continue;
		}
		/* Anything else ends the run. */
		if (n > bestn) {
			best = run;
			bestn = n;
		}
		run += n;
		n = 0;
	}
	if (n > bestn) {
		best = run;
		bestn = n;
	}
	if (bestn == 0)
		goto out;
keep:
	if ((g->must = malloc(bestn)) != NULL) {
		memcpy(g->must, best, bestn);
		g->mustlen = bestn;
	}
out:
	free(buf);
}

int
regcomp(regex_t * __restrict preg, const char * __restrict pattern,
    int cflags)
{
	struct tre_regex t;
	struct re_guts *g;
	size_t len;
	int tflags = 0, error;

	if ((cflags & REG_EXTENDED) && (cflags & REG_NOSPEC))
		return REG_INVARG;
	if (cflags & REG_PEND) {
		if (preg->re_endp < pattern)
			return REG_INVARG;
		len = (size_t)(preg->re_endp - pattern);
	} else
		len = strlen(pattern);
	if ((cflags & REG_EXTENDED) &&
	    ere_has_inline_options(pattern, pattern + len))
		return REG_BADRPT;

	if (cflags & REG_EXTENDED)
		tflags |= TRE_EXTENDED;
	if (cflags & REG_ICASE)
		tflags |= TRE_ICASE;
	if (cflags & REG_NEWLINE)
		tflags |= TRE_NEWLINE;
	if (cflags & REG_NOSUB)
		tflags |= TRE_NOSUB;
	if (cflags & REG_NOSPEC)
		tflags |= TRE_LITERAL;
	/* Shortest matches by default apply to EREs only. */
	if ((cflags & (REG_MINIMAL | REG_EXTENDED)) ==
	    (REG_MINIMAL | REG_EXTENDED))
		tflags |= TRE_UNGREEDY;

	if ((g = calloc(1, sizeof(*g))) == NULL)
		return REG_ESPACE;
	error = tre_regncomp(&t, pattern, len, tflags);
	if (error != 0) {
		free(g);
		return error == TRE_BADMAX ? REG_BADBR : error;
	}
	g->tre = t.value;
	find_must(g, pattern, len, cflags);
	preg->re_magic = (cflags & REG_NOSUB) ? MAGIC_NOSUB : MAGIC;
	preg->re_nsub = t.re_nsub;
	preg->re_g = g;
	return 0;
}

int
regexec(const regex_t * __restrict preg, const char * __restrict string,
    size_t nmatch, regmatch_t pmatch[__restrict], int eflags)
{
	struct tre_regmatch stack[PMATCH_STACK], *tm = stack;
	struct tre_regex t;
	regoff_t start = 0;
	size_t len, i;
	int tflags = 0, error;

	if ((preg->re_magic != MAGIC && preg->re_magic != MAGIC_NOSUB) ||
	    preg->re_g == NULL)
		return REG_BADPAT;
	if (eflags & REG_STARTEND) {
		if (pmatch == NULL || pmatch[0].rm_so < 0 ||
		    pmatch[0].rm_eo < pmatch[0].rm_so)
			return REG_INVARG;
		start = pmatch[0].rm_so;
		len = (size_t)(pmatch[0].rm_eo - pmatch[0].rm_so);
	} else
		len = strlen(string);
	/* TRE keeps positions in an int. */
	if (len > INT_MAX)
		return REG_ESPACE;

	if (preg->re_g->must != NULL && (len < preg->re_g->mustlen ||
	    memmem(string + start, len, preg->re_g->must,
	    preg->re_g->mustlen) == NULL))
		return REG_NOMATCH;

	if (eflags & REG_NOTBOL)
		tflags |= TRE_NOTBOL;
	if (eflags & REG_NOTEOL)
		tflags |= TRE_NOTEOL;
	if (eflags & REG_BACKR)
		tflags |= TRE_BACKTRACKING_MATCHER;

	if (pmatch == NULL || preg->re_magic == MAGIC_NOSUB)
		nmatch = 0;
	if (nmatch > PMATCH_STACK) {
		tm = calloc(nmatch, sizeof(*tm));
		if (tm == NULL)
			return REG_ESPACE;
	}

	t.re_nsub = preg->re_nsub;
	t.value = preg->re_g->tre;
	error = tre_regnexec(&t, string + start, len, nmatch, tm, tflags);
	if (error == 0) {
		for (i = 0; i < nmatch; i++) {
			if (tm[i].rm_so < 0) {
				pmatch[i].rm_so = pmatch[i].rm_eo = -1;
				continue;
			}
			pmatch[i].rm_so = start + tm[i].rm_so;
			pmatch[i].rm_eo = start + tm[i].rm_eo;
		}
	}
	if (tm != stack)
		free(tm);
	return error;
}

void
regfree(regex_t *preg)
{
	struct tre_regex t;

	if (preg->re_magic != MAGIC && preg->re_magic != MAGIC_NOSUB)
		return;
	t.re_nsub = preg->re_nsub;
	t.value = preg->re_g->tre;
	tre_regfree(&t);
	free(preg->re_g->must);
	free(preg->re_g);
	preg->re_magic = 0;
	preg->re_g = NULL;
}
