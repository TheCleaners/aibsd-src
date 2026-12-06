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
#include <sys/stat.h>

#include <dirent.h>
#include <fcntl.h>

#include <atf-c.h>

ATF_TC(dirfd_function);
ATF_TC_HEAD(dirfd_function, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "dirfd is a function returning the stream's descriptor");
}
ATF_TC_BODY(dirfd_function, tc)
{
	int (*fn)(DIR *) = dirfd;
	struct stat st1, st2;
	DIR *d;
	int fd;

	ATF_REQUIRE((d = opendir(".")) != NULL);
	fd = (dirfd)(d);		/* the function, not a macro */
	ATF_REQUIRE(fd >= 0);
	ATF_CHECK_EQ(fn(d), fd);
	ATF_CHECK_EQ(dirfd(d), fd);
	ATF_REQUIRE(fstat(fd, &st1) == 0);
	ATF_REQUIRE(stat(".", &st2) == 0);
	ATF_CHECK(S_ISDIR(st1.st_mode));
	ATF_CHECK_EQ(st1.st_ino, st2.st_ino);
	ATF_CHECK_EQ(st1.st_dev, st2.st_dev);
	ATF_REQUIRE(closedir(d) == 0);
}

ATF_TC(dirfd_fdopendir);
ATF_TC_HEAD(dirfd_fdopendir, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "dirfd returns the descriptor given to fdopendir");
}
ATF_TC_BODY(dirfd_fdopendir, tc)
{
	DIR *d;
	int fd;

	ATF_REQUIRE((fd = open(".", O_RDONLY | O_DIRECTORY)) >= 0);
	ATF_REQUIRE((d = fdopendir(fd)) != NULL);
	ATF_CHECK_EQ((dirfd)(d), fd);
	ATF_REQUIRE(closedir(d) == 0);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, dirfd_function);
	ATF_TP_ADD_TC(tp, dirfd_fdopendir);

	return atf_no_error();
}
