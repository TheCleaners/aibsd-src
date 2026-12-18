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

/* POSIX getlocalename_l: the name of a locale object's category. */

#include <sys/cdefs.h>

#include "namespace.h"

#include <locale.h>
#include <string.h>

#include "setlocale_local.h"

/*
 * The LC_ALL name in setlocale()'s form: the common name if every
 * category has the same one, else all of them, from LC_COLLATE on,
 * separated by slashes.
 */
void
_locale_composite(const struct _locale *loc, char *buf, size_t len)
{
	int i;

	for (i = 2; i < _LC_LAST; i++)
		if (strcmp(loc->part_name[i], loc->part_name[1]) != 0)
			break;
	(void)strlcpy(buf, loc->part_name[1], len);
	if (i == _LC_LAST)
		return;
	for (i = 2; i < _LC_LAST; i++) {
		(void)strlcat(buf, "/", len);
		(void)strlcat(buf, loc->part_name[i], len);
	}
}

/*
 * The global locale may change under another thread's setlocale():
 * its names are copied to a buffer of the calling thread's own.
 */
static __thread char global_name[sizeof(((struct _locale *)0)->query)]
    __attribute__((__tls_model__("initial-exec")));

const char *
getlocalename_l(int category, locale_t loc)
{

	if (category < 0 || category >= _LC_LAST)
		return NULL;
	if (loc == LC_GLOBAL_LOCALE) {
		if (category == LC_ALL)
			_locale_composite(loc, global_name, sizeof(global_name));
		else
			(void)strlcpy(global_name, loc->part_name[category],
			    sizeof(global_name));
		return global_name;
	}
	if (category == LC_ALL)
		return loc->query;	/* kept by newlocale() */
	return loc->part_name[category];
}
