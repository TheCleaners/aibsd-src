/*	$NetBSD: grep.c,v 1.16 2022/10/15 21:53:22 andvar Exp $	*/
/*	$OpenBSD: grep.c,v 1.42 2010/07/02 22:18:03 tedu Exp $	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 1999 James Howard and Dag-Erling Smørgrav
 * Copyright (C) 2008-2009 Gabor Kovesdan <gabor@FreeBSD.org>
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
__RCSID("$NetBSD: grep.c,v 1.15 2018/08/12 09:03:21 christos Exp $");

#include <sys/types.h>
#include <sys/stat.h>

#include <ctype.h>
#include <err.h>
#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "grep.h"

/* Command-line flags */
long long Aflag = -1;	/* -A x: print x lines trailing each match */
long long Bflag = -1;	/* -B x: print x lines leading each match */
bool	 Lflag;		/* -L: only show names of files with no matches */
bool	 bflag;		/* -b: show the offset of each line or match */
bool	 cflag;		/* -c: only show a count of matching lines */
bool	 iflag;		/* -i: ignore case */
bool	 lflag;		/* -l: only show names of files with matches */
bool	 mflag;		/* -m x: stop reading the files after x matches */
long long mlimit;	/* that x */
char	 fileeol = '\n';	/* indicator for eol, NUL with -z */
bool	 nflag;		/* -n: show line numbers in front of matching lines */
bool	 oflag;		/* -o: print only matching part */
bool	 qflag;		/* -q: quiet mode (don't output anything) */
bool	 sflag;		/* -s: silent mode (ignore errors) */
bool	 vflag;		/* -v: only show non-matching lines */
bool	 wflag;		/* -w: pattern must start and end on word boundaries */
bool	 xflag;		/* -x: pattern must match entire line */
bool	 zflag;		/* --decompress, or zgrep */
bool	 lbflag;	/* --line-buffered */
bool	 nullflag;	/* --null */
int	 names = -1;	/* -h: 0, -H: 1, -1 if it depends on the files */
const char *label;	/* --label */
const char *color;	/* --color */
const char *separator = "--";	/* --group-separator */
int	 grepbehave = GREP_BASIC;	/* -EFG: type of the regex */
int	 binbehave = BINFILE_BIN;	/* -aIU: handling of binary files */
int	 devbehave = DEV_OPERANDS;	/* -D: handling of devices */
int	 dirbehave = DIR_READ;		/* -dRr: handling of directories */
int	 linkbehave = LINK_EXPLICIT;	/* -OpSRr: handling of symlinks */

bool	 file_err;	/* file reading error */
bool	 printing;	/* lines, not names or counts */
bool	 unflushed;	/* something may wait in stdout's buffer */

enum {
	BIN_OPT = CHAR_MAX + 1,
	COLOR_OPT,
	DECOMPRESS_OPT,
	HELP_OPT,
	LINEBUF_OPT,
	LABEL_OPT,
	MMAP_OPT,
	NO_IGNORE_CASE_OPT,
	NO_SEPARATOR_OPT,
	R_EXCLUDE_OPT,
	R_EXCLUDE_FROM_OPT,
	R_INCLUDE_OPT,
	R_DEXCLUDE_OPT,
	R_DINCLUDE_OPT,
	SEPARATOR_OPT
};

static const char optstr[] =
    "0123456789A:B:C:D:EFGHILOPRSUVZabcd:e:f:hilm:nopqrsuvwxyz";

static const struct option long_options[] =
{
	{"binary-files",	required_argument,	NULL, BIN_OPT},
	{"decompress",		no_argument,		NULL, DECOMPRESS_OPT},
	{"help",		no_argument,		NULL, HELP_OPT},
	{"mmap",		no_argument,		NULL, MMAP_OPT},
	{"line-buffered",	no_argument,		NULL, LINEBUF_OPT},
	{"label",		required_argument,	NULL, LABEL_OPT},
	{"null",		no_argument,		NULL, 'Z'},
	{"color",		optional_argument,	NULL, COLOR_OPT},
	{"colour",		optional_argument,	NULL, COLOR_OPT},
	{"exclude",		required_argument,	NULL, R_EXCLUDE_OPT},
	{"exclude-from",	required_argument,	NULL, R_EXCLUDE_FROM_OPT},
	{"include",		required_argument,	NULL, R_INCLUDE_OPT},
	{"exclude-dir",		required_argument,	NULL, R_DEXCLUDE_OPT},
	{"include-dir",		required_argument,	NULL, R_DINCLUDE_OPT},
	{"after-context",	required_argument,	NULL, 'A'},
	{"text",		no_argument,		NULL, 'a'},
	{"before-context",	required_argument,	NULL, 'B'},
	{"byte-offset",		no_argument,		NULL, 'b'},
	{"context",		optional_argument,	NULL, 'C'},
	{"count",		no_argument,		NULL, 'c'},
	{"group-separator",	required_argument,	NULL, SEPARATOR_OPT},
	{"no-group-separator",	no_argument,		NULL, NO_SEPARATOR_OPT},
	{"devices",		required_argument,	NULL, 'D'},
	{"directories",		required_argument,	NULL, 'd'},
	{"extended-regexp",	no_argument,		NULL, 'E'},
	{"regexp",		required_argument,	NULL, 'e'},
	{"fixed-strings",	no_argument,		NULL, 'F'},
	{"file",		required_argument,	NULL, 'f'},
	{"basic-regexp",	no_argument,		NULL, 'G'},
	{"perl-regexp",		no_argument,		NULL, 'P'},
	{"no-filename",		no_argument,		NULL, 'h'},
	{"with-filename",	no_argument,		NULL, 'H'},
	{"ignore-case",		no_argument,		NULL, 'i'},
	{"no-ignore-case",	no_argument,		NULL, NO_IGNORE_CASE_OPT},
	{"files-with-matches",	no_argument,		NULL, 'l'},
	{"files-without-match", no_argument,            NULL, 'L'},
	{"max-count",		required_argument,	NULL, 'm'},
	{"line-number",		no_argument,		NULL, 'n'},
	{"only-matching",	no_argument,		NULL, 'o'},
	{"quiet",		no_argument,		NULL, 'q'},
	{"silent",		no_argument,		NULL, 'q'},
	{"recursive",		no_argument,		NULL, 'r'},
	{"dereference-recursive", no_argument,		NULL, 'R'},
	{"no-messages",		no_argument,		NULL, 's'},
	{"binary",		no_argument,		NULL, 'U'},
	{"unix-byte-offsets",	no_argument,		NULL, 'u'},
	{"invert-match",	no_argument,		NULL, 'v'},
	{"version",		no_argument,		NULL, 'V'},
	{"word-regexp",		no_argument,		NULL, 'w'},
	{"line-regexp",		no_argument,		NULL, 'x'},
	{"null-data",		no_argument,		NULL, 'z'},
	{NULL,			no_argument,		NULL, 0}
};

static void
usage(FILE *f)
{

	fprintf(f, "usage: %s [-abcEFGHhIiLlnOopqRrSsUuVvwxyZz] [-A num] "
	    "[-B num] [-C num]\n"
	    "\t[-D action] [-d action] [-e pattern] [-f file] [-m num]\n"
	    "\t[--binary-files=value] [--color=when] [--context=num]\n"
	    "\t[--decompress] [--exclude=pattern] [--exclude-dir=pattern]\n"
	    "\t[--exclude-from=file] [--group-separator=string]\n"
	    "\t[--include=pattern] [--include-dir=pattern] [--label=name]\n"
	    "\t[--line-buffered] [--no-group-separator] [--no-ignore-case]\n"
	    "\t[pattern] [file ...]\n", getprogname());
}

static void __dead
badusage(void)
{

	usage(stderr);
	exit(2);
}

/* Write out what is in the buffer; that may be where a full disk shows. */
static void __dead
finish(int status)
{

	if (fflush(stdout) != 0 || ferror(stdout))
		err(2, "standard output");
	exit(status);
}

void *
grep_malloc(size_t size)
{
	void *ptr;

	if ((ptr = malloc(size)) == NULL)
		err(2, NULL);
	return ptr;
}

void *
grep_realloc(void *ptr, size_t size)
{

	if ((ptr = realloc(ptr, size)) == NULL)
		err(2, NULL);
	return ptr;
}

char *
grep_strdup(const char *str)
{
	char *ret;

	if ((ret = strdup(str)) == NULL)
		err(2, NULL);
	return ret;
}

/*
 * Call add for each line of a file.
 */
static void
read_lines(const char *fn, void (*add)(const char *, size_t))
{
	struct stat st;
	FILE *f;
	char *line = NULL;
	size_t size = 0;
	ssize_t len;

	if (strcmp(fn, "-") == 0)
		f = stdin;
	else if ((f = fopen(fn, "r")) == NULL)
		err(2, "%s", fn);
	if (fstat(fileno(f), &st) == 0 && S_ISDIR(st.st_mode))
		errc(2, EISDIR, "%s", fn);
	while ((len = getline(&line, &size, f)) != -1) {
		if (line[len - 1] == '\n')
			line[--len] = '\0';
		(*add)(line, (size_t)len);
	}
	if (ferror(f))
		err(2, "%s", fn);
	free(line);
	if (f != stdin)
		fclose(f);
}

static void
add_file_pattern(const char *line, size_t len)
{
	char *p = grep_malloc(len + 1);

	memcpy(p, line, len + 1);
	add_patterns(p, len);
}

static void
add_exclusion(const char *line, size_t len)
{

	if (len != 0)
		add_fpattern(line, EXCL_PAT);
}

/*
 * The colour of matches: the last of "mt=" and "ms=" in GREP_COLORS, or
 * GREP_COLOR, or red.
 */
static const char *
init_color(void)
{
	static char buf[64];
	const char *p, *found = NULL;
	size_t len, flen = 0;

	if ((p = getenv("GREP_COLORS")) != NULL)
		for (; *p != '\0'; p += len + (p[len] == ':')) {
			len = strcspn(p, ":");
			if (len >= 3 && (strncmp(p, "mt=", 3) == 0 ||
			    strncmp(p, "ms=", 3) == 0)) {
				found = p + 3;
				flen = len - 3;
			}
		}
	if (found == NULL && (found = getenv("GREP_COLOR")) != NULL)
		flen = strlen(found);
	if (flen == 0 || flen >= sizeof(buf) ||
	    strspn(found, "0123456789;") < flen)
		return "01;31";
	memcpy(buf, found, flen);
	return buf;
}

/* A number of lines.  What is too large for us is as good as infinite. */
static long long
lines(const char *arg, bool negative)
{
	char *ep;
	long long n;

	errno = 0;
	n = strtoll(arg, &ep, 10);
	if (ep == arg || *ep != '\0')
		errx(2, "%s: invalid number of lines", arg);
	if (n < 0 && !negative)
		errx(2, "%s: context argument must be non-negative", arg);
	return n;
}

int
main(int argc, char *argv[])
{
	const char *pn, *term;
	long long context = 0;
	int c, digits = -1, lastind;
	bool matched = false, needpattern = true;

	(void)setlocale(LC_ALL, "");

	/* The program has several names, which stand for options. */
	pn = getprogname();
	if (strcmp(pn, "zgrep") == 0 || strcmp(pn, "zegrep") == 0 ||
	    strcmp(pn, "zfgrep") == 0) {
		zflag = true;
		pn++;
	}
	if (strcmp(pn, "egrep") == 0)
		grepbehave = GREP_EXTENDED;
	else if (strcmp(pn, "fgrep") == 0)
		grepbehave = GREP_FIXED;

	for (lastind = optind; (c = getopt_long(argc, argv, optstr,
	    long_options, NULL)) != -1; lastind = optind) {
		if (isdigit(c)) {
			/* The digits of one argument make up one number. */
			if (digits != lastind)
				context = 0;
			digits = lastind;
			context = context > (LLONG_MAX - 9) / 10 ? LLONG_MAX :
			    context * 10 + (c - '0');
			continue;
		}
		digits = -1;
		switch (c) {
		case 'A':
			Aflag = lines(optarg, false);
			break;
		case 'B':
			Bflag = lines(optarg, false);
			break;
		case 'C':
			context = optarg == NULL ? 2 : lines(optarg, false);
			break;
		case 'a':
			binbehave = BINFILE_TEXT;
			break;
		case 'b':
			bflag = true;
			break;
		case 'c':
			cflag = true;
			break;
		case 'D':
			if (strcasecmp(optarg, "skip") == 0)
				devbehave = DEV_SKIP;
			else if (strcasecmp(optarg, "read") == 0)
				devbehave = DEV_READ;
			else
				errx(2, "unknown %s option", "--devices");
			break;
		case 'd':
			if (strcasecmp("recurse", optarg) == 0)
				dirbehave = DIR_RECURSE;
			else if (strcasecmp("skip", optarg) == 0)
				dirbehave = DIR_SKIP;
			else if (strcasecmp("read", optarg) == 0)
				dirbehave = DIR_READ;
			else
				errx(2, "unknown %s option", "--directories");
			break;
		case 'E':
			grepbehave = GREP_EXTENDED;
			break;
		case 'e':
			add_patterns(optarg, strlen(optarg));
			needpattern = false;
			break;
		case 'F':
			grepbehave = GREP_FIXED;
			break;
		case 'f':
			read_lines(optarg, add_file_pattern);
			needpattern = false;
			break;
		case 'G':
			grepbehave = GREP_BASIC;
			break;
		case 'H':
			names = 1;
			break;
		case 'h':
			names = 0;
			break;
		case 'I':
			binbehave = BINFILE_SKIP;
			break;
		case 'i':
		case 'y':
			iflag = true;
			break;
		case NO_IGNORE_CASE_OPT:
			iflag = false;
			break;
		case 'L':
			lflag = false;
			Lflag = true;
			break;
		case 'l':
			Lflag = false;
			lflag = true;
			break;
		case 'm':
			mlimit = lines(optarg, true);
			mflag = mlimit >= 0;
			break;
		case 'n':
			nflag = true;
			break;
		case 'O':
			linkbehave = LINK_EXPLICIT;
			break;
		case 'o':
			oflag = true;
			break;
		case 'P':
			errx(2, "Perl regular expressions (-P) are not "
			    "supported, try -E");
		case 'p':
			linkbehave = LINK_SKIP;
			break;
		case 'q':
			qflag = true;
			break;
		case 'R':
			dirbehave = DIR_RECURSE;
			linkbehave = LINK_READ;
			break;
		case 'r':
			dirbehave = DIR_RECURSE;
			linkbehave = LINK_EXPLICIT;
			break;
		case 'S':
			linkbehave = LINK_READ;
			break;
		case 's':
			sflag = true;
			break;
		case 'U':
			binbehave = BINFILE_BIN;
			break;
		case 'u':
		case MMAP_OPT:
			/* Nothing to do on this system. */
			break;
		case 'V':
			printf("%s (BSD grep, GNU compatible) %s\n",
			    getprogname(), VERSION);
			finish(0);
		case 'v':
			vflag = true;
			break;
		case 'w':
			wflag = true;
			break;
		case 'x':
			xflag = true;
			break;
		case 'Z':
			nullflag = true;
			break;
		case 'z':
			fileeol = '\0';
			break;
		case BIN_OPT:
			if (strcasecmp("binary", optarg) == 0)
				binbehave = BINFILE_BIN;
			else if (strcasecmp("without-match", optarg) == 0)
				binbehave = BINFILE_SKIP;
			else if (strcasecmp("text", optarg) == 0)
				binbehave = BINFILE_TEXT;
			else
				errx(2, "unknown %s option", "--binary-files");
			break;
		case COLOR_OPT:
			color = NULL;
			if (optarg == NULL || strcasecmp("auto", optarg) == 0 ||
			    strcasecmp("tty", optarg) == 0 ||
			    strcasecmp("if-tty", optarg) == 0) {
				term = getenv("TERM");
				if (isatty(STDOUT_FILENO) && term != NULL &&
				    strcasecmp(term, "dumb") != 0)
					color = init_color();
			} else if (strcasecmp("always", optarg) == 0 ||
			    strcasecmp("yes", optarg) == 0 ||
			    strcasecmp("force", optarg) == 0) {
				color = init_color();
			} else if (strcasecmp("never", optarg) != 0 &&
			    strcasecmp("none", optarg) != 0 &&
			    strcasecmp("no", optarg) != 0)
				errx(2, "unknown %s option", "--color");
			break;
		case DECOMPRESS_OPT:
			zflag = true;
			break;
		case LABEL_OPT:
			label = optarg;
			break;
		case LINEBUF_OPT:
			lbflag = true;
			break;
		case SEPARATOR_OPT:
			separator = optarg;
			break;
		case NO_SEPARATOR_OPT:
			separator = NULL;
			break;
		case R_INCLUDE_OPT:
			add_fpattern(optarg, INCL_PAT);
			break;
		case R_EXCLUDE_OPT:
			add_fpattern(optarg, EXCL_PAT);
			break;
		case R_EXCLUDE_FROM_OPT:
			read_lines(optarg, add_exclusion);
			break;
		case R_DINCLUDE_OPT:
			add_dpattern(optarg, INCL_PAT);
			break;
		case R_DEXCLUDE_OPT:
			add_dpattern(optarg, EXCL_PAT);
			break;
		case HELP_OPT:
			usage(stdout);
			finish(0);
		default:
			badusage();
		}
	}
	argc -= optind;
	argv += optind;

	if (needpattern) {
		if (argc == 0)
			badusage();
		add_patterns(argv[0], strlen(argv[0]));
		argc--;
		argv++;
	}
	if (xflag)
		wflag = false;
	/* -A and -B say more than -C. */
	if (Aflag == -1)
		Aflag = context;
	if (Bflag == -1)
		Bflag = context;
	/* Only one of these can be. */
	if (qflag)
		lflag = Lflag = false;
	if (qflag || lflag || Lflag)
		cflag = false;
	printing = !qflag && !cflag && !lflag && !Lflag;
	compile_patterns();

	/* With one operand, it depends on whether that is a directory. */
	if (names == -1 && argc > 1)
		names = 1;

	if (argc == 0)
		matched = dirbehave == DIR_RECURSE ? grep_tree(NULL) :
		    procfile("-");
	for (; argc > 0; argc--, argv++) {
		if (dirbehave == DIR_RECURSE && strcmp(*argv, "-") != 0 ?
		    grep_tree(*argv) :
		    file_matching(*argv) && procfile(*argv))
			matched = true;
		if (matched && qflag)
			break;
		if (ferror(stdout))
			break;
	}

	/* With -q, a match is all that counts. */
	finish(matched && (qflag || !file_err) ? 0 : file_err ? 2 : 1);
}
