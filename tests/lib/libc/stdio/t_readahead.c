/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * What happens to the data that a stream has read ahead when others
 * have the file open too: POSIX.1-2024, XSH 2.5.1, exit, fclose, fflush.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>
#include <wchar.h>

#include "h_macros.h"

#define	TEXT	"line one\nline two\nline three\n"

static const char path[] = "input";

/* A descriptor for a file with TEXT. */
static int
mkinput(const char *text)
{
	int fd;

	RL(fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600));
	RL(write(fd, text, strlen(text)));
	RL(lseek(fd, 0, SEEK_SET));
	return fd;
}

/* A stream that shares the offset with fd and has read ahead a line. */
static FILE *
mkstream(int fd)
{
	char buf[32];
	FILE *f;
	int d;

	RL(d = dup(fd));
	ATF_REQUIRE((f = fdopen(d, "r")) != NULL);
	ATF_REQUIRE(fgets(buf, sizeof(buf), f) != NULL);
	ATF_REQUIRE_STREQ(buf, "line one\n");
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), (off_t)strlen(TEXT));
	return f;
}

static void
waitfor(pid_t pid)
{
	int status;

	RL(waitpid(pid, &status, 0));
	ATF_REQUIRE_EQ_MSG(status, 0, "status %#x", (unsigned)status);
}

ATF_TC(flush);
ATF_TC_HEAD(flush, tc)
{
	atf_tc_set_md_var(tc, "descr", "fflush(3) sets the offset to where "
	    "an input stream is");
}
ATF_TC_BODY(flush, tc)
{
	int fd = mkinput(TEXT);
	FILE *f = mkstream(fd);
	char buf[32];

	/* This one, and all */
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 9);
	ATF_REQUIRE_EQ(ftell(f), 9);
	ATF_REQUIRE_EQ(getc(f), 'l');
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), (off_t)strlen(TEXT));
	ATF_REQUIRE_EQ(fflush(NULL), 0);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 10);

	/* The stream goes on from where others leave the offset. */
	RL(lseek(fd, 5, SEEK_CUR));
	ATF_REQUIRE(fgets(buf, sizeof(buf), f) != NULL);
	ATF_REQUIRE_STREQ(buf, "wo\n");

	/* The offset is known from a seek, and changed by others. */
	RZ(fseek(f, 0, SEEK_SET));
	ATF_REQUIRE_EQ(getc(f), 'l');
	RL(lseek(fd, 3, SEEK_SET));
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 1);

	/* At the end there is nothing to do. */
	while (getc(f) != EOF)
		continue;
	RL(lseek(fd, 3, SEEK_SET));
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 3);
	ATF_REQUIRE(feof(f));

	/* An update stream that was read from, then written to */
	RZ(fclose(f));
	ATF_REQUIRE((f = fopen(path, "r+")) != NULL);
	ATF_REQUIRE_EQ(getc(f), 'l');
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE_EQ(putc('I', f), 'I');
	RZ(fclose(f));
	RL(pread(fd, buf, 4, 0));
	ATF_REQUIRE_EQ(memcmp(buf, "lIne", 4), 0);
}

ATF_TC(pushback);
ATF_TC_HEAD(pushback, tc)
{
	atf_tc_set_md_var(tc, "descr", "What was pushed back counts for the "
	    "position and is discarded");
}
ATF_TC_BODY(pushback, tc)
{
	int fd = mkinput(TEXT);
	FILE *f = mkstream(fd);

	/* The same character, others, and more than were read */
	ATF_REQUIRE_EQ(getc(f), 'l');
	ATF_REQUIRE_EQ(ungetc('l', f), 'l');
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 9);

	ATF_REQUIRE_EQ(getc(f), 'l');
	ATF_REQUIRE_EQ(getc(f), 'i');
	ATF_REQUIRE_EQ(ungetc('x', f), 'x');
	ATF_REQUIRE_EQ(ungetc('y', f), 'y');
	ATF_REQUIRE_EQ(ftell(f), 9);
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 9);
	ATF_REQUIRE_EQ(getc(f), 'l');

	RL(lseek(fd, 0, SEEK_SET));
	ATF_REQUIRE_EQ(fflush(f), 0);
	RZ(fseek(f, 0, SEEK_SET));
	ATF_REQUIRE_EQ(getc(f), 'l');
	ATF_REQUIRE_EQ(ungetc('x', f), 'x');
	ATF_REQUIRE_EQ(ungetc('y', f), 'y');
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 0);
	ATF_REQUIRE_EQ(getc(f), 'l');
	RZ(fclose(f));
}

ATF_TC(pushback_wide);
ATF_TC_HEAD(pushback_wide, tc)
{
	atf_tc_set_md_var(tc, "descr", "Wide characters that were pushed "
	    "back count, and a seek discards them");
}
ATF_TC_BODY(pushback_wide, tc)
{
	int fd = mkinput(TEXT);
	FILE *f;

	ATF_REQUIRE((f = fdopen(dup(fd), "r")) != NULL);
	ATF_REQUIRE_EQ(fgetwc(f), L'l');
	ATF_REQUIRE_EQ(fgetwc(f), L'i');
	ATF_REQUIRE_EQ(ungetwc(L'x', f), L'x');
	ATF_REQUIRE_EQ(ftell(f), 1);
	RZ(fseek(f, 0, SEEK_CUR));
	ATF_REQUIRE_EQ(fgetwc(f), L'i');

	ATF_REQUIRE_EQ(ungetwc(L'x', f), L'x');
	RZ(fseek(f, 5, SEEK_SET));
	ATF_REQUIRE_EQ(fgetwc(f), L'o');

	ATF_REQUIRE_EQ(ungetwc(L'x', f), L'x');
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 5);
	ATF_REQUIRE_EQ(fgetwc(f), L'o');
	RZ(fclose(f));
}

ATF_TC(closing);
ATF_TC_HEAD(closing, tc)
{
	atf_tc_set_md_var(tc, "descr", "So do fclose(3), freopen(3), exit(3) "
	    "and the return from main");
}
ATF_TC_BODY(closing, tc)
{
	int fd = mkinput(TEXT);
	FILE *f = mkstream(fd);
	pid_t pid;

	RZ(fclose(f));
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 9);

	RL(lseek(fd, 0, SEEK_SET));
	f = mkstream(fd);
	ATF_REQUIRE((f = freopen("/dev/null", "r", f)) != NULL);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 9);
	RZ(fclose(f));

	RL(lseek(fd, 0, SEEK_SET));
	RL(pid = fork());
	if (pid == 0) {
		(void)mkstream(fd);
		exit(0);
	}
	waitfor(pid);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 9);

	/* _exit() doesn't. */
	RL(lseek(fd, 0, SEEK_SET));
	RL(pid = fork());
	if (pid == 0) {
		(void)mkstream(fd);
		_exit(0);
	}
	waitfor(pid);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), (off_t)strlen(TEXT));
}

ATF_TC(forked);
ATF_TC_HEAD(forked, tc)
{
	atf_tc_set_md_var(tc, "descr", "A child leaves the streams of its "
	    "parent alone, unless it uses them");
	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(forked, tc)
{
	int fd = mkinput(TEXT), n;
	FILE *f;
	char buf[32];
	pid_t pid;

	/*
	 * The parent has read the whole file ahead.  If its children set
	 * the offset back, it reads the file again, for ever.
	 */
	ATF_REQUIRE((f = fdopen(dup(fd), "r")) != NULL);
	for (n = 0; fgets(buf, sizeof(buf), f) != NULL; n++) {
		ATF_REQUIRE(n < 3);
		RL(pid = n == 1 ? _Fork() : fork());
		if (pid == 0)
			exit(0);
		waitfor(pid);
		RL(pid = fork());
		if (pid == 0) {
			fclose(f);
			_exit(0);
		}
		waitfor(pid);
	}
	ATF_REQUIRE_EQ(n, 3);
	RZ(fclose(f));

	/* The child goes on where the parent was. */
	RL(lseek(fd, 0, SEEK_SET));
	f = mkstream(fd);
	RL(pid = fork());
	if (pid == 0) {
		if (fgets(buf, sizeof(buf), f) == NULL ||
		    strcmp(buf, "line two\n") != 0)
			_exit(1);
		exit(0);
	}
	waitfor(pid);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 18);
	RL(lseek(fd, 0, SEEK_END));

	/* The parent still has its data, and is the one that sets it. */
	ATF_REQUIRE(fgets(buf, sizeof(buf), f) != NULL);
	ATF_REQUIRE_STREQ(buf, "line two\n");
	RZ(fclose(f));
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 18);
}

ATF_TC(unseekable);
ATF_TC_HEAD(unseekable, tc)
{
	atf_tc_set_md_var(tc, "descr", "Data from pipes and terminals, which "
	    "doesn't come again, is kept");
}
ATF_TC_BODY(unseekable, tc)
{
	struct termios t;
	int p[2], m, s;
	char buf[32];
	FILE *f;

	RL(pipe(p));
	RL(write(p[1], TEXT, strlen(TEXT)));
	ATF_REQUIRE((f = fdopen(p[0], "r")) != NULL);
	ATF_REQUIRE_EQ(getc(f), 'l');
	errno = 0;
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE_EQ(fflush(NULL), 0);
	ATF_REQUIRE_EQ(errno, 0);
	ATF_REQUIRE(fgets(buf, sizeof(buf), f) != NULL);
	ATF_REQUIRE_STREQ(buf, "ine one\n");
	RZ(fclose(f));

	RL(openpty(&m, &s, NULL, NULL, NULL));
	RL(tcgetattr(s, &t));
	cfmakeraw(&t);
	RL(tcsetattr(s, TCSANOW, &t));
	RL(write(m, TEXT, strlen(TEXT)));
	ATF_REQUIRE((f = fdopen(s, "r")) != NULL);
	ATF_REQUIRE_EQ(getc(f), 'l');
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE(fgets(buf, sizeof(buf), f) != NULL);
	ATF_REQUIRE_STREQ(buf, "ine one\n");
	RZ(fclose(f));

	/* In memory: no file, and no harm */
	ATF_REQUIRE((f = fmemopen(buf, 9, "r")) != NULL);
	ATF_REQUIRE_EQ(getc(f), 'i');
	ATF_REQUIRE_EQ(fflush(f), 0);
	ATF_REQUIRE_EQ(getc(f), 'n');
	RZ(fclose(f));
}

static void *
reader(void *arg)
{
	FILE *f = arg;

	(void)getc(f);
	return NULL;
}

ATF_TC(blocked_reader);
ATF_TC_HEAD(blocked_reader, tc)
{
	atf_tc_set_md_var(tc, "descr", "fflush(NULL) and exit(3) don't wait "
	    "for a thread that waits for input");
	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(blocked_reader, tc)
{
	pthread_t t;
	pid_t pid;
	int p[2];
	FILE *f;

	RL(pid = fork());
	if (pid == 0) {
		(void)alarm(10);
		if (pipe(p) == -1 || (f = fdopen(p[0], "r")) == NULL ||
		    pthread_create(&t, NULL, reader, f) != 0)
			_exit(1);
		(void)usleep(200000);
		if (fflush(NULL) != 0)
			_exit(2);
		exit(0);
	}
	waitfor(pid);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, flush);
	ATF_TP_ADD_TC(tp, pushback);
	ATF_TP_ADD_TC(tp, pushback_wide);
	ATF_TP_ADD_TC(tp, closing);
	ATF_TP_ADD_TC(tp, forked);
	ATF_TP_ADD_TC(tp, unseekable);
	ATF_TP_ADD_TC(tp, blocked_reader);
	return atf_no_error();
}
