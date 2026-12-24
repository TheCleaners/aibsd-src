/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * What is synchronized on a file system with a log is there after a crash.
 * The crash is a copy of the image, made right after the call returns: it
 * has what was written to the disk and nothing of what is in memory.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/types.h>
#include <sys/mount.h>

#include <atf-c.h>
#include <err.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <ufs/ufs/ufsmount.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>

#include "h_macros.h"

#define	IMG	"disk.img"
#define	COPY	"crash.img"
#define	HOLEEND	300000

enum how {
	BY_FSYNC, BY_FDATASYNC, BY_RANGE_FILE, BY_RANGE_DATA, BY_O_SYNC, BY_O_DSYNC
};

static char data[4096];

static void
domount(const char *dev, const char *img, const char *dir)
{
	struct ufs_args args;

	memset(&args, 0, sizeof(args));
	args.fspec = __UNCONST(dev);
	RZ(rump_pub_etfs_register(dev, img, RUMP_ETFS_BLK));
	RL(rump_sys_mkdir(dir, 0777));
	RL(rump_sys_mount(MOUNT_FFS, dir, MNT_LOG, &args, sizeof(args)));
}

static void
dowrite(const char *path, int oflags, off_t off, size_t len, int how)
{
	int fd;

	if (how == BY_O_SYNC)
		oflags |= O_SYNC;
	if (how == BY_O_DSYNC)
		oflags |= O_DSYNC;
	RL(fd = rump_sys_open(path, O_RDWR | oflags, 0644));
	ATF_REQUIRE_EQ((ssize_t)len, rump_sys_pwrite(fd, data, len, off));
	switch (how) {
	case BY_FSYNC:
		RL(rump_sys_fsync(fd));
		break;
	case BY_FDATASYNC:
		RL(rump_sys_fdatasync(fd));
		break;
	case BY_RANGE_FILE:
		RL(rump_sys_fsync_range(fd, FFILESYNC, off, len));
		break;
	case BY_RANGE_DATA:
		RL(rump_sys_fsync_range(fd, FDATASYNC, off, len));
		break;
	}
	/* Not closed: that must not be needed. */
}

static void
check(const char *path, off_t off, size_t len)
{
	char buf[sizeof(data)];
	int fd;

	fd = rump_sys_open(path, O_RDONLY);
	if (fd == -1) {
		atf_tc_fail_nonfatal("%s is lost: %s", path, strerror(errno));
		return;
	}
	memset(buf, 0, sizeof(buf));
	ATF_CHECK_EQ_MSG((ssize_t)len, rump_sys_pread(fd, buf, len, off),
	    "%s is too short", path);
	ATF_CHECK_MSG(memcmp(buf, data, len) == 0, "%s: wrong data", path);
	RL(rump_sys_close(fd));
}

static void
crash(int how)
{

	memset(data, 'x', sizeof(data));
	RZ(system("newfs -q user -q group -O2 -F -s 32m " IMG " >/dev/null"));
	RZ(rump_init());
	domount("/disk", IMG, "/mnt");

	/* Two files that are safely there. */
	dowrite("/mnt/grown", O_CREAT, 0, 1000, BY_FSYNC);
	dowrite("/mnt/hole", O_CREAT, HOLEEND, 1000, BY_FSYNC);
	rump_sys_sync();
	rump_sys_sync();

	/* A new file, more in the same fragment, and a hole filled. */
	dowrite("/mnt/new", O_CREAT | O_EXCL, 0, sizeof(data), how);
	RZ(system("cp " IMG " new-" COPY));
	dowrite("/mnt/grown", 0, 1000, 100, how);
	RZ(system("cp " IMG " grown-" COPY));
	dowrite("/mnt/hole", 0, 65536, sizeof(data), how);
	RZ(system("cp " IMG " hole-" COPY));

	domount("/newdisk", "new-" COPY, "/newmnt");
	check("/newmnt/new", 0, sizeof(data));
	domount("/growndisk", "grown-" COPY, "/grownmnt");
	check("/grownmnt/grown", 0, 1100);
	domount("/holedisk", "hole-" COPY, "/holemnt");
	check("/holemnt/hole", 65536, sizeof(data));
}

#define	CRASH_TC(name, how, what)					\
ATF_TC(name);								\
ATF_TC_HEAD(name, tc)							\
{									\
	atf_tc_set_md_var(tc, "descr",					\
	    "Data is there after a crash that follows " what);		\
}									\
ATF_TC_BODY(name, tc)							\
{									\
	crash(how);							\
}

CRASH_TC(fsync, BY_FSYNC, "fsync(2)")
CRASH_TC(fdatasync, BY_FDATASYNC, "fdatasync(2)")
CRASH_TC(fsync_range_file, BY_RANGE_FILE, "fsync_range(2) with FFILESYNC")
CRASH_TC(fsync_range_data, BY_RANGE_DATA, "fsync_range(2) with FDATASYNC")
CRASH_TC(o_sync, BY_O_SYNC, "a write with O_SYNC")
CRASH_TC(o_dsync, BY_O_DSYNC, "a write with O_DSYNC")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fsync);
	ATF_TP_ADD_TC(tp, fdatasync);
	ATF_TP_ADD_TC(tp, fsync_range_file);
	ATF_TP_ADD_TC(tp, fsync_range_data);
	ATF_TP_ADD_TC(tp, o_sync);
	ATF_TP_ADD_TC(tp, o_dsync);

	return atf_no_error();
}
