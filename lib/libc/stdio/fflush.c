/*	$NetBSD: fflush.c,v 1.26 2025/12/18 17:11:03 christos Exp $	*/

/*-
 * Copyright (c) 1990, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Chris Torek.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
#if 0
static char sccsid[] = "@(#)fflush.c	8.1 (Berkeley) 6/4/93";
#else
__RCSID("$NetBSD: fflush.c,v 1.26 2025/12/18 17:11:03 christos Exp $");
#endif
#endif /* LIBC_SCCS and not lint */

#include <sys/param.h>
#include <sys/stat.h>

#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#include "reentrant.h"
#include "local.h"
#include "glue.h"

static int	fflush1(FILE *);

static int
sflush_locked(FILE *fp)
{
	int r;

	/*
	 * Don't wait for a thread that reads: it may do so for ever, and
	 * where the stream is is up to that thread.
	 */
	if (fp->_flags & __SWR)
		FLOCKFILE(fp);
	else if (__ftrylockfile_internal(fp) != 0)
		return 0;
	r = fp->_flags != 0 ? fflush1(fp) : 0;
	FUNLOCKFILE(fp);
	return r;
}

/* Flush a single file, or (if fp is NULL) all files.  */
static int
fflush1(FILE *fp)
{

	if (fp == NULL)
		return _fwalk(sflush_locked);

	if (fp->_flags == 0) {
		errno = EBADF;
		return EOF;
	}
	if (__sreadsync(fp) != 0)
		return EOF;
	return __sflush(fp);
}

/*
 * How many bytes the wide characters stand for that ungetwc() pushed
 * back.
 */
off_t
__swunread(FILE *fp)
{
	const struct wchar_io_data *wcio = WCIO_GET(fp);
	char buf[MB_LEN_MAX];
	off_t n = 0;

	for (size_t i = 0; i < wcio->wcio_ungetwc_inbuf; i++) {
		mbstate_t mbs = { 0 };
		const size_t len = wcrtomb(buf, wcio->wcio_ungetwc_buf[i],
		    &mbs);

		if (len != (size_t)-1)
			n += (off_t)len;
	}
	return n;
}

/*
 * If the stream has read ahead, set the offset of the file to where the
 * stream is, and forget what was read and what was pushed back.  Others
 * who have the file open, like the next command in a shell script, go on
 * from there (POSIX.1-2024, XSH 2.5.1, exit, fclose, fflush).
 *
 * This is for files that give the same data again.  lseek(2) succeeds on
 * terminals and tapes too, but there the data would be lost.
 *
 * A child has a copy of every stream of its parent.  The ones it doesn't
 * use are not its to move: the parent has the data and reads on.
 */
int
__sreadsync(FILE *fp)
{
	struct stat st;
	off_t n;

	if ((fp->_flags & __SRD) == 0 || fp->_seek != __sseek ||
	    fp->_bf._base == NULL)
		return 0;

	n = __swunread(fp) + fp->_r;
	if (HASUB(fp))
		n += fp->_ur;
	if (n == 0 || fp->_p == _EXT(fp)->_forkp)
		return 0;

	if ((fp->_flags & __SOPT) == 0) {	/* not known to be regular */
		if (fstat(__sfileno(fp), &st) == -1)
			goto bad;
		if (!S_ISREG(st.st_mode) && !S_ISBLK(st.st_mode))
			return 0;
	}
	if ((fp->_flags & __SOFF) != 0) {
		/* What was pushed back at the start has no place. */
		if ((*fp->_seek)(fp->_cookie, MAX(fp->_offset - n, 0),
		    SEEK_SET) == -1)
			goto bad;
	} else if ((*fp->_seek)(fp->_cookie, -n, SEEK_CUR) == -1) {
		if (errno != EINVAL ||
		    (*fp->_seek)(fp->_cookie, 0, SEEK_SET) == -1)
			goto bad;
	}

	if (HASUB(fp))
		FREEUB(fp);
	WCIO_FREEUB(fp);
	fp->_p = fp->_bf._base;
	fp->_r = 0;
	return 0;
bad:
	fp->_flags |= __SERR;
	return EOF;
}

/*
 * In the child of fork(): remember where the streams are that have read
 * ahead, to see later which of them the child has used.  May run in a
 * signal handler, by way of _Fork().
 */
void
__sforkchild(void)
{
	struct glue *g;
	FILE *fp;
	int n;

	for (g = &__sglue; g != NULL;
	    g = __atomic_load_n(&g->next, __ATOMIC_ACQUIRE))
		for (fp = g->iobs, n = g->niobs; --n >= 0; fp++)
			if ((fp->_flags & __SRD) != 0 && fp->_r > 0)
				_EXT(fp)->_forkp = fp->_p;
}

int
__sflush(FILE *fp)
{
	unsigned char *p;
	size_t n;
	ssize_t t;

	_DIAGASSERT(fp != NULL);

	t = fp->_flags;
	if ((t & __SWR) == 0)
		return 0;

	if ((p = fp->_bf._base) == NULL)
		return 0;

	ptrdiff_t tp = fp->_p - p;
	_DIAGASSERT(__type_fit(ssize_t, tp));
	n = (ssize_t)tp;	/* write this much */

	/*
	 * Set these immediately to avoid problems with longjmp and to allow
	 * exchange buffering (via setvbuf) in user write function.
	 */
	fp->_p = p;
	fp->_w = t & (__SLBF|__SNBF) ? 0 : fp->_bf._size;

	for (; n > 0; n -= t, p += t) {
		t = (*fp->_write)(fp->_cookie, (char *)p, n);
		if (t <= 0) {
			fp->_flags |= __SERR;
			return EOF;
		}
	}
	if (fp->_flush)
		return (*fp->_flush)(fp->_cookie);
	return 0;
}

int
fflush_unlocked(FILE *fp)
{

	return fflush1(fp);
}

int
fflush(FILE *fp)
{
	int r;

	if (fp == NULL)
		return fflush1(fp);
	FLOCKFILE(fp);
	r = fflush1(fp);
	FUNLOCKFILE(fp);
	return r;
}
