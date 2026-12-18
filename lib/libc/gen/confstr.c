/*	$NetBSD: confstr.c,v 1.13 2012/06/25 22:32:43 abs Exp $	*/

/*-
 * Copyright (c) 1993
 *	The Regents of the University of California.  All rights reserved.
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
static char sccsid[] = "@(#)confstr.c	8.1 (Berkeley) 6/4/93";
#else
__RCSID("$NetBSD: confstr.c,v 1.13 2012/06/25 22:32:43 abs Exp $");
#endif
#endif /* LIBC_SCCS and not lint */

#include "namespace.h"
#include <sys/param.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <stdbool.h>
#include <paths.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef __weak_alias
__weak_alias(confstr,_confstr)
#endif

/*
 * Values of the programming-environment strings.  Returns false for a
 * name confstr does not know; *valp is NULL for an environment this port
 * does not offer (valid name, no value).
 */
#if defined(_LP64) || defined(__LP64__)
#define	OFFERED(e)	((e) == 2 || (e) == 3)	/* LP64_OFF64, LPBIG_OFFBIG */
#define	WIDTH_ENVS(v)	"POSIX_V" v "_LP64_OFF64\nPOSIX_V" v "_LPBIG_OFFBIG"
#else
#define	OFFERED(e)	((e) == 1)		/* ILP32_OFFBIG */
#define	WIDTH_ENVS(v)	"POSIX_V" v "_ILP32_OFFBIG"
#endif

static bool
cs_value(int name, const char **valp)
{
	int base, idx;

	if (name >= _CS_POSIX_V7_ILP32_OFF32_CFLAGS && name <= _CS_V7_ENV)
		base = _CS_POSIX_V7_ILP32_OFF32_CFLAGS;
	else if (name >= _CS_POSIX_V8_ILP32_OFF32_CFLAGS && name <= _CS_V8_ENV)
		base = _CS_POSIX_V8_ILP32_OFF32_CFLAGS;
	else
		return false;

	idx = name - base;
	if (idx < 12) {
		/* {ILP32_OFF32, ILP32_OFFBIG, LP64_OFF64, LPBIG_OFFBIG} x
		 * {CFLAGS, LDFLAGS, LIBS}: the default environment needs no
		 * flags. */
		*valp = OFFERED(idx / 3) ? "" : NULL;
		return true;
	}
	switch (idx) {
	case 12:	/* THREADS_CFLAGS */
		*valp = "";
		break;
	case 13:	/* THREADS_LDFLAGS */
		*valp = "-lpthread";
		break;
	case 14:	/* WIDTH_RESTRICTED_ENVS */
		*valp = base == _CS_POSIX_V7_ILP32_OFF32_CFLAGS ?
		    WIDTH_ENVS("7") : WIDTH_ENVS("8");
		break;
	default:	/* V7_ENV, V8_ENV: no settings needed */
		*valp = "";
		break;
	}
	return true;
}

size_t
confstr(int name, char *buf, size_t len)
{
	const char *val;
	char *p = NULL;
	size_t tlen;
	int mib[2], sverrno;

	switch (name) {
	case _CS_PATH:
		mib[0] = CTL_USER;
		mib[1] = USER_CS_PATH;
		if (sysctl(mib, 2, NULL, &tlen, NULL, 0) == -1)
			return 0;
		if ((p = malloc(tlen)) == NULL)
			return 0;
		if (sysctl(mib, 2, p, &tlen, NULL, 0) == -1) {
			sverrno = errno;
			free(p);
			errno = sverrno;
			return 0;
		}
		val = p;
		break;
	default:
		if (!cs_value(name, &val)) {
			errno = EINVAL;
			return 0;
		}
		if (val == NULL)
			return 0;	/* not offered: errno stays */
		break;
	}

	/* The size needed, NUL included; a short buffer gets a prefix. */
	tlen = strlen(val) + 1;
	if (len != 0 && buf != NULL)
		(void)strlcpy(buf, val, len);
	free(p);
	return tlen;
}
