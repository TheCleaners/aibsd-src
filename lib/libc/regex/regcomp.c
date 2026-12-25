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
 * regcomp(3) and regfree(3).
 */

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "namespace.h"
#include <langinfo.h>
#include <stdlib.h>
#include <string.h>

#include "regimpl.h"

#if HAVE_NBTOOL_CONFIG_H || !defined(_LIBC)
/* Tools have one thread. */
static void *
exchange(struct re_cache **p, struct re_cache *new)
{
	struct re_cache *old = *p;

	*p = new;
	return old;
}
#else
#include <sys/atomic.h>
static void *
exchange(struct re_cache **p, struct re_cache *new)
{
	struct re_cache *old;

	membar_release();
	old = atomic_swap_ptr(p, new);
	membar_acquire();
	return old;
}

#ifdef __weak_alias
__weak_alias(regcomp,_regcomp)
__weak_alias(regfree,_regfree)
#endif
#endif

/* Sixteen bits that a regex_t is unlikely to have by accident. */
#define	MAGIC		((('r' ^ 0200) << 8) | 'e')

/*
 * What one regexec(3) learns helps the next, but only one thread can use
 * it at a time: others start afresh, and the last to finish leaves its
 * own.
 */
struct re_cache *
__regex_takecache(struct re_guts *g)
{
	struct re_cache *c;

	c = exchange(&g->cache, NULL);
	return c != NULL ? c : __regex_newcache(g);
}

void
__regex_givecache(struct re_guts *g, struct re_cache *c)
{

	__regex_freecache(exchange(&g->cache, c));
}

static void
freeguts(struct re_guts *g)
{

	__regex_freecache(g->cache);
	__regex_free(&g->mem);
	free(g->sets);
	free(g);
}

static uint8_t
localemode(void)
{
	const char *cs;

	if (MB_CUR_MAX == 1)
		return RE_BYTES;
	cs = nl_langinfo(CODESET);
	return cs != NULL && strcmp(cs, "UTF-8") == 0 ? RE_UTF8 : RE_MULTIBYTE;
}

int
regcomp(regex_t * __restrict preg, const char * __restrict pattern, int cflags)
{
	struct re_guts *g;
	size_t len;
	int error;

	if ((cflags & REG_EXTENDED) && (cflags & REG_NOSPEC))
		return REG_INVARG;
	if (cflags & REG_PEND) {
		if (preg->re_endp < pattern)
			return REG_INVARG;
		len = (size_t)(preg->re_endp - pattern);
	} else
		len = strlen(pattern);

	if ((g = calloc(1, sizeof(*g))) == NULL)
		return REG_ESPACE;
	g->mode = localemode();
	g->cflags = cflags;
	g->nosub = (cflags & REG_NOSUB) != 0;
	if ((error = __regex_parse(g, pattern, len, cflags)) != 0 ||
	    (error = __regex_assemble(g)) != 0) {
		freeguts(g);
		return error;
	}
	preg->re_magic = MAGIC;
	preg->re_nsub = g->nsub;
	preg->re_g = g;
	return 0;
}

void
regfree(regex_t *preg)
{

	if (preg->re_magic != MAGIC || preg->re_g == NULL)
		return;
	freeguts(preg->re_g);
	preg->re_g = NULL;
	preg->re_magic = 0;
}
