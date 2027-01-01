/*	$NetBSD$	*/

/*-
 * Copyright (c) 2027 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A "-o union" mount shows the names of the layer below it.  A call that
 * creates a name has to see them too: it must not make a second object that
 * hides the first.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/types.h>
#include <sys/mount.h>
#include <sys/stat.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>

#include <fs/tmpfs/tmpfs_args.h>

#include <unistd.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>

#include "h_macros.h"

static void
mounttmpfs(const char *path, int flags)
{
	struct tmpfs_args args;

	memset(&args, 0, sizeof(args));
	args.ta_version = TMPFS_ARGS_VERSION;
	args.ta_root_mode = 0755;
	RL(rump_sys_mount(MOUNT_TMPFS, path, flags, &args, sizeof(args)));
}

static void
mkfile(const char *path, const char *text)
{
	int fd;

	RL(fd = rump_sys_open(path, O_WRONLY | O_CREAT | O_EXCL, 0644));
	RL(rump_sys_write(fd, text, strlen(text)));
	RL(rump_sys_close(fd));
}

static void
checktext(const char *path, const char *text)
{
	char buf[64];
	ssize_t n;
	int fd;

	RL(fd = rump_sys_open(path, O_RDONLY));
	RL(n = rump_sys_read(fd, buf, sizeof(buf) - 1));
	buf[n] = '\0';
	RL(rump_sys_close(fd));
	ATF_CHECK_STREQ(buf, text);
}

static void
writefile(const char *path, int flags, const char *text)
{
	int fd;

	RL(fd = rump_sys_open(path, O_WRONLY | O_CREAT | flags, 0644));
	RL(rump_sys_write(fd, text, strlen(text)));
	RL(rump_sys_close(fd));
}

static int
exists(const char *path)
{
	struct stat st;

	return rump_sys_lstat(path, &st) == 0;
}

#define EXPECT(e, call)							\
	ATF_CHECK_ERRNO((e), (call) == -1)

/* The layer below: a directory, a file, and a mounted file system. */
static void
setup(void)
{
	RZ(rump_init());
	RL(rump_sys_mkdir("/d", 0755));
	mounttmpfs("/d", 0);
	RL(rump_sys_mkdir("/d/sub", 0755));
	mkfile("/d/sub/inside", "x");
	mkfile("/d/file", "lower");
	RL(rump_sys_mkdir("/d/mnt", 0755));
	mounttmpfs("/d/mnt", 0);
	mkfile("/d/mnt/inside", "x");
}

static void
check_refused(void)
{
	EXPECT(EEXIST, rump_sys_mkdir("/d/sub", 0755));
	EXPECT(EEXIST, rump_sys_mkdir("/d/mnt", 0755));
	EXPECT(EEXIST, rump_sys_mkdir("/d/file", 0755));
	EXPECT(EEXIST, rump_sys_symlink("x", "/d/file"));
	EXPECT(EEXIST, rump_sys_mkfifo("/d/file", 0644));
	EXPECT(EEXIST, rump_sys_link("/d/sub/inside", "/d/file"));
	EXPECT(EEXIST, rump_sys_open("/d/file", O_WRONLY | O_CREAT | O_EXCL,
	    0644));

	ATF_CHECK(exists("/d/sub/inside"));
	ATF_CHECK(exists("/d/mnt/inside"));
	checktext("/d/file", "lower");
}

ATF_TC(refused);
ATF_TC_HEAD(refused, tc)
{
	atf_tc_set_md_var(tc, "descr", "a name in the layer below cannot be "
	    "made again");
}
ATF_TC_BODY(refused, tc)
{
	setup();
	mounttmpfs("/d", MNT_UNION);
	check_refused();
}

ATF_TC(two_unions);
ATF_TC_HEAD(two_unions, tc)
{
	atf_tc_set_md_var(tc, "descr", "the same, two union mounts deep");
}
ATF_TC_BODY(two_unions, tc)
{
	setup();
	mounttmpfs("/d", MNT_UNION);
	mounttmpfs("/d", MNT_UNION);
	check_refused();
}

ATF_TC(creat_opens_below);
ATF_TC_HEAD(creat_opens_below, tc)
{
	atf_tc_set_md_var(tc, "descr", "O_CREAT opens the file below, new "
	    "names are made above");
}
ATF_TC_BODY(creat_opens_below, tc)
{
	int fd;

	setup();
	mounttmpfs("/d", MNT_UNION);

	RL(fd = rump_sys_open("/d/file", O_WRONLY | O_CREAT | O_APPEND, 0644));
	RL(rump_sys_write(fd, " more", 5));
	RL(rump_sys_close(fd));

	mkfile("/d/new", "x");
	RL(rump_sys_mkdir("/d/newdir", 0755));

	RL(rump_sys_unmount("/d", 0));
	checktext("/d/file", "lower more");
	ATF_CHECK(!exists("/d/new"));
	ATF_CHECK(!exists("/d/newdir"));
}

ATF_TC(rename_hides);
ATF_TC_HEAD(rename_hides, tc)
{
	atf_tc_set_md_var(tc, "descr", "rename onto a name below replaces it "
	    "in the view and leaves the layer below alone");
}
ATF_TC_BODY(rename_hides, tc)
{
	setup();
	mounttmpfs("/d", MNT_UNION);

	mkfile("/d/new", "upper");
	RL(rump_sys_rename("/d/new", "/d/file"));
	checktext("/d/file", "upper");

	RL(rump_sys_unmount("/d", 0));
	checktext("/d/file", "lower");
}

/* Nothing of the above changes for a caller that may not write there. */
ATF_TC(unprivileged);
ATF_TC_HEAD(unprivileged, tc)
{
	atf_tc_set_md_var(tc, "descr", "the names below are seen by a caller "
	    "that may not write to the directory above");
}
ATF_TC_BODY(unprivileged, tc)
{
	int fd;

	setup();
	RL(rump_sys_chmod("/d/file", 0666));
	mounttmpfs("/d", MNT_UNION);

	RZ(rump_pub_lwproc_rfork(RUMP_RFCFDG));
	RL(rump_sys_seteuid(32767));

	RL(fd = rump_sys_open("/d/file", O_WRONLY | O_CREAT | O_APPEND, 0644));
	RL(rump_sys_write(fd, " more", 5));
	RL(rump_sys_close(fd));
	checktext("/d/file", "lower more");
	EXPECT(EEXIST, rump_sys_mkdir("/d/sub", 0755));
	EXPECT(EEXIST, rump_sys_symlink("x", "/d/file"));
	EXPECT(EACCES, rump_sys_mkdir("/d/new", 0755));
	EXPECT(EACCES, rump_sys_open("/d/new", O_WRONLY | O_CREAT, 0644));
}

ATF_TC(readonly_above);
ATF_TC_HEAD(readonly_above, tc)
{
	atf_tc_set_md_var(tc, "descr", "a read-only union mount still opens "
	    "what can be written below it");
}
ATF_TC_BODY(readonly_above, tc)
{
	int fd;

	setup();
	mounttmpfs("/d", MNT_UNION | MNT_RDONLY);

	RL(fd = rump_sys_open("/d/file", O_WRONLY | O_CREAT | O_APPEND, 0644));
	RL(rump_sys_write(fd, " more", 5));
	RL(rump_sys_close(fd));
	checktext("/d/file", "lower more");
	EXPECT(EEXIST, rump_sys_mkdir("/d/sub", 0755));
	EXPECT(EROFS, rump_sys_mkdir("/d/new", 0755));
}

/*
 * Over a layer that cannot be written, a union mount is what makes its
 * files writable: a file is made above, as install media expect.  Calls
 * that never write what exists still see it.
 */
ATF_TC(readonly_below);
ATF_TC_HEAD(readonly_below, tc)
{
	atf_tc_set_md_var(tc, "descr", "over a read-only layer a file that "
	    "exists is made anew above");
}
ATF_TC_BODY(readonly_below, tc)
{
	struct tmpfs_args args;

	setup();
	mkfile("/d/log", "old");
	memset(&args, 0, sizeof(args));
	args.ta_version = TMPFS_ARGS_VERSION;
	args.ta_root_mode = 0755;
	RL(rump_sys_mount(MOUNT_TMPFS, "/d", MNT_UPDATE | MNT_RDONLY, &args,
	    sizeof(args)));
	mounttmpfs("/d", MNT_UNION);

	EXPECT(EEXIST, rump_sys_mkdir("/d/sub", 0755));
	EXPECT(EEXIST, rump_sys_open("/d/file", O_WRONLY | O_CREAT | O_EXCL,
	    0644));
	EXPECT(EISDIR, rump_sys_open("/d/sub", O_WRONLY | O_CREAT, 0644));
	writefile("/d/file", O_TRUNC, "new");
	writefile("/d/log", O_APPEND, "added");
	checktext("/d/file", "new");
	checktext("/d/log", "added");

	RL(rump_sys_unmount("/d", 0));
	checktext("/d/file", "lower");
	checktext("/d/log", "old");
}

/* rename(2) replaces, but only what it could replace in one directory. */
ATF_TC(rename_types);
ATF_TC_HEAD(rename_types, tc)
{
	atf_tc_set_md_var(tc, "descr", "rename does not put a file over a "
	    "directory or a mount point below, nor a directory over a file");
}
ATF_TC_BODY(rename_types, tc)
{
	setup();
	mounttmpfs("/d", MNT_UNION);

	mkfile("/d/new", "upper");
	RL(rump_sys_mkdir("/d/newdir", 0755));

	EXPECT(EISDIR, rump_sys_rename("/d/new", "/d/sub"));
	EXPECT(EISDIR, rump_sys_rename("/d/new", "/d/mnt"));
	EXPECT(ENOTDIR, rump_sys_rename("/d/newdir", "/d/file"));
	EXPECT(ENOTEMPTY, rump_sys_rename("/d/newdir", "/d/sub"));
	EXPECT(EBUSY, rump_sys_rename("/d/newdir", "/d/mnt"));

	ATF_CHECK(exists("/d/new"));
	ATF_CHECK(exists("/d/newdir"));
	ATF_CHECK(exists("/d/sub/inside"));
	ATF_CHECK(exists("/d/mnt/inside"));
	checktext("/d/file", "lower");
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, refused);
	ATF_TP_ADD_TC(tp, two_unions);
	ATF_TP_ADD_TC(tp, creat_opens_below);
	ATF_TP_ADD_TC(tp, rename_hides);
	ATF_TP_ADD_TC(tp, unprivileged);
	ATF_TP_ADD_TC(tp, readonly_above);
	ATF_TP_ADD_TC(tp, readonly_below);
	ATF_TP_ADD_TC(tp, rename_types);

	return atf_no_error();
}
