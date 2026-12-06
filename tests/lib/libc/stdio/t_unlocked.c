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

#include <sys/cdefs.h>

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include <atf-c.h>

/*
 * Each check runs twice: through the <stdio.h> macro where there is one,
 * and through the library function, (name)(...), which a macro cannot
 * intercept.
 */

static int
failwrite(void *cookie, const char *buf, int len)
{

	errno = EIO;
	return -1;
}

ATF_TC(unlocked_rw);
ATF_TC_HEAD(unlocked_rw, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the _unlocked functions read, write and report like the "
	    "locked ones");
}
ATF_TC_BODY(unlocked_rw, tc)
{
	char buf[64];
	FILE *fp;

	ATF_REQUIRE((fp = tmpfile()) != NULL);
	flockfile(fp);
	ATF_CHECK_EQ(fwrite_unlocked("abc", 1, 3, fp), 3);
	ATF_CHECK_EQ((fwrite_unlocked)("def", 3, 1, fp), 1);
	ATF_CHECK(fputs_unlocked("gh", fp) >= 0);
	ATF_CHECK((fputs_unlocked)("ij", fp) >= 0);
	ATF_CHECK_EQ(fputc_unlocked('k', fp), 'k');
	ATF_CHECK_EQ((fputc_unlocked)('l', fp), 'l');
	ATF_CHECK_EQ(fflush_unlocked(fp), 0);
	ATF_CHECK_EQ(fileno_unlocked(fp), fileno(fp));
	ATF_CHECK_EQ((fileno_unlocked)(fp), fileno(fp));
	funlockfile(fp);

	rewind(fp);
	memset(buf, 0, sizeof(buf));
	flockfile(fp);
	ATF_CHECK_EQ(fread_unlocked(buf, 1, 4, fp), 4);
	ATF_CHECK_EQ((fread_unlocked)(buf + 4, 4, 1, fp), 1);
	ATF_CHECK_STREQ(buf, "abcdefgh");
	ATF_CHECK_EQ(fread_unlocked(buf + 8, 1, sizeof(buf) - 9, fp), 4);
	ATF_CHECK_STREQ(buf, "abcdefghijkl");
	ATF_CHECK(feof_unlocked(fp));
	ATF_CHECK((feof_unlocked)(fp));
	ATF_CHECK(!ferror_unlocked(fp));
	ATF_CHECK(!(ferror_unlocked)(fp));
	clearerr_unlocked(fp);
	ATF_CHECK(!feof_unlocked(fp));
	ATF_CHECK_EQ(fread_unlocked(buf, 1, 1, fp), 0);
	ATF_CHECK((feof_unlocked)(fp));
	(clearerr_unlocked)(fp);
	ATF_CHECK(!(feof_unlocked)(fp));
	funlockfile(fp);

	fclose(fp);

	/* A failed write sets the error indicator. */
	ATF_REQUIRE((fp = funopen(NULL, NULL, failwrite, NULL, NULL)) != NULL);
	ATF_REQUIRE(setvbuf(fp, NULL, _IONBF, 0) == 0);
	flockfile(fp);
	ATF_CHECK_EQ(fwrite_unlocked("x", 1, 1, fp), 0);
	ATF_CHECK(ferror_unlocked(fp));
	ATF_CHECK((ferror_unlocked)(fp));
	clearerr_unlocked(fp);
	ATF_CHECK(!ferror_unlocked(fp));
	funlockfile(fp);
	fclose(fp);
}

ATF_TC(unlocked_fflush_all);
ATF_TC_HEAD(unlocked_fflush_all, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "fflush_unlocked(NULL) flushes every stream");
}
ATF_TC_BODY(unlocked_fflush_all, tc)
{
	char buf[8];
	FILE *w, *r;

	ATF_REQUIRE((w = tmpfile()) != NULL);
	ATF_REQUIRE(fputs("data", w) >= 0);
	ATF_CHECK_EQ(fflush_unlocked(NULL), 0);
	ATF_REQUIRE((r = fdopen(dup(fileno(w)), "r")) != NULL);
	rewind(r);
	ATF_CHECK_EQ(fread(buf, 1, 4, r), 4);
	ATF_CHECK(memcmp(buf, "data", 4) == 0);
	fclose(r);
	fclose(w);
}

#define	NTHREADS	4
#define	NRECORDS	2000

static FILE *shared;

static void *
writer(void *arg)
{
	char a = (char)(uintptr_t)arg;
	char half[4];
	int i;

	memset(half, a, sizeof(half));
	for (i = 0; i < NRECORDS; i++) {
		/* One record in two writes, kept whole by the stream lock. */
		flockfile(shared);
		fwrite_unlocked(half, 1, sizeof(half), shared);
		fputc_unlocked(a, shared);
		fwrite_unlocked(half, 1, sizeof(half), shared);
		fputc_unlocked('\n', shared);
		funlockfile(shared);
	}
	return NULL;
}

ATF_TC(unlocked_threads);
ATF_TC_HEAD(unlocked_threads, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "records written with _unlocked calls under flockfile stay whole");
}
ATF_TC_BODY(unlocked_threads, tc)
{
	pthread_t t[NTHREADS];
	char line[32];
	int i, n;

	ATF_REQUIRE((shared = tmpfile()) != NULL);
	/* A small buffer forces flushes in the middle of records. */
	ATF_REQUIRE(setvbuf(shared, NULL, _IOFBF, 7) == 0);
	for (i = 0; i < NTHREADS; i++)
		ATF_REQUIRE(pthread_create(&t[i], NULL, writer,
		    (void *)(uintptr_t)('a' + i)) == 0);
	for (i = 0; i < NTHREADS; i++)
		ATF_REQUIRE(pthread_join(t[i], NULL) == 0);

	rewind(shared);
	n = 0;
	while (fgets(line, sizeof(line), shared) != NULL) {
		ATF_REQUIRE_EQ_MSG(strlen(line), 10, "line %d: %s", n, line);
		for (i = 1; i < 9; i++)
			ATF_REQUIRE_EQ_MSG(line[i], line[0], "line %d: %s",
			    n, line);
		n++;
	}
	ATF_CHECK_EQ(n, NTHREADS * NRECORDS);
	fclose(shared);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, unlocked_rw);
	ATF_TP_ADD_TC(tp, unlocked_fflush_all);
	ATF_TP_ADD_TC(tp, unlocked_threads);

	return atf_no_error();
}
