/*	$NetBSD: grep.h,v 1.10 2018/08/12 09:03:21 christos Exp $	*/
/*	$OpenBSD: grep.h,v 1.15 2010/04/05 03:03:55 tedu Exp $	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 1999 James Howard and Dag-Erling Smørgrav
 * Copyright (c) 2008-2009 Gabor Kovesdan <gabor@FreeBSD.org>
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
 */

#include <sys/types.h>

#include <regex.h>
#include <stdbool.h>
#include <stddef.h>

#define	VERSION		"20261225"

#define	GREP_FIXED	0
#define	GREP_BASIC	1
#define	GREP_EXTENDED	2

#define	BINFILE_BIN	0
#define	BINFILE_SKIP	1
#define	BINFILE_TEXT	2

#define	DIR_READ	0
#define	DIR_SKIP	1
#define	DIR_RECURSE	2

#define	DEV_OPERANDS	0	/* read only those given as operands */
#define	DEV_READ	1
#define	DEV_SKIP	2

#define	LINK_READ	0
#define	LINK_EXPLICIT	1
#define	LINK_SKIP	2

#define	EXCL_PAT	0
#define	INCL_PAT	1

/* A pattern for file names. */
struct epat {
	char		*pat;
	int		 mode;
};

/* The file being read; see file.c. */
struct file {
	int		 fd;
	pid_t		 child;		/* that decompresses it */
	bool		 regular;
	bool		 eof;
	bool		 binary;	/* had a NUL so far */
	bool		 added;		/* the last line's end is ours */
	off_t		 size;		/* if regular, */
	off_t		 start;		/* where reading started */
	char		*buf;		/* what is in memory, */
	size_t		 len;		/* how much, */
	off_t		 base;		/* and from which offset on */
};

/* grep_open() */
#define	GREP_LEAVEOUT	(-1)	/* a directory or a device to be skipped */
#define	GREP_ISOUTPUT	(-2)	/* the file is the output as well */

/* Command line flags */
extern bool	 Lflag, bflag, cflag, iflag, lflag, mflag, nflag, oflag, qflag,
		 sflag, vflag, wflag, xflag, zflag;
extern bool	 lbflag, nullflag;
extern int	 names;
extern long long Aflag, Bflag;
extern long long mlimit;
extern char	 fileeol;
extern const char *label;
extern const char *color;
extern const char *separator;
extern int	 binbehave, devbehave, dirbehave, grepbehave, linkbehave;

extern bool	 file_err;	/* a file could not be read */
extern bool	 printing;	/* lines, not names or counts */
extern bool	 unflushed;	/* something may wait in stdout's buffer */

/* grep.c */
void	*grep_malloc(size_t size);
void	*grep_realloc(void *ptr, size_t size);
char	*grep_strdup(const char *str);

/* util.c */
void	 add_fpattern(const char *pat, int mode);
void	 add_dpattern(const char *pat, int mode);
bool	 file_matching(const char *fname);
bool	 procfile(const char *fn);
bool	 grep_tree(char *path);

/* pattern.c */
void	 add_patterns(const char *pat, size_t len);
void	 compile_patterns(void);
void	 new_text(void);
bool	 find_lines(const char *beg, const char *end, const char **from,
	    const char **to);
void	 new_line(void);
bool	 find_match(const char *line, const char *end, const char *from,
	    const char **so, const char **eo);

/* file.c */
int	 grep_open(struct file *f, const char *path);
bool	 grep_room(const struct file *f);
void	 grep_drop(struct file *f, off_t keep);
int	 grep_read(struct file *f);
bool	 grep_close(struct file *f, off_t done);
