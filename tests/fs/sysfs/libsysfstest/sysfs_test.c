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

/*
 * The kernel's side of the sysfs tests: a tree of its own, and the file
 * system used on it as the system calls do.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/dirent.h>
#include <sys/fcntl.h>
#include <sys/filedesc.h>
#include <sys/kauth.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/mount.h>
#include <sys/namei.h>
#include <sys/proc.h>
#include <sys/stat.h>
#include <sys/systm.h>
#include <sys/uio.h>
#include <sys/vfs_syscalls.h>
#include <sys/vnode.h>

#include <fs/sysfs/sysfs.h>

#include "sysfs_tests.h"

bool sysfs_test_nodrain;

static char failure[256];

#define	FAIL(...) do {							      \
	snprintf(failure, sizeof(failure), __VA_ARGS__);		      \
	return failure;							      \
} while (0)

#define	CHECK(_cond) do {						      \
	if (!(_cond))							      \
		FAIL("line %d: %s", __LINE__, #_cond);			      \
} while (0)

#define	CHECK_ERROR(_expr, _error) do {					      \
	const int _e = (_expr);						      \
	if (_e != (_error))						      \
		FAIL("line %d: %s: error %d, not %d", __LINE__, #_expr, _e,   \
		    (_error));						      \
} while (0)

/*
 * Using the file system
 */

static int
test_mount(void)
{
	int error;

	error = do_sys_mkdir("/sys", 0755, UIO_SYSSPACE);
	if (error)
		return error;
	return do_sys_mount(curlwp, MOUNT_SYSFS, UIO_SYSSPACE, "/sys", 0,
	    NULL, UIO_SYSSPACE, 0, NULL);
}

static int
test_open(const char *path, int flags, struct vnode **vpp)
{
	struct pathbuf *pb;
	int error;

	pb = pathbuf_create(path);
	error = vn_open(NULL, pb, 0, flags, 0, vpp, NULL, NULL);
	pathbuf_destroy(pb);
	if (error == 0)
		VOP_UNLOCK(*vpp);
	return error;
}

static void
test_close(struct vnode *vp)
{

	(void)vn_close(vp, FREAD, kauth_cred_get());
}

/* Not by force: fails if something still holds one of its vnodes.  */
static int
test_unmount(void)
{
	struct vnode *vp;
	struct mount *mp;
	int error;

	if ((error = test_open("/sys", FREAD, &vp)) != 0)
		return error;
	mp = vp->v_mount;
	vfs_ref(mp);
	test_close(vp);
	error = dounmount(mp, 0, curlwp);
	vfs_rele(mp);
	return error;
}

/* Read up to size at off; the number of bytes in *lenp.  */
static int
test_pread(struct vnode *vp, void *buf, size_t size, off_t off, size_t *lenp)
{
	size_t resid;
	int error;

	error = vn_rdwr(UIO_READ, vp, buf, size, off, UIO_SYSSPACE, 0,
	    kauth_cred_get(), &resid, NULL);
	*lenp = size - resid;
	return error;
}

static int
test_read(const char *path, void *buf, size_t size, size_t *lenp)
{
	struct vnode *vp;
	int error;

	if ((error = test_open(path, FREAD, &vp)) != 0)
		return error;
	error = test_pread(vp, buf, size, 0, lenp);
	test_close(vp);
	return error;
}

static bool
test_reads(const char *path, const char *text)
{
	char buf[256];
	size_t len;

	return test_read(path, buf, sizeof(buf), &len) == 0 &&
	    len == strlen(text) && memcmp(buf, text, len) == 0;
}

/* From an open file to its name, as F_GETPATH and procfs do.  */
static bool
test_name_is(const char *path, const char *name)
{
	struct vnode *vp;
	char *buf;
	bool same;

	if (test_open(path, FREAD, &vp) != 0)
		return false;
	buf = kmem_alloc(MAXPATHLEN, KM_SLEEP);
	same = vnode_to_path(buf, MAXPATHLEN, vp, curlwp, curproc) == 0 &&
	    strcmp(buf, name) == 0;
	kmem_free(buf, MAXPATHLEN);
	test_close(vp);
	return same;
}

/* The names in a directory but . and .., each followed by a space.  */
static int
test_list(const char *path, char *names, size_t size, size_t bufsize)
{
	struct vnode *vp;
	struct uio uio;
	struct iovec iov;
	struct dirent *d;
	off_t off = 0;
	char *buf, *p;
	size_t len;
	int error, eof = 0;

	if ((error = test_open(path, FREAD, &vp)) != 0)
		return error;
	names[0] = '\0';
	buf = kmem_alloc(bufsize, KM_SLEEP);
	while (error == 0 && !eof) {
		iov.iov_base = buf;
		iov.iov_len = bufsize;
		uio.uio_iov = &iov;
		uio.uio_iovcnt = 1;
		uio.uio_offset = off;
		uio.uio_resid = bufsize;
		uio.uio_rw = UIO_READ;
		UIO_SETUP_SYSSPACE(&uio);
		vn_lock(vp, LK_SHARED | LK_RETRY);
		error = VOP_READDIR(vp, &uio, kauth_cred_get(), &eof, NULL,
		    NULL);
		VOP_UNLOCK(vp);
		off = uio.uio_offset;
		len = bufsize - uio.uio_resid;
		if (error == 0 && len == 0)
			break;
		for (p = buf; error == 0 && p < buf + len; p += d->d_reclen) {
			d = (struct dirent *)p;
			if (strcmp(d->d_name, ".") == 0 ||
			    strcmp(d->d_name, "..") == 0)
				continue;
			strlcat(names, d->d_name, size);
			strlcat(names, " ", size);
		}
	}
	kmem_free(buf, bufsize);
	test_close(vp);
	return error;
}

/* May the user nobody open it for reading?  */
static int
test_access_nobody(const char *path)
{
	struct vnode *vp;
	kauth_cred_t cred;
	int error;

	if ((error = test_open(path, FREAD, &vp)) != 0)
		return error;
	cred = kauth_cred_alloc();
	kauth_cred_setuid(cred, 32767);
	kauth_cred_seteuid(cred, 32767);
	kauth_cred_setsvuid(cred, 32767);
	kauth_cred_setgid(cred, 39);
	kauth_cred_setegid(cred, 39);
	kauth_cred_setsvgid(cred, 39);
	vn_lock(vp, LK_SHARED | LK_RETRY);
	error = VOP_ACCESS(vp, VREAD, cred);
	VOP_UNLOCK(vp);
	kauth_cred_free(cred);
	test_close(vp);
	return error;
}

/*
 * Files
 */

static int
test_text_show(void *arg0, void *arg1, char *buf, size_t *lenp)
{

	*lenp = strlcpy(buf, arg0, PAGE_SIZE);
	return 0;
}

static int
test_fail_show(void *arg0, void *arg1, char *buf, size_t *lenp)
{

	return ENXIO;
}

/* Another text each time it is asked for.  */
static int
test_count_show(void *arg0, void *arg1, char *buf, size_t *lenp)
{
	unsigned *countp = arg0;

	*lenp = snprintf(buf, PAGE_SIZE, "%u%u%u%u\n", *countp, *countp,
	    *countp, *countp);
	(*countp)++;
	return 0;
}

#define	TEST_BYTES	10000

static int
test_bytes_read(void *arg0, void *arg1, void *buf, off_t off, size_t *lenp)
{
	char *p = buf;
	size_t i;

	if (off >= TEST_BYTES) {
		*lenp = 0;
		return 0;
	}
	*lenp = MIN(*lenp, TEST_BYTES - off);
	for (i = 0; i < *lenp; i++)
		p[i] = (off + i) % 251;
	return 0;
}

static int
test_store(void *arg0, void *arg1, const char *buf, size_t len)
{

	panic("sysfs called a store function");
}

static const struct sysfs_file_ops test_text_ops = {
	.sfo_show = test_text_show,
	.sfo_store = test_store,
};
static const struct sysfs_file_ops test_fail_ops = {
	.sfo_show = test_fail_show,
};
static const struct sysfs_file_ops test_count_ops = {
	.sfo_show = test_count_show,
};
static const struct sysfs_file_ops test_bytes_ops = {
	.sfo_read = test_bytes_read,
};

static char test_hello[] = "hello\n";

const char *
sysfs_test_files(void)
{
	struct sysfs_node *devices, *dir;
	struct vnode *vp;
	struct vattr va;
	static uint8_t bytes[TEST_BYTES + 100];
	char buf[16];
	unsigned count = 1;
	size_t len, off, i;

	CHECK_ERROR(test_mount(), 0);
	devices = sysfs_node_lookup(sysfs_node_root(), "devices");
	CHECK(devices != NULL);
	CHECK_ERROR(sysfs_node_dir(devices, "test", &dir), 0);
	CHECK_ERROR(sysfs_node_file(dir, "hello", 0644, PAGE_SIZE,
	    &test_text_ops, test_hello, NULL, NULL), 0);
	CHECK_ERROR(sysfs_node_file(dir, "secret", 0400, PAGE_SIZE,
	    &test_text_ops, test_hello, NULL, NULL), 0);
	CHECK_ERROR(sysfs_node_file(dir, "fail", 0444, PAGE_SIZE,
	    &test_fail_ops, NULL, NULL, NULL), 0);
	CHECK_ERROR(sysfs_node_file(dir, "count", 0444, PAGE_SIZE,
	    &test_count_ops, &count, NULL, NULL), 0);
	CHECK_ERROR(sysfs_node_file(dir, "bytes", 0444, TEST_BYTES,
	    &test_bytes_ops, NULL, NULL, NULL), 0);

	CHECK(test_reads("/sys/devices/test/hello", "hello\n"));
	CHECK_ERROR(test_read("/sys/devices/test/fail", buf, sizeof(buf),
	    &len), ENXIO);

	/* Modes, to root and to others.  */
	CHECK_ERROR(test_open("/sys/devices/test/secret", FREAD, &vp), 0);
	vn_lock(vp, LK_SHARED | LK_RETRY);
	CHECK_ERROR(VOP_GETATTR(vp, &va, kauth_cred_get()), 0);
	VOP_UNLOCK(vp);
	test_close(vp);
	CHECK(va.va_mode == 0400 && va.va_uid == 0 && va.va_type == VREG);
	CHECK_ERROR(test_access_nobody("/sys/devices/test/secret"), EACCES);
	CHECK_ERROR(test_access_nobody("/sys/devices/test/hello"), 0);

	/* Nothing is written, not even with a mode that has the bit.  */
	CHECK_ERROR(test_open("/sys/devices/test/hello", FREAD | FWRITE, &vp),
	    EROFS);
	CHECK_ERROR(test_open("/sys/devices/test/new", FWRITE | O_CREAT, &vp),
	    EROFS);
	CHECK_ERROR(do_sys_unlink("/sys/devices/test/hello", UIO_SYSSPACE),
	    EROFS);

	/* A text read in pieces is one text; from the start, a new one.  */
	CHECK_ERROR(test_open("/sys/devices/test/count", FREAD, &vp), 0);
	CHECK_ERROR(test_pread(vp, buf, 2, 0, &len), 0);
	CHECK(len == 2 && memcmp(buf, "11", 2) == 0);
	CHECK_ERROR(test_pread(vp, buf, sizeof(buf), 2, &len), 0);
	CHECK(len == 3 && memcmp(buf, "11\n", 3) == 0);
	CHECK_ERROR(test_pread(vp, buf, sizeof(buf), 5, &len), 0);
	CHECK(len == 0);
	CHECK_ERROR(test_pread(vp, buf, sizeof(buf), 0, &len), 0);
	CHECK(len == 5 && memcmp(buf, "2222\n", 5) == 0);
	test_close(vp);

	/* Bytes, across pages, from odd places, and to the end.  */
	CHECK_ERROR(test_open("/sys/devices/test/bytes", FREAD, &vp), 0);
	for (off = 0; off < TEST_BYTES + 100; off += 777) {
		CHECK_ERROR(test_pread(vp, bytes, sizeof(bytes), off, &len),
		    0);
		CHECK(len == (off >= TEST_BYTES ? 0 : TEST_BYTES - off));
		for (i = 0; i < len; i++)
			CHECK(bytes[i] == (off + i) % 251);
	}
	test_close(vp);

	sysfs_node_remove(dir);
	sysfs_node_rele(dir);
	sysfs_node_rele(devices);
	CHECK_ERROR(test_unmount(), 0);
	return NULL;
}

/*
 * Names
 */

const char *
sysfs_test_tree(void)
{
	struct sysfs_node *devices, *class, *a, *b, *c, *sn;
	char names[256], name[16];
	size_t i, bufsize;

	CHECK_ERROR(test_mount(), 0);
	devices = sysfs_node_lookup(sysfs_node_root(), "devices");
	class = sysfs_node_lookup(sysfs_node_root(), "class");
	CHECK(devices != NULL && class != NULL);
	CHECK_ERROR(sysfs_node_dir(devices, "a", &a), 0);
	CHECK_ERROR(sysfs_node_dir(a, "b", &b), 0);
	CHECK_ERROR(sysfs_node_file(b, "hello", 0444, PAGE_SIZE,
	    &test_text_ops, test_hello, NULL, NULL), 0);
	CHECK_ERROR(sysfs_node_subdir(class, "kind", &c), 0);
	CHECK_ERROR(sysfs_node_link(c, "b", b, NULL), 0);
	CHECK_ERROR(sysfs_node_link(b, "up", a, NULL), 0);

	/* A name is one thing, and one that a path can have.  */
	CHECK_ERROR(sysfs_node_dir(a, "b", NULL), EEXIST);
	CHECK_ERROR(sysfs_node_subdir(b, "hello", NULL), EEXIST);
	CHECK_ERROR(sysfs_node_subdir(class, "kind", &sn), 0);
	CHECK(sn == c);
	sysfs_node_rele(sn);
	CHECK_ERROR(sysfs_node_dir(a, "x/y", NULL), EINVAL);
	CHECK_ERROR(sysfs_node_dir(a, "..", NULL), EINVAL);
	CHECK_ERROR(sysfs_node_dir(a, "", NULL), EINVAL);

	/* Links lead on, also through each other, and back.  */
	CHECK(test_reads("/sys/devices/a/b/hello", "hello\n"));
	CHECK(test_reads("/sys/class/kind/b/hello", "hello\n"));
	CHECK(test_reads("/sys/class/kind/b/up/b/hello", "hello\n"));
	CHECK(test_reads("/sys/class/kind/../../devices/a/b/hello",
	    "hello\n"));

	/* An open file has the name that it has without links.  */
	CHECK(test_name_is("/sys/devices/a/b/hello",
	    "/sys/devices/a/b/hello"));
	CHECK(test_name_is("/sys/class/kind/b/hello",
	    "/sys/devices/a/b/hello"));
	CHECK(test_name_is("/sys/class/kind/b", "/sys/devices/a/b"));

	/* A listing has each name once, however small the pieces.  */
	CHECK_ERROR(test_list("/sys/devices/a/b", names, sizeof(names), 4096),
	    0);
	CHECK(strcmp(names, "hello up ") == 0);
	for (i = 0; i < 20; i++) {
		snprintf(name, sizeof(name), "n%02zu", i);
		CHECK_ERROR(sysfs_node_dir(c, name, NULL), 0);
	}
	for (bufsize = 64; bufsize <= 4096; bufsize *= 2) {
		CHECK_ERROR(test_list("/sys/class/kind", names, sizeof(names),
		    bufsize), 0);
		CHECK(strcmp(names, "b n00 n01 n02 n03 n04 n05 n06 n07 n08 "
		    "n09 n10 n11 n12 n13 n14 n15 n16 n17 n18 n19 ") == 0);
	}

	/* The target goes: the link is there and leads nowhere.  */
	sysfs_node_remove(a);
	CHECK(!test_reads("/sys/devices/a/b/hello", "hello\n"));
	CHECK(!test_reads("/sys/class/kind/b/hello", "hello\n"));
	CHECK_ERROR(sysfs_node_dir(a, "late", NULL), ENOENT);

	sysfs_node_remove(c);
	sysfs_node_rele(c);
	sysfs_node_rele(b);
	sysfs_node_rele(a);
	sysfs_node_rele(class);
	sysfs_node_rele(devices);
	CHECK_ERROR(test_unmount(), 0);
	return NULL;
}

/* Keep what the array, ended by NULL, has.  */
static bool
test_keep(void *cookie, struct sysfs_node *sn)
{
	struct sysfs_node **keep;

	for (keep = cookie; *keep != NULL; keep++) {
		if (*keep == sn)
			return true;
	}
	return false;
}

const char *
sysfs_test_prune(void)
{
	struct sysfs_node *devices, *dir, *mine, *theirs, *sub;
	struct sysfs_node *keep[3];
	struct vnode *vp;
	char buf[16], names[64];
	size_t len;

	CHECK_ERROR(test_mount(), 0);
	devices = sysfs_node_lookup(sysfs_node_root(), "devices");
	CHECK_ERROR(sysfs_node_dir(devices, "test", &dir), 0);
	CHECK_ERROR(sysfs_node_file(dir, "mine", 0444, PAGE_SIZE,
	    &test_text_ops, test_hello, NULL, &mine), 0);
	CHECK_ERROR(sysfs_node_dir(dir, "kept", &sub), 0);
	CHECK_ERROR(sysfs_node_file(sub, "below", 0444, PAGE_SIZE,
	    &test_text_ops, test_hello, NULL, NULL), 0);
	keep[0] = mine;
	keep[1] = sub;
	keep[2] = NULL;

	CHECK_ERROR(sysfs_node_file(dir, "added", 0444, PAGE_SIZE,
	    &test_text_ops, test_hello, NULL, NULL), 0);
	CHECK_ERROR(sysfs_node_dir(dir, "class", &theirs), 0);
	CHECK_ERROR(sysfs_node_file(theirs, "deep", 0444, PAGE_SIZE,
	    &test_text_ops, test_hello, NULL, NULL), 0);
	CHECK_ERROR(sysfs_node_link(dir, "to", mine, NULL), 0);
	CHECK_ERROR(test_open("/sys/devices/test/class/deep", FREAD, &vp),
	    0);

	sysfs_node_prune(dir, test_keep, keep);

	CHECK_ERROR(test_list("/sys/devices/test", names, sizeof(names),
	    4096), 0);
	CHECK(strcmp(names, "mine kept ") == 0);
	CHECK(test_reads("/sys/devices/test/kept/below", "hello\n"));
	CHECK_ERROR(test_pread(vp, buf, sizeof(buf), 0, &len), ENODEV);
	test_close(vp);

	/* Twice, and on an empty directory, is no harm.  */
	sysfs_node_prune(dir, test_keep, keep);
	sysfs_node_prune(sub, test_keep, keep);
	CHECK(!test_reads("/sys/devices/test/kept/below", "hello\n"));

	sysfs_node_rele(theirs);
	sysfs_node_rele(sub);
	sysfs_node_rele(mine);
	sysfs_node_remove(dir);
	sysfs_node_rele(dir);
	sysfs_node_rele(devices);
	CHECK_ERROR(test_unmount(), 0);
	return NULL;
}

const char *
sysfs_test_removed(void)
{
	struct sysfs_node *devices, *dir;
	struct vnode *vp, *dvp;
	char buf[16];
	size_t len;

	CHECK_ERROR(test_mount(), 0);
	devices = sysfs_node_lookup(sysfs_node_root(), "devices");
	CHECK_ERROR(sysfs_node_dir(devices, "test", &dir), 0);
	CHECK_ERROR(sysfs_node_file(dir, "hello", 0444, PAGE_SIZE,
	    &test_text_ops, test_hello, NULL, NULL), 0);
	CHECK_ERROR(test_open("/sys/devices/test/hello", FREAD, &vp), 0);
	CHECK_ERROR(test_open("/sys/devices/test", FREAD, &dvp), 0);
	CHECK_ERROR(test_pread(vp, buf, 2, 0, &len), 0);
	CHECK(len == 2);

	sysfs_node_remove(dir);
	sysfs_node_remove(dir);		/* twice is once */
	sysfs_node_rele(dir);

	/* Not from the function, and not from the text read before.  */
	CHECK_ERROR(test_pread(vp, buf, sizeof(buf), 0, &len), ENODEV);
	CHECK_ERROR(test_pread(vp, buf, sizeof(buf), 2, &len), ENODEV);
	CHECK_ERROR(test_read("/sys/devices/test/hello", buf, sizeof(buf),
	    &len), ENOENT);

	/* The next of that name is another.  */
	CHECK_ERROR(sysfs_node_dir(devices, "test", &dir), 0);
	CHECK_ERROR(sysfs_node_file(dir, "hello", 0444, PAGE_SIZE,
	    &test_text_ops, __UNCONST("again\n"), NULL, NULL), 0);
	CHECK(test_reads("/sys/devices/test/hello", "again\n"));
	CHECK_ERROR(test_pread(vp, buf, sizeof(buf), 0, &len), ENODEV);
	test_close(vp);
	test_close(dvp);

	sysfs_node_remove(dir);
	sysfs_node_rele(dir);
	sysfs_node_rele(devices);
	CHECK_ERROR(test_unmount(), 0);
	return NULL;
}

/*
 * The race: readers of an attribute against the removal of what has it.
 * Its show function looks at an object when it starts and when it ends,
 * and sleeps in between.  The remover marks the object as gone as soon
 * as the removal returns; the object's memory stays, so that a stale use
 * is counted and not a crash.
 */

#define	RACE_READERS	4
#define	RACE_ROUNDS	200

struct race_object {
	volatile unsigned	ro_gone;
	volatile unsigned	ro_shows;
};

static struct race_object race_objects[RACE_ROUNDS];
static volatile unsigned race_stale, race_stop, race_running, race_reads;

static int
race_show(void *arg0, void *arg1, char *buf, size_t *lenp)
{
	struct race_object *ro = arg0;

	if (ro->ro_gone)
		atomic_inc_uint(&race_stale);
	atomic_inc_uint(&ro->ro_shows);
	kpause("raceshow", false, 1, NULL);
	if (ro->ro_gone)
		atomic_inc_uint(&race_stale);
	*lenp = strlcpy(buf, test_hello, PAGE_SIZE);
	return 0;
}

static const struct sysfs_file_ops race_ops = {
	.sfo_show = race_show,
};

static void
race_reader(void *cookie)
{
	const char *path = cookie;
	char buf[16];
	size_t len;

	while (!race_stop) {
		if (test_read(path, buf, sizeof(buf), &len) == 0)
			atomic_inc_uint(&race_reads);
		else
			kpause("raceread", false, 1, NULL);
	}
	atomic_dec_uint(&race_running);
	kthread_exit(0);
}

static const char *
race(void)
{
	struct sysfs_node *devices, *class, *dir, *file, *link;
	unsigned i, n, met = 0;

	CHECK_ERROR(test_mount(), 0);
	devices = sysfs_node_lookup(sysfs_node_root(), "devices");
	class = sysfs_node_lookup(sysfs_node_root(), "class");
	for (i = 0; i < RACE_READERS; i++) {
		atomic_inc_uint(&race_running);
		CHECK_ERROR(kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL,
		    race_reader, __UNCONST(i % 2 == 0 ?
			"/sys/devices/race/value" : "/sys/class/race/value"),
		    NULL, "race%u", i), 0);
	}
	for (i = 0; i < RACE_ROUNDS; i++) {
		struct race_object *ro = &race_objects[i];

		CHECK_ERROR(sysfs_node_dir(devices, "race", &dir), 0);
		CHECK_ERROR(sysfs_node_file(dir, "value", 0444, PAGE_SIZE,
		    &race_ops, ro, NULL, &file), 0);
		CHECK_ERROR(sysfs_node_link(class, "race", dir, &link), 0);
		/* Until a reader is in there, but not for ever.  */
		for (n = 0; ro->ro_shows == 0 && n < hz; n++)
			kpause("racewait", false, 1, NULL);
		if (ro->ro_shows != 0)
			met++;
		/* The file itself, or all that is above it.  */
		sysfs_node_remove(i % 2 == 0 ? file : dir);
		ro->ro_gone = 1;
		sysfs_node_remove(dir);
		sysfs_node_remove(link);
		sysfs_node_rele(link);
		sysfs_node_rele(file);
		sysfs_node_rele(dir);
	}
	race_stop = 1;
	while (race_running > 0)
		kpause("racestop", false, 1, NULL);
	sysfs_node_rele(devices);
	sysfs_node_rele(class);
	CHECK_ERROR(test_unmount(), 0);
	/* Rounds without a reader inside prove nothing.  */
	if (met < RACE_ROUNDS * 9 / 10)
		FAIL("readers were there in %u of %u rounds only", met,
		    RACE_ROUNDS);
	return NULL;
}

const char *
sysfs_test_race(void)
{
	const char *msg;

	if ((msg = race()) != NULL)
		return msg;
	if (race_stale != 0)
		FAIL("%u uses of removed objects in %u reads", race_stale,
		    race_reads);
	return NULL;
}

const char *
sysfs_test_race_broken(void)
{
	const char *msg;

	sysfs_test_nodrain = true;
	if ((msg = race()) != NULL)
		return msg;
	if (race_stale == 0)
		FAIL("no use of a removed object noticed in %u reads",
		    race_reads);
	return NULL;
}
