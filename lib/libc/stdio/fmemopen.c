/* $NetBSD: fmemopen.c,v 1.8 2012/03/29 14:27:33 christos Exp $ */

/*-
 * Copyright (c)2007, 2010 Takehiko NOZAKI,
 * All rights reserved.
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
 *
 */

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
__RCSID("$NetBSD: fmemopen.c,v 1.8 2012/03/29 14:27:33 christos Exp $");
#endif /* LIBC_SCCS and not lint */

#include <sys/param.h>

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "reentrant.h"
#include "local.h"

/*
 * POSIX fmemopen(): a current position and an end position.  In
 * mode r the end is max_size and never moves; otherwise it starts at 0
 * (w), or at the first null byte (a), and a write that moves it puts a
 * null byte at the new end when that fits.  Reads stop at the end;
 * null bytes mean nothing to them.
 */
struct fmemopen_cookie {
	char *buf;
	size_t size;		/* max_size */
	size_t pos;		/* current position */
	size_t end;		/* end of the contents */
	bool append;		/* mode a: every write goes to the end */
	bool fixedend;		/* mode r: the end is max_size */
};

static ssize_t
fmemopen_read(void *cookie, void *buf, size_t nbytes)
{
	struct fmemopen_cookie *p = cookie;
	size_t n;

	_DIAGASSERT(cookie != NULL);
	_DIAGASSERT(buf != NULL && nbytes > 0);

	if (p->pos >= p->end)
		return 0;
	n = MIN(nbytes, p->end - p->pos);
	if (n > SSIZE_MAX)
		n = SSIZE_MAX;
	memcpy(buf, p->buf + p->pos, n);
	p->pos += n;
	return (ssize_t)n;
}

static ssize_t
fmemopen_write(void *cookie, const void *buf, size_t nbytes)
{
	struct fmemopen_cookie *p = cookie;
	size_t n;

	_DIAGASSERT(cookie != NULL);
	_DIAGASSERT(buf != NULL && nbytes > 0);

	if (p->append)
		p->pos = p->end;
	if (p->pos >= p->size) {
		errno = ENOSPC;
		return -1;
	}
	n = MIN(nbytes, p->size - p->pos);
	if (n > SSIZE_MAX)
		n = SSIZE_MAX;
	memcpy(p->buf + p->pos, buf, n);
	p->pos += n;
	if (!p->fixedend && p->pos > p->end) {
		p->end = p->pos;
		if (p->end < p->size)
			p->buf[p->end] = '\0';
	}
	return (ssize_t)n;
}

static off_t
fmemopen_seek(void *cookie, off_t offset, int whence)
{
	struct fmemopen_cookie *p = cookie;
	off_t base;

	_DIAGASSERT(cookie != NULL);

	switch (whence) {
	case SEEK_SET:
		base = 0;
		break;
	case SEEK_CUR:
		base = (off_t)p->pos;
		break;
	case SEEK_END:
		base = (off_t)p->end;
		break;
	default:
		errno = EINVAL;
		return (off_t)-1;
	}
	if (__builtin_add_overflow(base, offset, &offset) ||
	    offset < 0 || (uintmax_t)offset > p->size) {
		errno = EINVAL;
		return (off_t)-1;
	}
	p->pos = (size_t)offset;
	return offset;
}

static int
fmemopen_close0(void *cookie)
{
	_DIAGASSERT(cookie != NULL);

	free(cookie);

	return 0;
}

static int
fmemopen_close1(void *cookie)
{
	struct fmemopen_cookie *p;

	_DIAGASSERT(cookie != NULL);

	p = (struct fmemopen_cookie *)cookie;
	free(p->buf);
	free(p);

	return 0;
}


FILE *
fmemopen(void * __restrict buf, size_t size, const char * __restrict mode)
{
	int flags, oflags;
	FILE *fp;
	struct fmemopen_cookie *cookie;

	if (size < (size_t)1)
		goto invalid;

	flags = __sflags(mode, &oflags);
	if (flags == 0)
		return NULL;

	if ((oflags & O_RDWR) == 0 && buf == NULL)
		goto invalid;

	fp = __sfp();
	if (fp == NULL)
		return NULL;
	fp->_file = -1;

	cookie = malloc(sizeof(*cookie));
	if (cookie == NULL)
		goto release;

	cookie->size = size;
	cookie->append = (oflags & O_APPEND) != 0;
	cookie->fixedend = mode[0] == 'r';
	if (buf == NULL) {
		/* "r+" reads the whole buffer: zeroed, not left over. */
		cookie->buf = calloc(1, size);
		if (cookie->buf == NULL) {
			free(cookie);
			goto release;
		}
		cookie->buf[0] = '\0';
		cookie->end = cookie->fixedend ? size : 0;
		fp->_close = fmemopen_close1;
	} else {
		cookie->buf = buf;
		if (oflags & O_TRUNC)
			cookie->buf[0] = '\0';
		if (cookie->fixedend)
			cookie->end = size;
		else if (oflags & O_TRUNC)
			cookie->end = 0;
		else {
			/* Mode a: the first null byte, or max_size. */
			char *nul = memchr(cookie->buf, '\0', size);

			cookie->end = nul != NULL ? (size_t)(nul - cookie->buf) :
			    size;
		}
		fp->_close = fmemopen_close0;
	}
	cookie->pos = cookie->append ? cookie->end : 0;

	fp->_flags  = flags;
	fp->_write  = (flags & __SRD) ? NULL : fmemopen_write;
	fp->_read   = (flags & __SWR) ? NULL : fmemopen_read;
	fp->_seek   = fmemopen_seek;
	fp->_cookie = (void *)cookie;

	return fp;

invalid:
	errno = EINVAL;
	return NULL;

release:
	fp->_flags = 0;
	return NULL;
}
