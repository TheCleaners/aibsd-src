/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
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
 * A file that grows may have to move its last fragment.  The old place must
 * not go to another file before the inode on disk points to the new one.
 * The crash is a copy of the image, as in t_fsync_log.c.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/types.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

#include <atf-c.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <ufs/ufs/ufsmount.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>
#include <rump/rump_namei.h>
#include <rump/rumpvfs_if_pub.h>
#include <rump/rumpvnode_if.h>

#include "h_macros.h"

#define	IMG	"disk.img"
#define	COPY	"crash.img"
#define	FRAG	2048
#define	NFILES	60

/* From the kernel's <sys/vnode.h>: write the file, but don't commit a log. */
#define	K_FSYNC_WAIT	0x0001
#define	K_FSYNC_NOLOG	0x0010

static void
domount(const char *dev, const char *img, const char *dir, int flags)
{
	struct ufs_args args;

	memset(&args, 0, sizeof(args));
	args.fspec = __UNCONST(dev);
	RZ(rump_pub_etfs_register(dev, img, RUMP_ETFS_BLK));
	RL(rump_sys_mkdir(dir, 0777));
	RL(rump_sys_mount(MOUNT_FFS, dir, flags, &args, sizeof(args)));
}

static int
append(int kind, int i)
{
	char path[64], buf[FRAG];
	int fd;

	snprintf(path, sizeof(path), "/mnt/%c%d", kind, i);
	memset(buf, kind, sizeof(buf));
	RL(fd = rump_sys_open(path, O_CREAT | O_WRONLY | O_APPEND, 0644));
	ATF_REQUIRE_EQ((ssize_t)sizeof(buf),
	    rump_sys_write(fd, buf, sizeof(buf)));
	return fd;
}

static void
write_no_commit(int i)
{
	struct componentname *cnp;
	struct vnode *vp;
	char path[64];

	snprintf(path, sizeof(path), "/mnt/b%d", i);
	RZ(rump_pub_namei(RUMP_NAMEI_LOOKUP, RUMP_NAMEI_LOCKLEAF, path,
	    NULL, &vp, &cnp));
	RZ(RUMP_VOP_FSYNC(vp, NULL, K_FSYNC_WAIT | K_FSYNC_NOLOG, 0, 0));
	RZ(RUMP_VOP_UNLOCK(vp));
	rump_pub_vp_rele(vp);
}

/* How many fragments of the image are filled with the byte? */
static int
count(const char *img, int byte)
{
	char want[FRAG], buf[FRAG];
	int fd, n = 0;

	memset(want, byte, sizeof(want));
	RL(fd = open(img, O_RDONLY));
	while (read(fd, buf, sizeof(buf)) == (ssize_t)sizeof(buf))
		n += memcmp(buf, want, sizeof(buf)) == 0;
	RL(close(fd));
	return n;
}

static void
moved(int flags)
{
	char path[64], buf[FRAG];
	int fd;

	RZ(system("newfs -q user -q group -O2 -b 16k -f 2k -F -s 32m " IMG
	    " >/dev/null"));
	RZ(rump_init());
	/* A context that lasts longer than a call: it is to hold a lock. */
	RZ(rump_pub_lwproc_rfork(RUMP_RFFDG));
	domount("/disk", IMG, "/mnt", flags);

	/* Files of one fragment each, safely on disk. */
	for (int i = 0; i < NFILES; i++) {
		fd = append('a', i);
		RL(rump_sys_fsync(fd));
		RL(rump_sys_close(fd));
	}
	rump_sys_sync();
	rump_sys_sync();

	/* Let them grow; new files want the places they leave. */
	for (int i = 0; i < NFILES; i++) {
		RL(rump_sys_close(append('a', i)));
		RL(rump_sys_close(append('b', i)));
		write_no_commit(i);
	}
	RZ(system("cp " IMG " " COPY));
	ATF_REQUIRE_MSG(count(COPY, 'b') >= NFILES,
	    "the new files are not on disk");

	domount("/crashdisk", COPY, "/crash",
	    flags | (flags & MNT_LOG ? 0 : MNT_FORCE | MNT_RDONLY));
	for (int i = 0; i < NFILES; i++) {
		snprintf(path, sizeof(path), "/crash/a%d", i);
		RL(fd = rump_sys_open(path, O_RDONLY));
		ATF_REQUIRE_EQ((ssize_t)sizeof(buf),
		    rump_sys_read(fd, buf, sizeof(buf)));
		ATF_CHECK_MSG(buf[0] != 'b', "a%d lost its data", i);
		RL(rump_sys_close(fd));
	}

	/* Nothing may stay allocated for good. */
	for (int i = 0; i < NFILES; i++) {
		snprintf(path, sizeof(path), "/mnt/b%d", i);
		RL(rump_sys_unlink(path));
		snprintf(path, sizeof(path), "/mnt/a%d", i);
		RL(rump_sys_unlink(path));
	}
	RL(rump_sys_unmount("/mnt", 0));
	RZ(system("fsck_ffs -n -f -F " IMG " > fsck.out"));
	RZ(system("! grep -q 'SALVAGE\\|UNREF\\|MISSING\\|WRONG' fsck.out"));
}

ATF_TC(nolog);
ATF_TC_HEAD(nolog, tc)
{
	atf_tc_set_md_var(tc, "descr", "The old place of a moved fragment "
	    "is not used again too early, without a log");
	atf_tc_set_md_var(tc, "require.progs", "newfs fsck_ffs");
}
ATF_TC_BODY(nolog, tc)
{
	moved(0);
}

ATF_TC(log);
ATF_TC_HEAD(log, tc)
{
	atf_tc_set_md_var(tc, "descr", "The old place of a moved fragment "
	    "is not used again too early, with a log");
	atf_tc_set_md_var(tc, "require.progs", "newfs fsck_ffs");
}
ATF_TC_BODY(log, tc)
{
	moved(MNT_LOG);
}

/* The commit of a log must not be ahead of the data that moved. */
ATF_TC(data);
ATF_TC_HEAD(data, tc)
{
	atf_tc_set_md_var(tc, "descr", "What a file had on disk before its "
	    "fragment moved is there after a crash, with a log");
	atf_tc_set_md_var(tc, "require.progs", "newfs");
}
ATF_TC_BODY(data, tc)
{
	char path[64], buf[FRAG];
	int fd, n;

	RZ(system("newfs -q user -q group -O2 -b 16k -f 2k -F -s 32m " IMG
	    " >/dev/null"));
	RZ(rump_init());
	domount("/disk", IMG, "/mnt", MNT_LOG);

	for (int i = 0; i < NFILES; i++) {
		fd = append('a', i);
		RL(rump_sys_fsync(fd));
		RL(rump_sys_close(fd));
	}

	/* They grow by a write, or by a change of the size. */
	for (int i = 0; i < NFILES; i++) {
		if (i % 2 == 0) {
			RL(rump_sys_close(append('a', i)));
		} else {
			snprintf(path, sizeof(path), "/mnt/a%d", i);
			RL(rump_sys_truncate(path, 3 * FRAG));
		}
	}

	/* The log is committed for somebody else. */
	fd = append('b', 0);
	RL(rump_sys_fsync(fd));
	RL(rump_sys_close(fd));
	RZ(system("cp " IMG " " COPY));

	domount("/crashdisk", COPY, "/crash", MNT_LOG);
	n = 0;
	for (int i = 0; i < NFILES; i++) {
		struct stat st;

		snprintf(path, sizeof(path), "/crash/a%d", i);
		RL(fd = rump_sys_open(path, O_RDONLY));
		RL(rump_sys_fstat(fd, &st));
		n += st.st_size > FRAG;
		ATF_REQUIRE_EQ((ssize_t)sizeof(buf),
		    rump_sys_read(fd, buf, sizeof(buf)));
		ATF_CHECK_MSG(buf[0] == 'a' && buf[FRAG - 1] == 'a',
		    "a%d lost what it had on disk", i);
		RL(rump_sys_close(fd));
	}
	ATF_CHECK_EQ_MSG(n, NFILES, "only %d files have grown", n);
	RL(rump_sys_unmount("/crash", 0));
	RL(rump_sys_unmount("/mnt", 0));
}

/* The places that are still kept have to be found if space is short. */
ATF_TC(full);
ATF_TC_HEAD(full, tc)
{
	atf_tc_set_md_var(tc, "descr", "All space can be used although "
	    "fragments moved just before");
	atf_tc_set_md_var(tc, "require.progs", "newfs");
}
ATF_TC_BODY(full, tc)
{
	char path[64], buf[FRAG];
	struct statvfs sv;
	ssize_t n;
	int fd;

	RZ(system("newfs -q user -q group -O2 -b 16k -f 2k -m 0 -F -s 4m " IMG
	    " >/dev/null"));
	RZ(rump_init());
	domount("/disk", IMG, "/mnt", 0);
	for (int i = 0; i < NFILES; i++)
		RL(rump_sys_close(append('a', i)));
	for (int i = 0; i < NFILES; i++)
		RL(rump_sys_close(append('a', i)));

	/* Whole blocks to one file, then the rest to small ones. */
	memset(buf, 'c', sizeof(buf));
	RL(fd = rump_sys_open("/mnt/c", O_CREAT | O_WRONLY, 0644));
	while ((n = rump_sys_write(fd, buf, sizeof(buf))) > 0)
		continue;
	ATF_REQUIRE_EQ(errno, ENOSPC);
	RL(rump_sys_close(fd));
	for (int i = 0; n != -1 || i == 0; i++) {
		snprintf(path, sizeof(path), "/mnt/d%d", i);
		RL(fd = rump_sys_open(path, O_CREAT | O_WRONLY, 0644));
		n = rump_sys_write(fd, buf, sizeof(buf));
		if (n == -1)
			ATF_REQUIRE_EQ(errno, ENOSPC);
		RL(rump_sys_close(fd));
	}

	/* If something had been kept from us, it would turn up now. */
	rump_sys_sync();
	rump_sys_sync();
	RL(rump_sys_statvfs1("/mnt", &sv, ST_WAIT));
	ATF_CHECK_EQ_MSG(sv.f_bfree, 0, "%ju fragments left",
	    (uintmax_t)sv.f_bfree);
	RL(rump_sys_unmount("/mnt", 0));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, nolog);
	ATF_TP_ADD_TC(tp, log);
	ATF_TP_ADD_TC(tp, data);
	ATF_TP_ADD_TC(tp, full);

	return atf_no_error();
}
