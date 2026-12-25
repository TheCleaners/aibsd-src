/*	$NetBSD: util.c,v 1.19 2018/02/05 22:14:26 mrg Exp $	*/
/*	$OpenBSD: util.c,v 1.39 2010/07/02 22:18:03 tedu Exp $	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 1999 James Howard and Dag-Erling Smørgrav
 * Copyright (C) 2008-2010 Gabor Kovesdan <gabor@FreeBSD.org>
 * Copyright (C) 2017 Kyle Evans <kevans@FreeBSD.org>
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

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#include <sys/cdefs.h>
__RCSID("$NetBSD: util.c,v 1.19 2018/02/05 22:14:26 mrg Exp $");

#include <sys/types.h>
#include <sys/stat.h>

#include <err.h>
#include <errno.h>
#include <fnmatch.h>
#include <fts.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "grep.h"

/*
 * Which files?
 */

/* A list of patterns for names, in the order given. */
struct names {
	struct epat	*v;
	size_t		 n, size;
};

static struct names fpatterns, dpatterns;	/* files, directories */

static void
add(struct names *l, const char *pat, int mode)
{

	if (l->n == l->size) {
		l->size = l->size * 2 + 8;
		l->v = grep_realloc(l->v, l->size * sizeof(*l->v));
	}
	l->v[l->n].pat = grep_strdup(pat);
	l->v[l->n++].mode = mode;
}

/* Add a pattern for the names of files to search or not. */
void
add_fpattern(const char *pat, int mode)
{

	add(&fpatterns, pat, mode);
}

/* Add one for directories. */
void
add_dpattern(const char *pat, int mode)
{
	char *p;
	size_t len;

	add(&dpatterns, pat, mode);
	p = dpatterns.v[dpatterns.n - 1].pat;
	for (len = strlen(p); len > 1 && p[len - 1] == '/'; len--)
		p[len - 1] = '\0';
}

/*
 * Does the pattern match the path, or what comes after one of its slashes?
 */
static bool
name_matching(const char *pat, const char *path)
{

	for (;;) {
		if (fnmatch(pat, path, 0) == 0)
			return true;
		if ((path = strchr(path, '/')) == NULL)
			return false;
		while (*path == '/')
			path++;
		if (*path == '\0')
			return false;
	}
}

/*
 * The last pattern that matches decides.  If none does, a file is left out
 * if the first pattern was one to include files.  A pattern without a slash
 * is for the last component of the name, where the '*' of others can match
 * a slash.
 */
static bool
wanted(const struct names *l, const char *path)
{
	const char *base;
	size_t i;

	if (l->n == 0)
		return true;
	base = strrchr(path, '/');
	base = base == NULL ? path : base + 1;
	for (i = l->n; i-- > 0;)
		if (strchr(l->v[i].pat, '/') == NULL ?
		    fnmatch(l->v[i].pat, base, 0) == 0 :
		    name_matching(l->v[i].pat, path))
			return l->v[i].mode == INCL_PAT;
	return l->v[0].mode == EXCL_PAT;
}

bool
file_matching(const char *path)
{

	return wanted(&fpatterns, path);
}

/*
 * Is this operand a directory to leave out?  Not if it has no name of its
 * own, as "." or "/", and only if that is said: --include-dir is about what
 * is found below.
 */
static bool
excluded(const char *path)
{
	char *name;
	size_t len, i;
	bool ret = false;

	for (len = strlen(path); len > 0 && path[len - 1] == '/'; len--)
		continue;
	name = grep_strdup(path);
	name[len] = '\0';
	path = strrchr(name, '/');
	path = path == NULL ? name : path + 1;
	if (strcmp(path, "") != 0 && strcmp(path, ".") != 0 &&
	    strcmp(path, "..") != 0)
		for (i = 0; i < dpatterns.n; i++)
			if (name_matching(dpatterns.v[i].pat, name))
				ret = dpatterns.v[i].mode == EXCL_PAT;
	free(name);
	return ret;
}

static void
complain(int error, const char *name)
{

	file_err = true;
	if (!sflag)
		warnc(error, "%s", name);
}

/*
 * Process an operand when a recursive search is performed with the -R
 * option.  NULL is the current directory.
 */
bool
grep_tree(char *path)
{
	static char dot[] = ".";
	char *argv[] = { path == NULL ? dot : path, NULL };
	FTS *fts;
	FTSENT *p;
	int fts_flags;
	bool matched = false;

	switch (linkbehave) {
	case LINK_EXPLICIT:
		fts_flags = FTS_COMFOLLOW | FTS_PHYSICAL;
		break;
	case LINK_SKIP:
		fts_flags = FTS_PHYSICAL;
		break;
	default:
		fts_flags = FTS_LOGICAL;
		break;
	}
	if ((fts = fts_open(argv, fts_flags | FTS_NOCHDIR, NULL)) == NULL) {
		complain(errno, argv[0]);
		return false;
	}
	while (errno = 0, (p = fts_read(fts)) != NULL) {
		switch (p->fts_info) {
		case FTS_DNR:
		case FTS_ERR:
		case FTS_NS:
			complain(p->fts_errno, p->fts_path);
			break;
		case FTS_D:
			/* There may be several files now. */
			if (names == -1)
				names = 1;
			if (p->fts_level == FTS_ROOTLEVEL ?
			    excluded(p->fts_path) :
			    !wanted(&dpatterns, p->fts_path))
				fts_set(fts, p, FTS_SKIP);
			break;
		case FTS_DC:
			if (!sflag)
				warnx("warning: %s: recursive directory loop",
				    p->fts_path);
			break;
		case FTS_DP:
		case FTS_SL:
			break;
		default:
			/* Do not wait for what comes out of a FIFO. */
			if (p->fts_level != FTS_ROOTLEVEL &&
			    p->fts_info != FTS_SLNONE &&
			    !S_ISREG(p->fts_statp->st_mode) &&
			    devbehave != DEV_READ)
				break;
			if (file_matching(p->fts_path) &&
			    procfile(p->fts_path))
				matched = true;
			break;
		}
	}
	if (errno != 0)
		complain(errno, argv[0]);
	fts_close(fts);
	return matched;
}

/*
 * One file.  All positions in it are offsets from where reading started.
 */
struct scan {
	struct file	 f;
	const char	*name;
	bool		 context;	/* -A, -B or -C */
	bool		 printed;	/* anything of this file */
	bool		 full;		/* all that -m allows are found */
	off_t		 shown;		/* the end of what was printed */
	off_t		 last;		/* the end of the last line selected */
	off_t		 counted;	/* lines up to here are in lineno */
	long long	 lineno;
	long long	 selected;	/* lines */
	long long	 tail;		/* lines after shown to print as well */
};

static bool anything;			/* printed, of any file */

static inline const char *
at(const struct scan *s, off_t pos)
{

	return s->f.buf + (pos - s->f.base);
}

/* The start of the line after the one that pos is in. */
static off_t
next_line(const struct scan *s, off_t pos)
{
	const char *p = at(s, pos);

	return pos + ((const char *)memchr(p, fileeol, s->f.len -
	    (size_t)(pos - s->f.base)) + 1 - p);
}

static long long
count_lines(const struct scan *s, off_t from, off_t to)
{
	const char *p = at(s, from), *const end = at(s, to);
	const char eol = fileeol;
	long long n = 0;

	while (p < end)
		n += *p++ == eol;
	return n;
}

static void
number(long long n, int sep)
{
	char buf[24], *p = buf + sizeof(buf);

	*--p = (char)sep;
	do
		*--p = (char)('0' + n % 10);
	while ((n /= 10) != 0);
	fwrite(p, 1, (size_t)(buf + sizeof(buf) - p), stdout);
}

/* What goes before the text: of the line at line, from pos on. */
static void
prefix(struct scan *s, off_t line, off_t pos, int sep)
{

	if (names == 1) {
		fputs(s->name, stdout);
		putchar(nullflag ? '\0' : sep);
	}
	if (nflag) {
		s->lineno += count_lines(s, s->counted, line);
		s->counted = line;
		number(s->lineno + 1, sep);
	}
	if (bflag)
		number((long long)(s->f.start + pos), sep);
}

/* Print the line from from to to, with its matches in colour or alone. */
static void
print_matches(struct scan *s, off_t from, off_t to)
{
	const char *const line = at(s, from), *const end = at(s, to) - 1;
	const char *p = line, *so, *eo;

	if (!oflag)
		prefix(s, from, from, ':');
	for (new_line(); find_match(line, end, p, &so, &eo); p = eo) {
		if (oflag)
			prefix(s, from, from + (so - line), ':');
		else
			fwrite(p, 1, (size_t)(so - p), stdout);
		if (color != NULL)
			printf("\33[%sm\33[K", color);
		fwrite(so, 1, (size_t)(eo - so), stdout);
		if (color != NULL)
			fputs("\33[m\33[K", stdout);
		if (oflag)
			putchar(fileeol);
	}
	if (!oflag)
		fwrite(p, 1, (size_t)(end + 1 - p), stdout);
}

/* Print the lines from from to to, with sep between the parts of each. */
static void
print_lines(struct scan *s, off_t from, off_t to, int sep)
{
	const bool matches = sep == ':' && !vflag && (oflag || color != NULL);
	off_t end;

	if (oflag && !matches)
		return;
	unflushed = true;
	if (!matches && names != 1 && !nflag && !bflag) {
		fwrite(at(s, from), 1, (size_t)(to - from), stdout);
		return;
	}
	for (; from < to; from = end) {
		end = next_line(s, from);
		if (matches)
			print_matches(s, from, end);
		else {
			prefix(s, from, from, sep);
			fwrite(at(s, from), 1, (size_t)(end - from), stdout);
		}
	}
}

/* Print the context after the last line selected, but not beyond end. */
static void
trailing(struct scan *s, off_t end)
{
	off_t to = s->shown;

	for (; s->tail > 0 && to < end; s->tail--)
		to = next_line(s, to);
	if (to > s->shown) {
		print_lines(s, s->shown, to, '-');
		s->shown = to;
	}
}

/* Where does the context before pos start? */
static off_t
leading(const struct scan *s, off_t pos)
{
	const off_t limit = s->shown > s->f.base ? s->shown : s->f.base;
	const char *p = at(s, pos), *const first = at(s, limit);
	long long n;

	for (n = s->context ? Bflag : 0; n > 0 && p > first; n--)
		while (--p > first && p[-1] != fileeol)
			continue;
	return pos - (at(s, pos) - p);
}

/*
 * The lines from from to to are selected.  Returns false if that was all
 * that is wanted of the file.
 */
static bool
selected(struct scan *s, off_t from, off_t to)
{
	off_t start;
	long long n;

	if (!printing && !cflag) {
		s->selected = 1;
		s->last = next_line(s, from);
		return false;
	}
	n = to == next_line(s, from) ? 1 :
	    mflag || cflag ? count_lines(s, from, to) : 1;
	if (mflag && n >= mlimit - s->selected) {
		s->full = true;
		for (n = 0, to = from; n < mlimit - s->selected; n++)
			to = next_line(s, to);
	}
	s->selected += n;
	s->last = to;
	if (!printing)
		return !s->full;
	if (s->f.binary && binbehave == BINFILE_BIN) {
		printf("Binary file %s matches\n", s->name);
		anything = true;
		return false;
	}
	if (s->context) {
		trailing(s, from);
		start = leading(s, from);
		if (anything && separator != NULL &&
		    (!s->printed || start > s->shown))
			puts(separator);
		if (start < from)
			print_lines(s, start, from, '-');
		s->tail = Aflag;
	}
	print_lines(s, from, to, ':');
	s->printed = anything = true;
	s->shown = to;
	if (lbflag) {
		fflush(stdout);
		unflushed = false;
	}
	return !s->full || s->tail > 0;
}

/*
 * Search the lines from from to end.  Returns false if the rest of the file
 * does not matter.
 */
static bool
search_lines(struct scan *s, off_t from, off_t end)
{
	const char *mfrom, *mto;
	off_t a, b;

	/* What is not text is not shown. */
	if (s->f.binary && binbehave == BINFILE_BIN)
		s->tail = 0;
	new_text();
	while (from < end && !s->full) {
		a = b = end;
		if (find_lines(at(s, from), at(s, end), &mfrom, &mto)) {
			a = from + (mfrom - at(s, from));
			b = from + (mto - at(s, from));
		}
		/* Between from and a nothing matches, from a to b all. */
		if (vflag ? from < a : a < b)
			if (!selected(s, vflag ? from : a, vflag ? a : b))
				return false;
		from = b;
	}
	trailing(s, end);
	return !s->full || s->tail > 0;
}

/*
 * Search the lines of a file and print what is wanted of them.  Returns
 * whether any was selected.
 */
bool
procfile(const char *fn)
{
	struct scan s;
	off_t done = 0, end, keep;
	int error;
	bool more = true;

	memset(&s, 0, sizeof(s));
	s.name = fn;
	if (strcmp(fn, "-") == 0) {
		s.name = label != NULL ? label : "(standard input)";
		fn = NULL;
	}
	if (mflag && mlimit == 0)
		return false;
	if ((error = grep_open(&s.f, fn)) != 0) {
		if (error == GREP_ISOUTPUT) {
			file_err = true;
			if (!sflag)
				warnx("%s: input file is also the output",
				    s.name);
		} else if (error != GREP_LEAVEOUT)
			complain(error, s.name);
		return false;
	}
	s.context = printing && !oflag && (Aflag > 0 || Bflag > 0);

	while (more && !s.f.eof) {
		if (!grep_room(&s.f)) {
			/* Of what was searched, keep the context. */
			keep = leading(&s, done);
			if (nflag && keep > s.counted) {
				s.lineno += count_lines(&s, s.counted, keep);
				s.counted = keep;
			}
			grep_drop(&s.f, keep);
		}
		end = s.f.base + (off_t)s.f.len;
		if ((error = grep_read(&s.f)) != 0) {
			complain(error, s.name);
			break;
		}
		if (s.f.binary && binbehave == BINFILE_SKIP) {
			s.selected = 0;
			break;
		}
		/* Which of the new lines are complete? */
		keep = end > done ? end : done;
		for (end = s.f.base + (off_t)s.f.len; end > keep &&
		    *(at(&s, end) - 1) != fileeol; end--)
			continue;
		if (end > keep) {
			more = search_lines(&s, done, end);
			done = end;
		}
		if (ferror(stdout))
			break;
	}
	if (!grep_close(&s.f, more && !s.full ? done : s.last)) {
		file_err = true;
		if (!sflag)
			warnx("%s: cannot be decompressed", s.name);
	}

	if (cflag) {
		if (names == 1) {
			fputs(s.name, stdout);
			putchar(nullflag ? '\0' : ':');
		}
		number(s.selected, '\n');
	}
	if (lflag ? s.selected != 0 : Lflag && s.selected == 0) {
		fputs(s.name, stdout);
		putchar(nullflag ? '\0' : '\n');
	}
	if (lbflag)
		fflush(stdout);
	else
		unflushed = true;
	return s.selected != 0;
}
