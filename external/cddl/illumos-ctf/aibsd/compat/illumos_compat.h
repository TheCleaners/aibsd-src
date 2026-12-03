/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Included ahead of every illumos CTF source (-include): the illumos
 * userland types and macros they use without including anything, for
 * NetBSD and for the build hosts (NetBSD, Linux, macOS) the tools run on.
 */
#ifndef _ILLUMOS_CTF_COMPAT_H
#define	_ILLUMOS_CTF_COMPAT_H

#ifdef HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define	_GNU_SOURCE	1	/* glibc: asprintf(), getline(), strsep() */
#endif

#include <sys/types.h>
#include <sys/param.h>	/* MIN(), MAX(), roundup() first */
#include <errno.h>
#include <limits.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef unsigned char	uchar_t;
typedef unsigned short	ushort_t;
typedef unsigned int	uint_t;
typedef unsigned long	ulong_t;
#ifndef __NetBSD__	/* <sys/types.h> has them */
typedef long long	longlong_t;
typedef unsigned long long u_longlong_t;
#endif
/* illumos's <sys/types.h> declares the synchronization types. */
#include <synch.h>

#ifndef _BOOLEAN_T_DECLARED
typedef enum { B_FALSE = 0, B_TRUE = 1 } boolean_t;
#define	_BOOLEAN_T_DECLARED
#endif

/*
 * The transitional large-file names illumos uses; off_t is 64 bits on
 * the BSDs and macOS, and glibc has the names (_GNU_SOURCE, above).
 */
#ifndef __linux__
#define	off64_t		off_t
#define	stat64		stat
#define	fstat64		fstat
#define	open64		open
#define	pread64		pread
#define	mmap64		mmap
#endif

#ifndef __unused
#define	__unused	__attribute__((__unused__))
#endif
#define	__NORETURN	__attribute__((__noreturn__))

#ifndef _NOTE
#define	_NOTE(x)
#endif

#ifndef ARRAY_SIZE
#define	ARRAY_SIZE(x)	(sizeof (x) / sizeof ((x)[0]))
#endif
#ifndef MIN
#define	MIN(a, b)	((a) < (b) ? (a) : (b))
#define	MAX(a, b)	((a) > (b) ? (a) : (b))
#endif
/* illumos <sys/sysmacros.h> also has lowercase ones. */
#ifndef min
#define	min(a, b)	MIN(a, b)
#define	max(a, b)	MAX(a, b)
#endif

/* elftoolchain's Dwarf_Unsigned is a uint64_t. */
#define	DW_PR_DUu	PRIu64
#define	DW_PR_DUx	PRIx64
/* Sun's base type encodings; elftoolchain's dwarf.h lacks them. */
#ifndef DW_ATE_SUN_interval_float
#define	DW_ATE_SUN_interval_float	0x91
#define	DW_ATE_SUN_imaginary_float	0x92
#endif

/* strtonum() is not everywhere (glibc lacks it). */
#define	strtonum	illumos_ctf_strtonum
static inline long long
illumos_ctf_strtonum(const char *s, long long lo, long long hi,
    const char **errstr)
{
	char *end;
	long long v;

	*errstr = NULL;
	if (lo > hi) {
		*errstr = "invalid";
		return (0);
	}
	errno = 0;
	v = strtoll(s, &end, 10);
	if (s == end || *end != '\0')
		*errstr = "invalid";
	else if ((errno == ERANGE && v == LLONG_MIN) || v < lo)
		*errstr = "too small";
	else if ((errno == ERANGE && v == LLONG_MAX) || v > hi)
		*errstr = "too large";
	return (*errstr == NULL ? v : 0);
}

#endif /* _ILLUMOS_CTF_COMPAT_H */
