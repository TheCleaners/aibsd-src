/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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

/*
 * lseek(2) SEEK_DATA and SEEK_HOLE (POSIX.1-2024).
 */

#include <sys/mman.h>
#include <sys/stat.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char path[] = "seekhole";

static int
mkfile(off_t datalen, off_t size)
{
	char buf[4096];
	int fd;

	memset(buf, 'x', sizeof(buf));
	ATF_REQUIRE((fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600)) != -1);
	for (off_t o = 0; o < datalen; o += sizeof(buf))
		ATF_REQUIRE(write(fd, buf, sizeof(buf)) == sizeof(buf));
	ATF_REQUIRE(ftruncate(fd, size) == 0);
	return fd;
}

ATF_TC(seek_data_hole);
ATF_TC_HEAD(seek_data_hole, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "SEEK_DATA and SEEK_HOLE on a file without holes");
}
ATF_TC_BODY(seek_data_hole, tc)
{
	int fd = mkfile(16384, 16384);

	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_DATA), 0);
	ATF_REQUIRE_EQ(lseek(fd, 100, SEEK_DATA), 100);
	/* the offset moved */
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 100);
	/* the virtual hole at the end of the file */
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_HOLE), 16384);
	ATF_REQUIRE_EQ(lseek(fd, 16383, SEEK_HOLE), 16384);
	ATF_REQUIRE_EQ(lseek(fd, 16383, SEEK_DATA), 16383);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(seek_data_hole_sparse);
ATF_TC_HEAD(seek_data_hole_sparse, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "SEEK_DATA and SEEK_HOLE on a file with a hole at its end");
}
ATF_TC_BODY(seek_data_hole_sparse, tc)
{
	const off_t size = 1 << 20;
	int fd = mkfile(4096, size);
	off_t hole, data;

	/* Whatever the file system knows of holes, within bounds. */
	hole = lseek(fd, 0, SEEK_HOLE);
	ATF_REQUIRE(hole >= 4096 && hole <= size);
	data = lseek(fd, 0, SEEK_DATA);
	ATF_REQUIRE_EQ(data, 0);
	data = lseek(fd, 8192, SEEK_DATA);
	ATF_REQUIRE_MSG(data == -1 ? errno == ENXIO : data >= 8192 &&
	    data < size, "SEEK_DATA from 8192 gave %jd", (intmax_t)data);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(seek_data_hole_errors);
ATF_TC_HEAD(seek_data_hole_errors, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "SEEK_DATA and SEEK_HOLE errors: ENXIO at or past the end, "
	    "ESPIPE on a pipe, offset unchanged on error");
}
ATF_TC_BODY(seek_data_hole_errors, tc)
{
	int fd = mkfile(4096, 4096), p[2];

	ATF_REQUIRE_EQ(lseek(fd, 10, SEEK_SET), 10);
	ATF_REQUIRE_ERRNO(ENXIO, lseek(fd, 4096, SEEK_DATA) == -1);
	ATF_REQUIRE_ERRNO(ENXIO, lseek(fd, 4096, SEEK_HOLE) == -1);
	ATF_REQUIRE_ERRNO(ENXIO, lseek(fd, 1 << 20, SEEK_DATA) == -1);
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), 10);
	ATF_REQUIRE_ERRNO(EINVAL, lseek(fd, 0, 5) == -1);
	ATF_REQUIRE(close(fd) == 0);

	/* an empty file has no data at all */
	fd = mkfile(0, 0);
	ATF_REQUIRE_ERRNO(ENXIO, lseek(fd, 0, SEEK_DATA) == -1);
	ATF_REQUIRE_ERRNO(ENXIO, lseek(fd, 0, SEEK_HOLE) == -1);
	/* before the start: no data, the hole at the end is at 0 */
	ATF_REQUIRE_ERRNO(ENXIO, lseek(fd, -1, SEEK_DATA) == -1);
	ATF_REQUIRE_EQ(lseek(fd, -1, SEEK_HOLE), 0);
	ATF_REQUIRE(close(fd) == 0);

	ATF_REQUIRE(pipe(p) == 0);
	ATF_REQUIRE_ERRNO(ESPIPE, lseek(p[0], 0, SEEK_DATA) == -1);
	ATF_REQUIRE_ERRNO(ESPIPE, lseek(p[0], 0, SEEK_HOLE) == -1);
}

ATF_TC(seek_data_hole_negative);
ATF_TC_HEAD(seek_data_hole_negative, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "an offset before the start finds the first data and the first "
	    "hole: POSIX wants the smallest such location not less than "
	    "offset, and ENXIO only at or past the end");
}
ATF_TC_BODY(seek_data_hole_negative, tc)
{
	int fd = mkfile(4096, 4096);

	ATF_REQUIRE_EQ(lseek(fd, -1, SEEK_DATA), 0);
	ATF_REQUIRE_EQ(lseek(fd, -1000, SEEK_HOLE), 4096);
	ATF_REQUIRE(close(fd) == 0);
}

ATF_TC(seek_data_hole_memfd);
ATF_TC_HEAD(seek_data_hole_memfd, tc)
{
	atf_tc_set_md_var(tc, "descr", "SEEK_DATA and SEEK_HOLE on a memfd");
}
ATF_TC_BODY(seek_data_hole_memfd, tc)
{
	int fd;

	ATF_REQUIRE((fd = memfd_create("seekhole", 0)) != -1);
	ATF_REQUIRE_ERRNO(ENXIO, lseek(fd, 0, SEEK_DATA) == -1);
	/*
	 * Written bytes are data.  Whether the untouched rest is data or a
	 * hole is the implementation's choice; either way SEEK_DATA finds
	 * no data before what was written and SEEK_HOLE stops at the end
	 * at the latest.
	 */
	ATF_REQUIRE(pwrite(fd, "data", 4, 100) == 4);
	ATF_REQUIRE(ftruncate(fd, 8192) == 0);
	off_t d = lseek(fd, 0, SEEK_DATA);
	ATF_CHECK_MSG(d >= 0 && d <= 100, "SEEK_DATA from 0: %jd",
	    (intmax_t)d);
	ATF_REQUIRE_EQ(lseek(fd, 100, SEEK_DATA), 100);
	off_t h = lseek(fd, 100, SEEK_HOLE);
	ATF_CHECK_MSG(h >= 104 && h <= 8192, "SEEK_HOLE from 100: %jd",
	    (intmax_t)h);
	ATF_REQUIRE_ERRNO(ENXIO, lseek(fd, 8192, SEEK_HOLE) == -1);
	/* A failed seek leaves the offset where the last good one put it. */
	ATF_REQUIRE_EQ(lseek(fd, 0, SEEK_CUR), h);
	ATF_REQUIRE(close(fd) == 0);
}

/*
 * POSIX lseek()/fseeko(): "[EOVERFLOW] The resulting file offset would
 * be a value which cannot be represented correctly in an object of
 * type off_t."  Not clamped to the largest offset.
 */
ATF_TC(seek_eoverflow);
ATF_TC_HEAD(seek_eoverflow, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "lseek and fseeko past the largest off_t fail with EOVERFLOW");
}
ATF_TC_BODY(seek_eoverflow, tc)
{
	const off_t max = INT64_MAX;
	FILE *fp;
	int fd;

	ATF_REQUIRE((fd = open("f", O_RDWR | O_CREAT, 0600)) != -1);
	ATF_REQUIRE(write(fd, "abc", 3) == 3);

	errno = 0;
	ATF_CHECK_EQ(lseek(fd, max, SEEK_END), -1);
	ATF_CHECK_EQ(errno, EOVERFLOW);
	ATF_CHECK_EQ(lseek(fd, 0, SEEK_CUR), 3);
	errno = 0;
	ATF_CHECK_EQ(lseek(fd, max, SEEK_CUR), -1);
	ATF_CHECK_EQ(errno, EOVERFLOW);
	ATF_CHECK_EQ(lseek(fd, max - 3, SEEK_END), max);

	ATF_REQUIRE(lseek(fd, 0, SEEK_SET) == 0);
	ATF_REQUIRE((fp = fdopen(fd, "r")) != NULL);
	ATF_REQUIRE(fgetc(fp) == 'a');
	errno = 0;
	ATF_CHECK_EQ(fseeko(fp, max, SEEK_CUR), -1);
	ATF_CHECK_EQ(errno, EOVERFLOW);
	errno = 0;
	ATF_CHECK_EQ(fseeko(fp, max, SEEK_END), -1);
	ATF_CHECK_EQ(errno, EOVERFLOW);
	ATF_CHECK_EQ(fgetc(fp), 'b');
	fclose(fp);
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, seek_data_hole);
	ATF_TP_ADD_TC(tp, seek_data_hole_sparse);
	ATF_TP_ADD_TC(tp, seek_data_hole_errors);
	ATF_TP_ADD_TC(tp, seek_data_hole_negative);
	ATF_TP_ADD_TC(tp, seek_data_hole_memfd);
	ATF_TP_ADD_TC(tp, seek_eoverflow);

	return atf_no_error();
}
