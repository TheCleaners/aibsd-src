/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Write errors under a file system with a log.
 *
 * The rump kernel's block device hands its I/O to rumpuser_bio().  The
 * one here replaces that of librumpuser, knows from the superblock where
 * the log is, and fails chosen writes.  A crash is a copy of the image.
 *
 * What must hold, whatever fails: a file whose fsync(2) returned 0 is
 * there, with its data, when a copy of the image is mounted, and
 * fsck_ffs(8) then finds nothing wrong with the copy.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/mount.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <ufs/ufs/dinode.h>
#include <ufs/ufs/ufsmount.h>
#include <ufs/ffs/fs.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>
#define	LIBRUMPUSER		/* we provide one of its functions */
#include <rump/rumpuser.h>

#include "h_macros.h"

#define	IMG	"disk.img"
#define	COPY	"crash.img"

/* Where a write goes. */
enum place { HEADER, RECORD, HOME };

/* What to do to the writes. */
enum mode {
	PASS,
	RECORD_ONCE,		/* fail one write of log records */
	RECORD_ALL,		/* fail them all */
	HEADER_DONE,		/* do one header write, report it failed */
	HEADER_ALL,		/* fail every header write */
	HOME_ALL		/* fail every write outside the log */
};

static pthread_mutex_t biolock = PTHREAD_MUTEX_INITIALIZER;
static enum mode mode = PASS;
static off_t logstart, logend, logblk;	/* bytes */
static int nfailed;		/* writes failed since arm() */
static int nafter;		/* record writes since the first failure */

static enum place
place(off_t off)
{

	if (off < logstart || off >= logend)
		return HOME;
	return off < logstart + 2 * logblk ? HEADER : RECORD;
}

void
rumpuser_bio(int fd, int op, void *data, size_t dlen, int64_t off,
    rump_biodone_fn biodone, void *arg)
{
	bool doit = true, fail = false;
	enum place where;
	ssize_t n;

	if (op & RUMPUSER_BIO_READ) {
		n = pread(fd, data, dlen, (off_t)off);
		biodone(arg, n < 0 ? 0 : (size_t)n, n < 0 ? EIO : 0);
		return;
	}

	where = place((off_t)off);
	pthread_mutex_lock(&biolock);
	if (where == RECORD && nfailed > 0)
		nafter++;
	switch (mode) {
	case PASS:
		break;
	case RECORD_ONCE:
		fail = where == RECORD && nfailed == 0;
		break;
	case RECORD_ALL:
		fail = where == RECORD;
		break;
	case HEADER_DONE:
		fail = where == HEADER && nfailed == 0;
		break;
	case HEADER_ALL:
		fail = where == HEADER;
		break;
	case HOME_ALL:
		fail = where == HOME;
		break;
	}
	if (fail) {
		nfailed++;
		doit = mode == HEADER_DONE;
	}
	pthread_mutex_unlock(&biolock);

	if (doit && pwrite(fd, data, dlen, (off_t)off) != (ssize_t)dlen)
		fail = true;
	biodone(arg, fail ? 0 : dlen, fail ? EIO : 0);
}

static void
arm(enum mode m)
{

	pthread_mutex_lock(&biolock);
	mode = m;
	nfailed = nafter = 0;
	pthread_mutex_unlock(&biolock);
}

/* Later failures are over, but keep the counts. */
static void
disarm(void)
{

	pthread_mutex_lock(&biolock);
	mode = PASS;
	pthread_mutex_unlock(&biolock);
}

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

/* Make a file system, mount it on /mnt, and find its log. */
static void
setup(const char *size)
{
	static union {
		struct fs fs;
		char space[SBLOCKSIZE];
	} sb;
	char cmd[128];
	int fd;

	snprintf(cmd, sizeof(cmd), "newfs -q user -q group -O2 -F -s %s "
	    IMG " >/dev/null", size);
	RZ(system(cmd));
	RZ(rump_init());
	domount("/disk", IMG, "/mnt");
	rump_sys_sync();
	rump_sys_sync();

	RL(fd = open(IMG, O_RDONLY));
	ATF_REQUIRE_EQ((ssize_t)sizeof(sb),
	    pread(fd, &sb, sizeof(sb), SBLOCK_UFS2));
	RL(close(fd));
	ATF_REQUIRE_EQ(FS_UFS2_MAGIC, sb.fs.fs_magic);
	ATF_REQUIRE_MSG((sb.fs.fs_flags & FS_DOWAPBL) != 0, "no log");

	/* The first three locators mean the same for either location. */
	logblk = (off_t)sb.fs.fs_journallocs[2];
	logstart = (off_t)sb.fs.fs_journallocs[0] * logblk;
	logend = logstart + (off_t)sb.fs.fs_journallocs[1] * logblk;
	ATF_REQUIRE(logblk > 0 && logend > logstart + 2 * logblk);
}

/* Make a file with len bytes of c, on the disk; false after an error. */
static bool
mkfile(const char *path, int c, size_t len)
{
	char buf[1024];
	size_t n;
	int error, fd;

	if ((fd = rump_sys_open(path, O_RDWR | O_CREAT, 0644)) == -1)
		return false;
	memset(buf, c, sizeof(buf));
	for (n = 0; n < len; n += sizeof(buf)) {
		if (rump_sys_write(fd, buf, sizeof(buf)) !=
		    (ssize_t)sizeof(buf))
			goto fail;
	}
	if (len > 0 && rump_sys_fsync(fd) == -1)
		goto fail;
	return rump_sys_close(fd) == 0;

fail:
	error = errno;
	(void)rump_sys_close(fd);
	errno = error;
	return false;
}

static int
syncdir(const char *dir)
{
	int error, fd;

	RL(fd = rump_sys_open(dir, O_RDONLY));
	error = rump_sys_fsync(fd) == 0 ? 0 : errno;
	(void)rump_sys_close(fd);
	return error;
}

static void
check(const char *path, int c, size_t len)
{
	char buf[1024];
	size_t i, n;
	int fd;

	if ((fd = rump_sys_open(path, O_RDONLY)) == -1) {
		atf_tc_fail_nonfatal("%s is lost: %s", path, strerror(errno));
		return;
	}
	for (n = 0; n < len; n += sizeof(buf)) {
		if (rump_sys_read(fd, buf, sizeof(buf)) !=
		    (ssize_t)sizeof(buf)) {
			atf_tc_fail_nonfatal("%s is too short", path);
			break;
		}
		for (i = 0; i < sizeof(buf); i++) {
			if (buf[i] != c)
				break;
		}
		if (i < sizeof(buf)) {
			atf_tc_fail_nonfatal("%s: wrong data at %zu", path,
			    n + i);
			break;
		}
	}
	RL(rump_sys_close(fd));
}

static void
crash(void)
{

	RZ(system("cp " IMG " " COPY));
	domount("/copy", COPY, "/copymnt");
}

static void
fsck(const char *img)
{
	char cmd[128];

	snprintf(cmd, sizeof(cmd), "fsck_ffs -fn -F %s", img);
	ATF_CHECK_MSG(system(cmd) == 0, "%s is damaged", img);
}

static void
endcrash(void)
{

	RL(rump_sys_unmount("/copymnt", 0));
	fsck(COPY);
}

ATF_TC(record);
ATF_TC_HEAD(record, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "An error of any write of log records reaches fsync(2)");
}
ATF_TC_BODY(record, tc)
{
	char path[64];
	int error, i;

	setup("32m");
	ATF_REQUIRE(mkfile("/mnt/before", 'b', 4096));
	RZ(syncdir("/mnt"));

	/*
	 * Enough inodes and directory blocks for several writes of
	 * records in one commit; the first one fails.
	 */
	arm(RECORD_ONCE);
	for (i = 0; i < 1000; i++) {
		snprintf(path, sizeof(path), "/mnt/file%d", i);
		if (!mkfile(path, 0, 0))
			break;
	}
	error = syncdir("/mnt");
	disarm();
	ATF_REQUIRE_EQ(1, nfailed);
	ATF_CHECK_EQ_MSG(EIO, error, "fsync(2) returned %d", error);

	crash();
	check("/copymnt/before", 'b', 4096);
	if (error == 0) {
		while (i-- > 0) {
			snprintf(path, sizeof(path), "/copymnt/file%d", i);
			check(path, 0, 0);
		}
	}
	endcrash();
}

ATF_TC(home);
ATF_TC_HEAD(home, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Metadata that could not be written in place stays in the log");
}
ATF_TC_BODY(home, tc)
{
	bool acked[10];
	char path[64];
	int first, i;

	setup("32m");
	ATF_REQUIRE(mkfile("/mnt/before", 'b', 4096));
	RZ(syncdir("/mnt"));

	/* The commit is good; what follows it fails. */
	ATF_REQUIRE(mkfile("/mnt/first", 0, 0));
	arm(HOME_ALL);
	first = syncdir("/mnt");
	disarm();
	ATF_REQUIRE_MSG(nfailed > 0, "nothing was written in place");

	/* Later commits must not give up the log's copy. */
	for (i = 0; i < 10; i++) {
		snprintf(path, sizeof(path), "/mnt/file%d", i);
		acked[i] = mkfile(path, 0, 0);
		if (syncdir("/mnt") != 0)
			acked[i] = false;
	}

	crash();
	check("/copymnt/before", 'b', 4096);
	if (first == 0)
		check("/copymnt/first", 0, 0);
	for (i = 0; i < 10; i++) {
		snprintf(path, sizeof(path), "/copymnt/file%d", i);
		if (acked[i])
			check(path, 0, 0);
	}
	endcrash();
}

ATF_TC(header);
ATF_TC_HEAD(header, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "The log is left alone after an error of its header");
}
ATF_TC_BODY(header, tc)
{
	char path[64];
	int i;

	setup("32m");
	ATF_REQUIRE(mkfile("/mnt/before", 'b', 4096));
	RZ(syncdir("/mnt"));

	/*
	 * The header is on the disk, but nobody knows.  It names the
	 * records just written, so they must stay.
	 */
	ATF_REQUIRE(mkfile("/mnt/first", 0, 0));
	arm(HEADER_DONE);
	ATF_CHECK_EQ(EIO, syncdir("/mnt"));
	ATF_REQUIRE_EQ(1, nfailed);

	/* Records may be written now, but no new header. */
	pthread_mutex_lock(&biolock);
	mode = HEADER_ALL;
	pthread_mutex_unlock(&biolock);
	for (i = 0; i < 100; i++) {
		snprintf(path, sizeof(path), "/mnt/file%d", i);
		if (!mkfile(path, 0, 0))
			break;
	}
	ATF_CHECK(syncdir("/mnt") != 0);
	disarm();
	ATF_CHECK_EQ_MSG(0, nafter, "%d writes over log records that the "
	    "header names", nafter);

	crash();
	check("/copymnt/before", 'b', 4096);
	endcrash();
}

#define	VICTIM	(32 * 1024)

ATF_TC(dealloc);
ATF_TC_HEAD(dealloc, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Blocks of a removed file are not reused before the commit");
}
ATF_TC_BODY(dealloc, tc)
{

	setup("8m");
	ATF_REQUIRE(mkfile("/mnt/victim", 'v', VICTIM));
	ATF_REQUIRE(mkfile("/mnt/new", 0, 0));

	/* Leave no other free block. */
	ATF_REQUIRE(!mkfile("/mnt/filler", 'f', 16 * 1024 * 1024));
	ATF_REQUIRE_EQ(ENOSPC, errno);
	rump_sys_sync();
	rump_sys_sync();
	RZ(syncdir("/mnt"));

	/* The removal is never committed. */
	arm(RECORD_ALL);
	RL(rump_sys_unlink("/mnt/victim"));
	ATF_CHECK_EQ(EIO, syncdir("/mnt"));
	ATF_REQUIRE(nfailed > 0);

	/* May fail, but not take the victim's blocks. */
	(void)mkfile("/mnt/new", 'n', VICTIM);
	(void)syncdir("/mnt");
	rump_sys_sync();
	disarm();

	crash();
	check("/copymnt/victim", 'v', VICTIM);
	endcrash();
}

#define	NOPEN	100		/* a process may have 128 */

ATF_TC(unmount);
ATF_TC_HEAD(unmount, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A file system whose log failed can be left, by force");
}
ATF_TC_BODY(unmount, tc)
{
	struct ufs_args args;
	char path[64];
	int fd[NOPEN], i;

	setup("32m");
	ATF_REQUIRE(mkfile("/mnt/before", 'b', 4096));
	for (i = 0; i < NOPEN; i++) {
		snprintf(path, sizeof(path), "/mnt/file%d", i);
		ATF_REQUIRE(mkfile(path, 'x', 4096));
		RL(fd[i] = rump_sys_open(path, O_RDONLY));
	}
	for (i = 0; i < NOPEN / 2; i++) {
		snprintf(path, sizeof(path), "/mnt/file%d", i);
		RL(rump_sys_unlink(path));
	}
	RZ(syncdir("/mnt"));

	arm(RECORD_ALL);
	(void)mkfile("/mnt/last", 0, 0);
	ATF_CHECK_EQ(EIO, syncdir("/mnt"));
	disarm();

	/* No change is accepted any more; what is there can be read. */
	ATF_CHECK_ERRNO(EIO, rump_sys_mkdir("/mnt/dir", 0777) == -1);
	check("/mnt/before", 'b', 4096);

	/* The last use of removed files, whose blocks can't be freed. */
	for (i = 0; i < NOPEN; i++)
		(void)rump_sys_close(fd[i]);
	for (i = NOPEN / 2; i < NOPEN; i++) {
		snprintf(path, sizeof(path), "/mnt/file%d", i);
		(void)rump_sys_unlink(path);
	}

	/* To go on without the log would lose what only it has. */
	memset(&args, 0, sizeof(args));
	ATF_CHECK_ERRNO(EIO, rump_sys_mount(MOUNT_FFS, "/mnt",
	    MNT_UPDATE | MNT_FORCE, &args, sizeof(args)) == -1);

	ATF_CHECK(rump_sys_unmount("/mnt", 0) == -1);
	RL(rump_sys_unmount("/mnt", MNT_FORCE));

	crash();
	check("/copymnt/before", 'b', 4096);
	for (i = NOPEN / 2; i < NOPEN; i++) {
		snprintf(path, sizeof(path), "/copymnt/file%d", i);
		check(path, 'x', 4096);
	}
	endcrash();
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, record);
	ATF_TP_ADD_TC(tp, home);
	ATF_TP_ADD_TC(tp, header);
	ATF_TP_ADD_TC(tp, dealloc);
	ATF_TP_ADD_TC(tp, unmount);

	return atf_no_error();
}
