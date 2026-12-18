/*	$NetBSD: t_fflush.c,v 1.2 2025/12/18 17:09:58 christos Exp $ */

/*-
 * Copyright (c) 2011 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Jukka Ruohonen.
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
#include <sys/cdefs.h>
__RCSID("$NetBSD: t_fflush.c,v 1.2 2025/12/18 17:09:58 christos Exp $");

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static const char *path = "fflush";

ATF_TC_WITH_CLEANUP(fflush_err);
ATF_TC_HEAD(fflush_err, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test errors from fflush(3)");
}

ATF_TC_BODY(fflush_err, tc)
{
	FILE *f;

	f = fopen(path, "w");

	ATF_REQUIRE(f != NULL);
	ATF_REQUIRE(fflush(NULL) == 0);	/* all files */
	ATF_REQUIRE(fflush(f) == 0); 	/* this file */
	ATF_REQUIRE(fclose(f) == 0);

	/* Should fail on closed fp's, but really undefined behavior */
	errno = 0;
	ATF_REQUIRE_ERRNO(EBADF, fflush(f) == EOF);

	(void)unlink(path);
}

ATF_TC_CLEANUP(fflush_err, tc)
{
	(void)unlink(path);
}

ATF_TC_WITH_CLEANUP(fflush_seek);
ATF_TC_HEAD(fflush_seek, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test file offsets with fflush(3)");
}

ATF_TC_BODY(fflush_seek, tc)
{
	char buf[12];
	int fd = -1;
	FILE *f;

	/*
	 * IEEE Std 1003.1-2008:
	 *
	 * "For a stream open for reading, if the file
	 *  is not already at EOF, and the file is one
	 *  capable of seeking, the file offset of the
	 *  underlying open file description shall be
	 *  adjusted so that the next operation on the
	 *  open file description deals with the byte
	 *  after the last one read from or written to
	 *  the stream being flushed."
	 */
	f = fopen(path, "w");
	ATF_REQUIRE(f != NULL);

	ATF_REQUIRE(fwrite("garbage", 1, 7, f) == 7);
	ATF_REQUIRE(fclose(f) == 0);

	f = fopen(path, "r+");
	ATF_REQUIRE(f != NULL);

	fd = fileno(f);
	ATF_REQUIRE(fd != -1);

	ATF_REQUIRE(fread(buf, 1, 3, f) == 3);
	ATF_REQUIRE(fflush(f) == 0);
	ATF_REQUIRE(fseek(f, 0, SEEK_CUR) == 0);

	/*
	 * Verify that the offsets are right and that
	 * a read operation resumes at the correct location.
	 */
	ATF_REQUIRE(ftell(f) == 3);
	ATF_REQUIRE(lseek(fd, 0, SEEK_CUR) == 3);
	ATF_REQUIRE(fgetc(f) == 'b');

	ATF_REQUIRE(fclose(f) == 0);
	ATF_REQUIRE(unlink(path) == 0);
}

ATF_TC_CLEANUP(fflush_seek, tc)
{
	(void)unlink(path);
}

ATF_TC(fflush_ro);
ATF_TC_HEAD(fflush_ro, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test fflush(3) with read-only file");
}

ATF_TC_BODY(fflush_ro, tc)
{
	FILE *f;
	char p;

	f = fopen("/dev/null", "r");
	ATF_REQUIRE(f != NULL);

	ATF_REQUIRE(fread(&p, 1, 1, f) == 0);
	ATF_REQUIRE(fflush(f) == 0);
	ATF_REQUIRE(fclose(f) == 0);
}

ATF_TC_WITH_CLEANUP(fpurge_err);
ATF_TC_HEAD(fpurge_err, tc)
{
	atf_tc_set_md_var(tc, "descr", "Test errors from fpurge(3)");
}

ATF_TC_BODY(fpurge_err, tc)
{
	FILE *f;

	f = fopen(path, "w");
	ATF_REQUIRE(f != NULL);
	ATF_REQUIRE(fclose(f) == 0);

	errno = 0;
	ATF_REQUIRE_ERRNO(EBADF, fpurge(f) == EOF);

	(void)unlink(path);
}

ATF_TC_CLEANUP(fpurge_err, tc)
{
	(void)unlink(path);
}
/* A thread that holds a stream until told to let go. */
static pthread_mutex_t hold_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t hold_cv = PTHREAD_COND_INITIALIZER;
static int hold_state;		/* 0 start, 1 held, 2 release */

static void *
hold_stream(void *arg)
{
	FILE *f = arg;

	flockfile(f);
	pthread_mutex_lock(&hold_mtx);
	hold_state = 1;
	pthread_cond_broadcast(&hold_cv);
	while (hold_state != 2)
		pthread_cond_wait(&hold_cv, &hold_mtx);
	pthread_mutex_unlock(&hold_mtx);
	funlockfile(f);
	return NULL;
}

static void
hold_start(pthread_t *t, FILE *f)
{

	hold_state = 0;
	ATF_REQUIRE(pthread_create(t, NULL, hold_stream, f) == 0);
	pthread_mutex_lock(&hold_mtx);
	while (hold_state != 1)
		pthread_cond_wait(&hold_cv, &hold_mtx);
	pthread_mutex_unlock(&hold_mtx);
}

static void
hold_end(pthread_t t)
{

	pthread_mutex_lock(&hold_mtx);
	hold_state = 2;
	pthread_cond_broadcast(&hold_cv);
	pthread_mutex_unlock(&hold_mtx);
	ATF_REQUIRE(pthread_join(t, NULL) == 0);
}

/* Output stream on a pipe whose read end does not block. */
static FILE *
pipe_stream(int *rfd, int mode)
{
	int fds[2];
	FILE *f;

	ATF_REQUIRE(pipe(fds) == 0);
	ATF_REQUIRE(fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
	ATF_REQUIRE((f = fdopen(fds[1], "w")) != NULL);
	ATF_REQUIRE(setvbuf(f, NULL, mode, BUFSIZ) == 0);
	*rfd = fds[0];
	return f;
}

/* What has reached the pipe so far. */
static void
pipe_contents(int rfd, char *buf, size_t len)
{
	ssize_t n;

	n = read(rfd, buf, len - 1);
	buf[n < 0 ? 0 : n] = '\0';
}

static void *
flush_all(void *arg)
{

	(void)fflush(NULL);
	return arg;
}

ATF_TC(fflush_null_locks);
ATF_TC_HEAD(fflush_null_locks, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "fflush(NULL) waits for a stream another thread holds");
}
ATF_TC_BODY(fflush_null_locks, tc)
{
	char got[64];
	struct timespec ts = { 0, 200 * 1000 * 1000 };
	pthread_t holder, flusher;
	FILE *f;
	int rfd;

	f = pipe_stream(&rfd, _IOFBF);
	ATF_REQUIRE(fputs("x", f) >= 0);
	hold_start(&holder, f);
	ATF_REQUIRE(pthread_create(&flusher, NULL, flush_all, NULL) == 0);
	nanosleep(&ts, NULL);
	pipe_contents(rfd, got, sizeof got);
	ATF_CHECK_STREQ_MSG(got, "",
	    "fflush(NULL) wrote a stream another thread holds");
	hold_end(holder);
	ATF_REQUIRE(pthread_join(flusher, NULL) == 0);
	pipe_contents(rfd, got, sizeof got);
	ATF_CHECK_STREQ(got, "x");
	fclose(f);
	close(rfd);
}

ATF_TC(read_flushes_line_buffered);
ATF_TC_HEAD(read_flushes_line_buffered, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "reading an unbuffered stream flushes line-buffered output, "
	    "skipping a stream another thread holds");
}
ATF_TC_BODY(read_flushes_line_buffered, tc)
{
	char got[64];
	pthread_t holder;
	FILE *f, *in;
	int fds[2], rfd;

	f = pipe_stream(&rfd, _IOLBF);
	ATF_REQUIRE(pipe(fds) == 0);
	ATF_REQUIRE(write(fds[1], "ab", 2) == 2);
	ATF_REQUIRE((in = fdopen(fds[0], "r")) != NULL);
	ATF_REQUIRE(setvbuf(in, NULL, _IONBF, 0) == 0);

	/* free stream: flushed before the read */
	ATF_REQUIRE(fputs("y", f) >= 0);
	ATF_REQUIRE_EQ(fgetc(in), 'a');
	pipe_contents(rfd, got, sizeof got);
	ATF_CHECK_STREQ(got, "y");

	/* held stream: left to its holder */
	ATF_REQUIRE(fputs("z", f) >= 0);
	hold_start(&holder, f);
	ATF_REQUIRE_EQ(fgetc(in), 'b');
	pipe_contents(rfd, got, sizeof got);
	ATF_CHECK_STREQ_MSG(got, "",
	    "a read flushed a stream another thread holds");
	hold_end(holder);

	fclose(f);
	fclose(in);
	close(fds[1]);
	close(rfd);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fflush_err);
	ATF_TP_ADD_TC(tp, fflush_seek);
	ATF_TP_ADD_TC(tp, fflush_ro);
	ATF_TP_ADD_TC(tp, fpurge_err);
	ATF_TP_ADD_TC(tp, fflush_null_locks);
	ATF_TP_ADD_TC(tp, read_flushes_line_buffered);

	return atf_no_error();
}
