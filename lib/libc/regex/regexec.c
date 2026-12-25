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
 * regexec(3).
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

#if defined(_LIBC) && !HAVE_NBTOOL_CONFIG_H && defined(__weak_alias)
__weak_alias(regexec,_regexec)
#endif

#define	MAGIC		((('r' ^ 0200) << 8) | 'e')

#define	WINDOW		64	/* first try for shortest matches */

static void
setmatch(regmatch_t *m, size_t so, size_t eo)
{

	m->rm_so = (regoff_t)so;
	m->rm_eo = (regoff_t)eo;
}

/*
 * Match the len bytes at s, with what is known of the character before
 * them.  Offsets in pmatch are from s.
 */
static int
match(struct re_cache *c, const unsigned char *s, size_t len, size_t nmatch,
    regmatch_t *pmatch, int eflags, uint8_t before)
{
	const struct re_guts *g = c->g;
	const struct re_node *root = g->root;
	const bool minimal = (root->flags & RN_MINIMAL) != 0;
	const bool groups = nmatch > 1 && g->nsub != 0;
	struct re_text t;
	size_t low, start, end, first, last, w;
	uint8_t ctx = before;
	int error;

	error = __regex_search(c, s, len, eflags, before, minimal,
	    nmatch == 0 || g->refs != 0, &low, &end);
	/* With back-references, that was only what may match. */
	if (error != 0 || (nmatch == 0 && g->refs == 0))
		return error;
	if (g->mode == RE_MULTIBYTE)
		low = 0;	/* no way back to a character's start */
	if (low != 0 && (error = __regex_before(c, s, low, &ctx)) != 0)
		return error;
	if (g->refs != 0) {
		error = __regex_decode(c, s, len, low, len, eflags, ctx, &t);
		return error != 0 ? error :
		    __regex_backref(c, &t, s, nmatch, pmatch);
	}

	/* Where does it start? */
	start = RE_UNKNOWN;
	if (root->flags & RN_ANCHORED)
		start = 0;
	else if (g->mode == RE_BYTES && root->width != RE_VARIES)
		start = end - root->width;
	else if (g->mode != RE_MULTIBYTE && (error = __regex_start(c, s, len,
	    low, end, eflags, ctx, &start)) != 0)
		return error;
	if (start == RE_UNKNOWN) {
		error = __regex_decode(c, s, len, low, end, eflags, ctx, &t);
		if (error == 0)
			error = __regex_first(c, &t, &first);
		if (error != 0)
			return error;
		start = re_offset(&t, first);
		if (!minimal) {
			setmatch(&pmatch[0], start, end);
			return groups ? __regex_submatch(c, &t, root, 0, first,
			    t.n, nmatch, pmatch) : 0;
		}
		if (first != 0)
			ctx = re_passed(c->ctx[t.cls[first - 1]]);
		low = start;
	}
	if (start == 0)
		ctx = before;
	else if (start != low &&
	    (error = __regex_before(c, s, start, &ctx)) != 0)
		return error;

	/* With shortest repetitions the end was only where one could be. */
	for (w = WINDOW; minimal; w *= 4) {
		end = len - start < w ? len : start + w;
		error = __regex_decode(c, s, len, start, end, eflags, ctx, &t);
		if (error == 0)
			error = __regex_shortest(c, &t,
			    re_offset(&t, t.n) == len, &last);
		if (error != 0)
			return error;
		if (last == RE_UNKNOWN)
			continue;
		end = re_offset(&t, last);
		setmatch(&pmatch[0], start, end);
		return groups ? __regex_submatch(c, &t, root, 0, 0, last,
		    nmatch, pmatch) : 0;
	}

	setmatch(&pmatch[0], start, end);
	if (!groups)
		return 0;
	error = __regex_decode(c, s, len, start, end, eflags, ctx, &t);
	return error != 0 ? error : __regex_submatch(c, &t, root, 0, 0, t.n,
	    nmatch, pmatch);
}

/*
 * The same for an RE that has a must, found at must for the first time,
 * and that cannot match a newline: only the lines with the must can have a
 * match.  A line goes to match() with its newline, so that it does not
 * look like the end of the subject.
 */
static int
matchlines(struct re_cache *c, const unsigned char *s, size_t len,
    const unsigned char *must, size_t nmatch, regmatch_t *pmatch, int eflags,
    uint8_t before)
{
	const struct re_guts *g = c->g;
	const unsigned char *const end = s + len;
	const unsigned char *line = s, *next, *p;
	const uint8_t bol = (g->cflags & REG_NEWLINE) != 0 ? RC_BOL : 0;
	size_t i;
	int error;

	do {
		for (p = must; p != line && p[-1] != '\n'; p--)
			continue;
		line = p;
		next = memchr(must, '\n', (size_t)(end - must));
		next = next == NULL ? end : next + 1;
		error = match(c, line, (size_t)(next - line), nmatch, pmatch,
		    eflags, line == s ? before : bol);
		if (error == 0 && line != s)
			for (i = 0; i < nmatch; i++)
				if (pmatch[i].rm_so != -1) {
					pmatch[i].rm_so += line - s;
					pmatch[i].rm_eo += line - s;
				}
		if (error != REG_NOMATCH)
			return error;
		line = next;
		must = memmem(line, (size_t)(end - line), g->must, g->mustlen);
	} while (must != NULL);
	return REG_NOMATCH;
}

int
regexec(const regex_t * __restrict preg, const char * __restrict string,
    size_t nmatch, regmatch_t pmatch[__restrict], int eflags)
{
	const unsigned char *s = (const unsigned char *)string;
	const char *p = NULL;
	struct re_guts *g = preg->re_g;
	struct re_cache *c;
	size_t start = 0, len, i;
	uint8_t before = RC_BOS, ctx;
	int error;

	if (preg->re_magic != MAGIC || g == NULL)
		return REG_BADPAT;
	if (eflags & REG_STARTEND) {
		if (pmatch == NULL || pmatch[0].rm_so < 0 ||
		    pmatch[0].rm_eo < pmatch[0].rm_so)
			return REG_INVARG;
		start = (size_t)pmatch[0].rm_so;
		len = (size_t)pmatch[0].rm_eo - start;
	} else
		len = strlen(string);
	if (pmatch == NULL || g->nosub)
		nmatch = 0;

	/* Most subjects that don't match are found out here. */
	if (g->mustlen != 0 && (len < g->mustlen ||
	    (p = memmem(string + start, len, g->must, g->mustlen)) == NULL))
		return REG_NOMATCH;
	if (g->literal) {
		if (nmatch != 0) {
			pmatch[0].rm_so = (regoff_t)(p - string);
			pmatch[0].rm_eo = pmatch[0].rm_so +
			    (regoff_t)g->mustlen;
		}
		for (i = 1; i < nmatch; i++)
			pmatch[i].rm_so = pmatch[i].rm_eo = -1;
		return 0;
	}

	if ((c = __regex_takecache(g)) == NULL)
		return REG_ESPACE;
	error = 0;
	if (!(eflags & REG_NOTBOL))
		before |= RC_BOL;
	else if (start != 0 && (g->context & (RC_WORD | RC_BOL))) {
		/* The character before says where in a line or word this is. */
		error = __regex_before(c, s, start, &ctx);
		before |= ctx;
	}
	if (error == 0) {
		for (i = 1; i < nmatch; i++)
			pmatch[i].rm_so = pmatch[i].rm_eo = -1;
		error = p != NULL && g->oneline ?
		    matchlines(c, s + start, len, (const unsigned char *)p,
		    nmatch, pmatch, eflags, before) :
		    match(c, s + start, len, nmatch, pmatch, eflags, before);
	}
	__regex_release(&c->tmp, (struct re_mark){ NULL, 0 });
	__regex_givecache(g, c);
	if (error == 0 && start != 0)
		for (i = 0; i < nmatch; i++)
			if (pmatch[i].rm_so != -1) {
				pmatch[i].rm_so += (regoff_t)start;
				pmatch[i].rm_eo += (regoff_t)start;
			}
	return error;
}
