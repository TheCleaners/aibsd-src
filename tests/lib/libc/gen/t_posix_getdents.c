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

#include <sys/stat.h>
#include <sys/statvfs.h>

#include <atf-c.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdalign.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define	NFILES	40

static int
mkdir_with_files(void)
{
	char name[64];
	int fd, i;

	ATF_REQUIRE(mkdir("d", 0755) == 0);
	ATF_REQUIRE(mkdir("d/sub", 0755) == 0);
	ATF_REQUIRE(symlink("nowhere", "d/link") == 0);
	for (i = 0; i < NFILES; i++) {
		/* names of many lengths, up to a long one */
		(void)snprintf(name, sizeof(name), "d/f%0*d", 1 + i % 50, i);
		fd = open(name, O_CREAT | O_WRONLY, 0644);
		ATF_REQUIRE(fd != -1);
		(void)close(fd);
	}
	fd = open("d", O_RDONLY | O_DIRECTORY);
	ATF_REQUIRE(fd != -1);
	return fd;
}

/* Reads the whole directory with nbyte-sized calls; checks each entry. */
static int
read_all(int fd, size_t nbyte)
{
	struct posix_dent *d;
	struct stat st;
	char *buf, *p, path[600];
	int count = 0, dots = 0, dotdots = 0;
	ssize_t n;

	buf = malloc(nbyte);
	ATF_REQUIRE(buf != NULL);
	ATF_REQUIRE(lseek(fd, 0, SEEK_SET) == 0);
	while ((n = posix_getdents(fd, buf, nbyte, 0)) > 0) {
		ATF_REQUIRE((size_t)n <= nbyte);
		for (p = buf; p < buf + n; p += d->d_reclen) {
			d = (struct posix_dent *)(void *)p;
			ATF_REQUIRE_MSG(((uintptr_t)p %
			    alignof(struct posix_dent)) == 0, "misaligned");
			ATF_REQUIRE(d->d_reclen > 0);
			ATF_REQUIRE(p + d->d_reclen <= buf + n);
			ATF_REQUIRE(d->d_name[0] != '\0');
			if (strcmp(d->d_name, ".") == 0)
				dots++;
			else if (strcmp(d->d_name, "..") == 0)
				dotdots++;
			else
				count++;
			(void)snprintf(path, sizeof(path), "d/%s", d->d_name);
			ATF_REQUIRE(lstat(path, &st) == 0);
			if (strcmp(d->d_name, "..") != 0)
				ATF_CHECK_EQ_MSG(d->d_ino, st.st_ino, "%s",
				    d->d_name);
			if (d->d_type != DT_UNKNOWN)
				ATF_CHECK_EQ_MSG(d->d_type,
				    IFTODT(st.st_mode), "%s", d->d_name);
		}
		ATF_REQUIRE(p == buf + n);
	}
	ATF_REQUIRE_MSG(n == 0, "posix_getdents: %s", strerror(errno));
	ATF_CHECK_EQ(dots, 1);
	ATF_CHECK_EQ(dotdots, 1);
	free(buf);
	return count;
}

ATF_TC_WITHOUT_HEAD(read);
ATF_TC_BODY(read, tc)
{
	int fd = mkdir_with_files();

	ATF_CHECK_EQ(read_all(fd, 64 * 1024), NFILES + 2);
	/* one entry at a time where the file system allows it */
	ATF_CHECK_EQ(read_all(fd, sizeof(struct posix_dent) + 256),
	    NFILES + 2);
	ATF_CHECK_EQ(read_all(fd, 4096), NFILES + 2);
	(void)close(fd);
}

ATF_TC_WITHOUT_HEAD(errors);
ATF_TC_BODY(errors, tc)
{
	char buf[4096];
	int fd = mkdir_with_files(), ffd;

	errno = 0;
	ATF_CHECK(posix_getdents(fd, buf, sizeof(buf), 1) == -1 &&
	    errno == EINVAL);
	errno = 0;
	ATF_CHECK(posix_getdents(-1, buf, sizeof(buf), 0) == -1 &&
	    errno == EBADF);
	ffd = open("d/f0", O_RDONLY);
	ATF_REQUIRE(ffd != -1);
	errno = 0;
	ATF_CHECK(posix_getdents(ffd, buf, sizeof(buf), 0) == -1 &&
	    errno == ENOTDIR);
	(void)close(ffd);

	/* a buffer too small for the next entry: EINVAL, never "end" */
	ATF_REQUIRE(lseek(fd, 0, SEEK_SET) == 0);
	errno = 0;
	ATF_CHECK_MSG(posix_getdents(fd, buf, 8, 0) == -1 && errno == EINVAL,
	    "errno %d", errno);
	errno = 0;
	ATF_CHECK(posix_getdents(fd, buf, 0, 0) == -1 && errno == EINVAL);
	/* and the directory still reads from the start */
	ATF_CHECK(posix_getdents(fd, buf, sizeof(buf), 0) > 0);
	(void)close(fd);
}

ATF_TC_WITHOUT_HEAD(offsets);
ATF_TC_BODY(offsets, tc)
{
	char a[4096], b[4096];
	struct statvfs sv;
	ssize_t n1, n2;
	off_t mid, end;
	int fd = mkdir_with_files();

	ATF_REQUIRE(fstatvfs(fd, &sv) == 0);
	if (strcmp(sv.f_fstypename, "nfs") == 0)
		atf_tc_skip("NFS directory offsets are raw server cookies");

	/* read a little, remember the offset, read on, come back */
	n1 = posix_getdents(fd, a, 600, 0);
	ATF_REQUIRE(n1 > 0);
	mid = lseek(fd, 0, SEEK_CUR);
	ATF_REQUIRE(mid > 0);
	n1 = posix_getdents(fd, a, sizeof(a), 0);
	ATF_REQUIRE(n1 > 0);
	while (posix_getdents(fd, b, sizeof(b), 0) > 0)
		continue;
	end = lseek(fd, 0, SEEK_CUR);
	ATF_CHECK(posix_getdents(fd, b, sizeof(b), 0) == 0);
	ATF_REQUIRE(lseek(fd, mid, SEEK_SET) == mid);
	n2 = posix_getdents(fd, b, sizeof(b), 0);
	ATF_REQUIRE(n2 > 0);
	ATF_CHECK_STREQ(((struct posix_dent *)(void *)a)->d_name,
	    ((struct posix_dent *)(void *)b)->d_name);
	ATF_REQUIRE(lseek(fd, end, SEEK_SET) == end);
	ATF_CHECK(posix_getdents(fd, b, sizeof(b), 0) == 0);

	/*
	 * An offset lseek() never returned is unspecified; where it is
	 * an error, the error is ENOENT whatever the buffer size.
	 */
	ATF_REQUIRE(lseek(fd, (off_t)1 << 40, SEEK_SET) == (off_t)1 << 40);
	errno = 0;
	n1 = posix_getdents(fd, b, sizeof(b), 0);
	ATF_CHECK_MSG(n1 >= 0 || errno == ENOENT, "errno %d", errno);
	ATF_REQUIRE(lseek(fd, (off_t)1 << 40, SEEK_SET) == (off_t)1 << 40);
	errno = 0;
	n2 = posix_getdents(fd, b, 8, 0);
	ATF_CHECK_MSG(n2 >= 0 || errno == ENOENT, "small: errno %d", errno);
	ATF_CHECK_MSG((n1 == -1) == (n2 == -1), "%zd vs %zd", n1, n2);
	(void)close(fd);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, read);
	ATF_TP_ADD_TC(tp, errors);
	ATF_TP_ADD_TC(tp, offsets);
	return atf_no_error();
}
