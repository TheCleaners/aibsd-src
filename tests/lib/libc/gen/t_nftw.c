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
 * nftw(3) across a mount point: FTW_MOUNT reports only files on the
 * starting device, FTW_XDEV also reports the directory on the other
 * device but does not enter it, and with neither flag everything is
 * walked.  Each in pre-order and with FTW_DEPTH.
 */

#include <sys/stat.h>

#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#define	TOP	"top"
#define	MNT	TOP "/mnt"

static int seen_mnt, seen_inner, seen_file;

static int
visit(const char *path, const struct stat *st, int flag, struct FTW *f)
{
	if (strcmp(path, MNT) == 0)
		seen_mnt++;
	else if (strcmp(path, MNT "/inner") == 0)
		seen_inner++;
	else if (strcmp(path, TOP "/file") == 0)
		seen_file++;
	return 0;
}

static void
walk(int flags, int mnt, int inner)
{
	seen_mnt = seen_inner = seen_file = 0;
	ATF_REQUIRE(nftw(TOP, visit, 8, flags) == 0);
	ATF_CHECK_EQ_MSG(seen_file, 1, "flags %#x: file %d", flags, seen_file);
	ATF_CHECK_EQ_MSG(seen_mnt, mnt, "flags %#x: mount point seen %d, "
	    "want %d", flags, seen_mnt, mnt);
	ATF_CHECK_EQ_MSG(seen_inner, inner, "flags %#x: inner seen %d, "
	    "want %d", flags, seen_inner, inner);
}

ATF_TC_WITH_CLEANUP(mount_point);
ATF_TC_HEAD(mount_point, tc)
{
	atf_tc_set_md_var(tc, "descr", "nftw FTW_MOUNT and FTW_XDEV at a "
	    "mount point");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "require.progs", "mount_tmpfs umount");
}

ATF_TC_BODY(mount_point, tc)
{
	int fd;

	ATF_REQUIRE(mkdir(TOP, 0755) == 0);
	ATF_REQUIRE(mkdir(MNT, 0755) == 0);
	fd = open(TOP "/file", O_CREAT | O_WRONLY, 0644);
	ATF_REQUIRE(fd != -1);
	(void)close(fd);
	ATF_REQUIRE(system("mount_tmpfs tmpfs " MNT) == 0);
	fd = open(MNT "/inner", O_CREAT | O_WRONLY, 0644);
	ATF_REQUIRE(fd != -1);
	(void)close(fd);

	walk(0, 1, 1);
	walk(FTW_DEPTH, 1, 1);
	walk(FTW_PHYS, 1, 1);
	walk(FTW_XDEV, 1, 0);
	walk(FTW_XDEV | FTW_DEPTH, 1, 0);
	walk(FTW_MOUNT, 0, 0);
	walk(FTW_MOUNT | FTW_DEPTH, 0, 0);
	walk(FTW_MOUNT | FTW_XDEV, 0, 0);
}

ATF_TC_CLEANUP(mount_point, tc)
{
	(void)system("umount -f " MNT " >/dev/null 2>&1");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, mount_point);

	return atf_no_error();
}
