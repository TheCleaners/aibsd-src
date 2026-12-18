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
 * The 'm' assignment-allocation character of the scanf family (POSIX):
 * %mc, %ms and %m[ store into a buffer the conversion allocates and
 * hand it to the caller through a pointer to a pointer.
 */

#ifndef _SCANF_ALLOC_H_
#define _SCANF_ALLOC_H_

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>

struct scanf_alloc {
	char	*base;		/* buffer of the current conversion, or NULL */
	size_t	 cap;		/* its size in bytes */
};

#define	SCANF_ALLOC_INIT	32	/* first size for open-ended fields */

static __inline int
scanf_alloc_start(struct scanf_alloc *a, size_t cap)
{

	if (cap == 0)
		cap = 1;
	if ((a->base = malloc(cap)) == NULL)
		return -1;
	a->cap = cap;
	return 0;
}

/*
 * Make room for need more bytes at *cur, which points into the buffer;
 * *cur follows the buffer when it moves.  Fails with ENOMEM.
 */
static __inline int
scanf_alloc_room(struct scanf_alloc *a, char **cur, size_t need)
{
	size_t used = (size_t)(*cur - a->base), ncap;
	char *nb;

	if (a->cap - used >= need)
		return 0;
	if (need > SIZE_MAX - used) {
		errno = ENOMEM;
		return -1;
	}
	ncap = a->cap <= SIZE_MAX / 2 ? a->cap * 2 : SIZE_MAX;
	if (ncap < used + need)
		ncap = used + need;
	if ((nb = realloc(a->base, ncap)) == NULL)
		return -1;
	*cur = nb + used;
	a->base = nb;
	a->cap = ncap;
	return 0;
}

/* Trim the buffer to used bytes and give it up. */
static __inline char *
scanf_alloc_take(struct scanf_alloc *a, size_t used)
{
	char *b = a->base, *nb;

	if (used != 0 && used < a->cap && (nb = realloc(b, used)) != NULL)
		b = nb;
	a->base = NULL;
	return b;
}

/* Drop the buffer of a conversion that failed. */
static __inline void
scanf_alloc_drop(struct scanf_alloc *a)
{

	free(a->base);
	a->base = NULL;
}

#endif /* _SCANF_ALLOC_H_ */
