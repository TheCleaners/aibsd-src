/*	$NetBSD: basename.c,v 1.12 2023/01/18 08:07:22 simonb Exp $	*/

/*-
 * Copyright (c) 1997, 2002 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Klaus Klein and Jason R. Thorpe.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
__RCSID("$NetBSD: basename.c,v 1.12 2023/01/18 08:07:22 simonb Exp $");
#endif /* !LIBC_SCCS && !lint */

#include <libgen.h>
#include <string.h>

#if !HAVE_BASENAME

/*
 * POSIX.1-2024: thread-safe and always successful, so no static buffer
 * and no length limit.  The result points into path; the string is
 * written to only to cut off trailing slashes, so a path without them
 * (a string literal, say) is never modified.  "/" and "." are constant
 * strings.  Built as __posix_basename (see <libgen.h>); binaries from
 * before keep the static-buffer basename in compat/gen.
 */
char *
basename(char *path)
{
	char *endp, *startp;

	if (path == NULL || *path == '\0')
		return __UNCONST(".");

	/* Skip trailing slashes. */
	endp = path + strlen(path) - 1;
	while (endp > path && *endp == '/')
		endp--;

	/* Only slashes. */
	if (endp == path && *endp == '/')
		return __UNCONST("/");

	if (endp[1] != '\0')
		endp[1] = '\0';

	/* The start of the final component. */
	for (startp = endp; startp > path && startp[-1] != '/'; startp--)
		continue;
	return startp;
}

#endif
