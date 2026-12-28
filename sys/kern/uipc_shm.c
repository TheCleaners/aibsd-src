/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * Copyright (c) 2023 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Parts are derived from sys_memfd.c, software contributed to The NetBSD
 * Foundation by Theodore Preduta.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * Shared memory objects (see <sys/shmobj.h>): anonymous memory with the
 * attributes of a regular file, opened by memfd_create(2) without a name
 * and by shm_open(2) with one.
 *
 * Names live in a name space, a hash table under a reader/writer lock;
 * the lookup and the reference it takes happen together under that lock,
 * an O_CREAT that misses allocates without the lock and inserts after a
 * second lookup under it held exclusive, and shm_unlink(2) drops only the
 * name's reference (tests/models/kern/ShmNames.tla).  One name space for
 * now; shm_ns_of() picks it from the credential, so that containers can
 * have their own.  Within it a name belongs to the process's root
 * directory, as a file in a shared memory directory would: a chrooted
 * process sees the names made under its root, not those of the host.
 *
 * Locking: the name space's lock before so_mtx; so_lock (a reader/writer
 * lock, held across copies to and from user space) before so_mtx
 * (attributes and times) before the file's f_lock.  The accounting of
 * the pages comes last, under the lock of the uvm object (shm_ns_charge).
 * An offset that a call moves (read(2), write(2), lseek(2)) is
 * read and stored with so_lock held exclusive, so the calls on one open
 * file are atomic with respect to each other.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>

#include <sys/atomic.h>
#include <sys/container_of.h>
#include <sys/cpu.h>
#include <sys/event.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/filio.h>
#include <sys/hash.h>
#include <sys/kauth.h>
#include <sys/kmem.h>
#include <sys/mman.h>
#include <sys/once.h>
#include <sys/poll.h>
#include <sys/proc.h>
#include <sys/resourcevar.h>
#include <sys/sdt.h>
#include <sys/shmobj.h>
#include <sys/stat.h>
#include <sys/syscallargs.h>
#include <sys/sysctl.h>
#include <sys/unistd.h>
#include <sys/vnode.h>

#include <uvm/uvm_aobj.h>
#include <uvm/uvm_extern.h>
#include <uvm/uvm_mirror.h>
#include <uvm/uvm_object.h>

static int shm_read(file_t *, off_t *, struct uio *, kauth_cred_t, int);
static int shm_write(file_t *, off_t *, struct uio *, kauth_cred_t, int);
static int shm_ioctl(file_t *, u_long, void *);
static int shm_fcntl(file_t *, u_int, void *);
static int shm_poll(file_t *, int);
static int shm_stat(file_t *, struct stat *);
static int shm_close(file_t *);
static int shm_kqfilter(file_t *, struct knote *);
static int shm_mmap(file_t *, off_t *, size_t, int, int *, int *,
    struct uvm_object **, int *);
static int shm_seek(file_t *, off_t, int, off_t *, int);
static int shm_fpathconf(file_t *, int, register_t *);
static int shm_posix_fadvise(file_t *, off_t, off_t, int);
static int shm_truncate(file_t *, off_t);
static int shm_fallocate(file_t *, off_t, off_t);
static int shm_chmod(file_t *, mode_t, struct lwp *);
static int shm_chown(file_t *, uid_t, gid_t, struct lwp *, int);
static struct shm_ns *shm_ns_of(kauth_cred_t);

const struct fileops shmobj_fileops = {
	.fo_name = "shm",
	.fo_read = shm_read,
	.fo_write = shm_write,
	.fo_ioctl = shm_ioctl,
	.fo_fcntl = shm_fcntl,
	.fo_poll = shm_poll,
	.fo_stat = shm_stat,
	.fo_close = shm_close,
	.fo_kqfilter = shm_kqfilter,
	.fo_restart = fnullop_restart,
	.fo_mmap = shm_mmap,
	.fo_seek = shm_seek,
	.fo_fpathconf = shm_fpathconf,
	.fo_posix_fadvise = shm_posix_fadvise,
	.fo_truncate = shm_truncate,
	.fo_fallocate = shm_fallocate,
	.fo_chmod = shm_chmod,
	.fo_chown = shm_chown,
};

struct shm_name {
	LIST_ENTRY(shm_name)	sn_hash;
	struct shmobj		*sn_obj;
	struct vnode		*sn_root;	/* referenced; NULL: real root */
	size_t			sn_len;
	char			sn_name[NAME_MAX + 1];
};

LIST_HEAD(shm_bucket, shm_name);

/*
 * A name space: the names under ns_lock, and what its objects use.
 * Every object, memfd included, is charged to the name space of the
 * credential that made it.  One made under a name counts as an object
 * until it is freed.  Its pages count while they are in memory or in
 * swap (uao_set_account), and so an object may be much larger than the
 * limit as long as little of it is used.  They belong to the uvm object:
 * a mapping that is there after the last close keeps them, and the name
 * space has to live as long.
 *
 * Who asks for a page past the limit gets ENOSPC from write(2) and
 * posix_fallocate(2), and SIGBUS from a mapping, as with a file on a full
 * file system.
 *
 * Each page fault that makes a page comes here, so each CPU has some
 * credit: pages that are in ns_pages already, but in no object.  It is
 * what tmpfs does (tmpfs_mem.c, tests/models/vfs/TmpfsCredit.tla).  A
 * charge is served from the credit of the CPU, or else from the name
 * space, with SHM_CREDIT more if there is plenty.  What is given back
 * becomes credit, up to twice as much.  Before a charge is refused all
 * credit goes back, with the locks of all CPUs held at once, so that the
 * limit is exact.
 *
 * Lock order: the uvm object's lock; sc_lock of the CPUs, in the order of
 * the array; ns_acct.
 */
#define	SHM_CREDIT	32		/* pages */

struct shm_credit {
	kmutex_t		sc_lock;
	uint64_t		sc_pages;
} __aligned(COHERENCY_UNIT);

struct shm_ns {
	krwlock_t		ns_lock;
	struct shm_bucket	*ns_hash;
	u_long			ns_mask;
	u_int			ns_count;	/* names */

	struct uao_account	ns_account;
	struct shm_credit	*ns_credit;
	u_int			ns_ncredit;
	kmutex_t		ns_acct;
	uint64_t		ns_pages;	/* of objects, and credit */
	uint64_t		ns_maxbytes;
	uint64_t		ns_objects;
	uint64_t		ns_maxobjects;
};

static struct shm_ns	shm_ns0;

/*
 * The largest size: whole pages, so that rounding a size up never
 * overflows, within what the uvm object was made to hold.
 */
#define	SHM_MAXSIZE	((off_t)trunc_page(__type_max(off_t) - PAGE_SIZE))

static kauth_listener_t	shm_listener;
static kmutex_t		shm_ino_lock;
static ino_t		shm_nextino;
static void		*shm_zeropage;		/* what a hole reads as */

static ONCE_DECL(shm_once);

/*
 * The owner's rights, for kauth(9) to grant; secmodel_suser grants the
 * super-user the rest.
 */
static int
shm_listener_cb(kauth_cred_t cred, kauth_action_t action, void *cookie,
    void *arg0, void *arg1, void *arg2, void *arg3)
{
	struct shmobj *so;
	enum kauth_system_req req;
	uid_t uid;
	gid_t gid;
	int ismember;

	if (action != KAUTH_SYSTEM_POSIXSHM)
		return KAUTH_RESULT_DEFER;

	req = (enum kauth_system_req)(uintptr_t)arg0;
	so = arg1;
	KASSERT(mutex_owned(&so->so_mtx));

	switch (req) {
	case KAUTH_REQ_SYSTEM_POSIXSHM_OPEN: {
		const int acc = (int)(uintptr_t)arg2;
		mode_t want = 0;

		/* The owner's bits, else the group's, else the others'. */
		if (kauth_cred_geteuid(cred) == so->so_uid) {
			want = ((acc & VREAD) ? S_IRUSR : 0) |
			    ((acc & VWRITE) ? S_IWUSR : 0);
		} else if (kauth_cred_ismember_gid(cred, so->so_gid,
		    &ismember) == 0 && ismember) {
			want = ((acc & VREAD) ? S_IRGRP : 0) |
			    ((acc & VWRITE) ? S_IWGRP : 0);
		} else {
			want = ((acc & VREAD) ? S_IROTH : 0) |
			    ((acc & VWRITE) ? S_IWOTH : 0);
		}
		if ((so->so_mode & want) == want)
			return KAUTH_RESULT_ALLOW;
		break;
	}

	case KAUTH_REQ_SYSTEM_POSIXSHM_UNLINK:
		/* As in the sticky /tmp-like directory names once lived in. */
		if (kauth_cred_geteuid(cred) == so->so_uid)
			return KAUTH_RESULT_ALLOW;
		break;

	case KAUTH_REQ_SYSTEM_POSIXSHM_CHMOD:
		if (kauth_cred_geteuid(cred) == so->so_uid)
			return KAUTH_RESULT_ALLOW;
		break;

	case KAUTH_REQ_SYSTEM_POSIXSHM_CHOWN:
		/* _POSIX_CHOWN_RESTRICTED: the owner may change the group. */
		uid = (uid_t)(uintptr_t)arg2;
		gid = (gid_t)(uintptr_t)arg3;
		if (kauth_cred_geteuid(cred) != so->so_uid)
			break;
		if (uid != (uid_t)-1 && uid != so->so_uid)
			break;
		if (gid == (gid_t)-1 || gid == so->so_gid)
			return KAUTH_RESULT_ALLOW;
		if (kauth_cred_ismember_gid(cred, gid, &ismember) == 0 &&
		    ismember)
			return KAUTH_RESULT_ALLOW;
		break;

	default:
		break;
	}

	return KAUTH_RESULT_DEFER;
}

/*
 * Take all credit back, so that ns_pages is what the objects have.  It
 * stays so until shm_ns_unsettle().
 */
static void
shm_ns_settle(struct shm_ns *ns)
{
	uint64_t pages = 0;
	u_int i;

	for (i = 0; i < ns->ns_ncredit; i++) {
		mutex_enter(&ns->ns_credit[i].sc_lock);
		pages += ns->ns_credit[i].sc_pages;
		ns->ns_credit[i].sc_pages = 0;
	}
	mutex_enter(&ns->ns_acct);
	KASSERT(ns->ns_pages >= pages);
	ns->ns_pages -= pages;
}

static void
shm_ns_unsettle(struct shm_ns *ns)
{
	u_int i;

	mutex_exit(&ns->ns_acct);
	for (i = ns->ns_ncredit; i-- > 0;)
		mutex_exit(&ns->ns_credit[i].sc_lock);
}

/* How many pages there is room for. */
static uint64_t
shm_ns_room(const struct shm_ns *ns)
{
	const uint64_t max = ns->ns_maxbytes >> PAGE_SHIFT;

	KASSERT(mutex_owned(&ns->ns_acct));
	return max > ns->ns_pages ? max - ns->ns_pages : 0;
}

/* The credit of this CPU, or of the one it was on a moment ago: no matter. */
static struct shm_credit *
shm_ns_credit(struct shm_ns *ns)
{

	return &ns->ns_credit[cpu_index(curcpu()) % ns->ns_ncredit];
}

static pgoff_t
shm_ns_charge(struct uao_account *ua, pgoff_t npages, bool partial)
{
	struct shm_ns *ns = container_of(ua, struct shm_ns, ns_account);
	struct shm_credit *sc = shm_ns_credit(ns);
	const uint64_t want = npages;
	uint64_t room, got = 0;

	KASSERT(npages > 0);

	mutex_enter(&sc->sc_lock);
	if (__predict_true(sc->sc_pages >= want)) {
		sc->sc_pages -= want;
		mutex_exit(&sc->sc_lock);
		return npages;
	}
	mutex_enter(&ns->ns_acct);
	room = shm_ns_room(ns);
	if (want <= room) {
		got = want;
		ns->ns_pages += want;
		if (room - want >= (uint64_t)2 * SHM_CREDIT * ns->ns_ncredit) {
			ns->ns_pages += SHM_CREDIT;
			sc->sc_pages += SHM_CREDIT;
		}
	}
	mutex_exit(&ns->ns_acct);
	mutex_exit(&sc->sc_lock);
	if (__predict_true(got != 0))
		return npages;

	/* Maybe the other CPUs have what is missing. */
	shm_ns_settle(ns);
	room = shm_ns_room(ns);
	if (want <= room)
		got = want;
	else if (partial)
		got = room;
	ns->ns_pages += got;
	shm_ns_unsettle(ns);
	return (pgoff_t)got;
}

static void
shm_ns_uncharge(struct uao_account *ua, pgoff_t npages)
{
	struct shm_ns *ns = container_of(ua, struct shm_ns, ns_account);
	struct shm_credit *sc = shm_ns_credit(ns);
	uint64_t back;

	KASSERT(npages > 0);

	mutex_enter(&sc->sc_lock);
	sc->sc_pages += npages;
	if (sc->sc_pages > 2 * SHM_CREDIT) {
		back = sc->sc_pages - SHM_CREDIT;
		sc->sc_pages -= back;
		mutex_enter(&ns->ns_acct);
		KASSERT(ns->ns_pages >= back);
		ns->ns_pages -= back;
		mutex_exit(&ns->ns_acct);
	}
	mutex_exit(&sc->sc_lock);
}

static int
shm_init(void)
{
	void *mem;
	u_int i;

	mutex_init(&shm_ino_lock, MUTEX_DEFAULT, IPL_NONE);
	shm_nextino = 1;
	rw_init(&shm_ns0.ns_lock);
	shm_ns0.ns_hash = hashinit(256, HASH_LIST, true, &shm_ns0.ns_mask);
	mutex_init(&shm_ns0.ns_acct, MUTEX_DEFAULT, IPL_NONE);
	shm_ns0.ns_account.ua_charge = shm_ns_charge;
	shm_ns0.ns_account.ua_uncharge = shm_ns_uncharge;
	shm_ns0.ns_ncredit = MAX(ncpu, 1);
	mem = kmem_zalloc((shm_ns0.ns_ncredit + 1) *
	    sizeof(struct shm_credit), KM_SLEEP);
	shm_ns0.ns_credit = (struct shm_credit *)roundup2((uintptr_t)mem,
	    COHERENCY_UNIT);
	for (i = 0; i < shm_ns0.ns_ncredit; i++)
		mutex_init(&shm_ns0.ns_credit[i].sc_lock, MUTEX_DEFAULT,
		    IPL_NONE);
	shm_zeropage = kmem_zalloc(PAGE_SIZE, KM_SLEEP);
	/*
	 * Half of memory, the default size of Linux's /dev/shm, and one
	 * object for each 16 pages, which bounds the kernel memory the
	 * objects themselves take.
	 */
	shm_ns0.ns_maxbytes = ptoa((uint64_t)physmem) / 2;
	shm_ns0.ns_maxobjects = MAX(physmem / 16, 1024);
	shm_listener = kauth_listen_scope(KAUTH_SCOPE_SYSTEM,
	    shm_listener_cb, NULL);
	return 0;
}

/*
 * A new object, with one reference for the caller: size 0, the given
 * permission bits, owned by the credential's effective IDs.
 */
struct shmobj *
shmobj_create(kauth_cred_t cred, mode_t mode, const char *label)
{
	struct shmobj *so;

	RUN_ONCE(&shm_once, shm_init);

	so = kmem_zalloc(sizeof(*so), KM_SLEEP);
	rw_init(&so->so_lock);
	mutex_init(&so->so_mtx, MUTEX_DEFAULT, IPL_NONE);
	so->so_ns = shm_ns_of(cred);
	so->so_uobj = uao_create(SHM_MAXSIZE, 0);
	uao_set_account(so->so_uobj, &so->so_ns->ns_account);
	rw_enter(so->so_uobj->vmobjlock, RW_WRITER);
	uao_set_bound(so->so_uobj, 0);
	rw_exit(so->so_uobj->vmobjlock);
	so->so_mode = mode & ACCESSPERMS;
	so->so_uid = kauth_cred_geteuid(cred);
	so->so_gid = kauth_cred_getegid(cred);
	getnanotime(&so->so_btime);
	so->so_atime = so->so_mtime = so->so_ctime = so->so_btime;
	so->so_refcnt = 1;
	strlcpy(so->so_label, label, sizeof(so->so_label));

	mutex_enter(&shm_ino_lock);
	so->so_ino = shm_nextino++;
	mutex_exit(&shm_ino_lock);

	return so;
}

void
shmobj_ref(struct shmobj *so)
{
	unsigned refs __diagused;

	refs = atomic_inc_uint_nv(&so->so_refcnt);
	KASSERT(refs > 1);
}

void
shmobj_rele(struct shmobj *so)
{

	KASSERT(so->so_refcnt > 0);
	membar_release();
	if (atomic_dec_uint_nv(&so->so_refcnt) > 0)
		return;
	membar_acquire();

	KASSERT(so->so_nlink == 0);
	if (so->so_counted) {
		struct shm_ns *ns = so->so_ns;

		mutex_enter(&ns->ns_acct);
		KASSERT(ns->ns_objects > 0);
		ns->ns_objects--;
		mutex_exit(&ns->ns_acct);
	}
	/* The pages stay charged as long as they are mapped. */
	uao_detach(so->so_uobj);
	mutex_destroy(&so->so_mtx);
	rw_destroy(&so->so_lock);
	kmem_free(so, sizeof(*so));
}

#define	SHM_ATIME	0x1
#define	SHM_MTIME	0x2
#define	SHM_CTIME	0x4

static void
shm_touch(struct shmobj *so, int which)
{
	struct timespec now;

	getnanotime(&now);
	mutex_enter(&so->so_mtx);
	if (which & SHM_ATIME)
		so->so_atime = now;
	if (which & SHM_MTIME)
		so->so_mtime = now;
	if (which & SHM_CTIME)
		so->so_ctime = now;
	mutex_exit(&so->so_mtx);
}

/*
 * The process's file size limit, for calls that grow an object: POSIX
 * applies it to shared memory objects as to regular files, and Linux to
 * memfd.  Shrinking, or growing within the limit, passes.
 */
static int
shm_fsizechk(struct shmobj *so, off_t length)
{

	if (length <= so->so_size ||
	    length <= (off_t)curproc->p_rlimit[RLIMIT_FSIZE].rlim_cur)
		return 0;
	return rlimit_fsize_fail();
}

/*
 * Zero what is past the offset in its page.  A hole is zero already, and
 * must stay one: ubc_zerorange() cannot fail, so it may not need a new
 * page, for which there may be no room.
 */
static void
shm_zero_tail(struct shmobj *so, off_t from, off_t to)
{

	KASSERT(rw_write_held(&so->so_lock));
	if (from < to && uao_keep(so->so_uobj, trunc_page(from)))
		ubc_zerorange(so->so_uobj, from, to - from, 0);
}

/*
 * Set the size, under the seals.  The last page reads as zero past the
 * end, as mmap(2) requires: shrinking zeroes it from the new end and
 * frees the whole pages after it; growing zeroes the old last page past
 * the old end (a mapping may have written there) and leaves the pages
 * after it to be allocated, zero-filled, when first touched.  No page is
 * charged for the size alone, so growing cannot fail.
 */
static void
shm_setsize_locked(struct shmobj *so, off_t length)
{
	struct uvm_object *uobj = so->so_uobj;

	KASSERT(rw_write_held(&so->so_lock));
	KASSERT(length >= 0 && length <= SHM_MAXSIZE);

	if (length > so->so_size) {
		rw_enter(uobj->vmobjlock, RW_WRITER);
		uao_set_bound(uobj, length);
		rw_exit(uobj->vmobjlock);
		shm_zero_tail(so, so->so_size,
		    MIN(length, (off_t)round_page(so->so_size)));
	} else if (length < so->so_size) {
		shm_zero_tail(so, length,
		    MIN(so->so_size, (off_t)round_page(length)));
		/*
		 * The whole pages past the new end go, from every mapping
		 * and from swap: touching one gets SIGBUS, as POSIX has it,
		 * and growing again shows zeros, not the old data.
		 */
		rw_enter(uobj->vmobjlock, RW_WRITER);
		uvm_mirror_object_begin(uobj, round_page(length), 0);
		uao_truncate(uobj, length);
		uvm_mirror_object_end(uobj);
		rw_exit(uobj->vmobjlock);
	}
	so->so_size = length;
}

/* A change of size asked for by a call: the limits and the seals. */
static int
shm_resize_locked(struct shmobj *so, off_t length)
{

	KASSERT(rw_write_held(&so->so_lock));

	if (length < 0)
		return SET_ERROR(EINVAL);
	if (length > SHM_MAXSIZE)
		return SET_ERROR(EFBIG);
	if (length == so->so_size)
		return 0;
	if ((so->so_seals & F_SEAL_SHRINK) && length < so->so_size)
		return SET_ERROR(EPERM);
	if ((so->so_seals & F_SEAL_GROW) && length > so->so_size)
		return SET_ERROR(EPERM);
	shm_setsize_locked(so, length);
	return 0;
}

/*
 * Copy out what the object has from uio_offset on.  Holes read as zeros
 * without a page being made for them: reading must not use up the limit,
 * nor fail when it is reached.
 */
static int
shm_copyout(struct shmobj *so, struct uio *uio, vsize_t todo)
{
	struct uvm_object *uobj = so->so_uobj;
	const off_t end = uio->uio_offset + (off_t)todo;
	off_t off, stop;
	bool there;
	int error;

	KASSERT(rw_lock_held(&so->so_lock));

	/* No holes, as far as one can tell. */
	if (uao_charged(uobj) == (uint64_t)round_page(so->so_size) >>
	    PAGE_SHIFT) {
		error = ubc_uiomove(uobj, uio, todo, UVM_ADV_SEQUENTIAL,
		    UBC_READ | UBC_PARTIALOK);
		if (error == 0)
			return 0;
	}

	while ((off = uio->uio_offset) < end) {
		stop = uao_extent(uobj, off, end, &there);
		if (!there) {
			error = uiomove(shm_zeropage,
			    MIN(stop - off, PAGE_SIZE), uio);
			if (error != 0)
				return error;
			continue;
		}
		error = ubc_uiomove(uobj, uio, stop - off, UVM_ADV_SEQUENTIAL,
		    UBC_READ | UBC_PARTIALOK);
		if (error == 0)
			continue;
		/*
		 * A page that nobody has written to may have become a hole
		 * since, and then there may have been no room for a new one.
		 */
		if (uio->uio_offset >= stop ||
		    (uao_extent(uobj, uio->uio_offset, stop, &there) == stop &&
		    there))
			return error;
	}
	return 0;
}

static int
shm_read(file_t *fp, off_t *offp, struct uio *uio, kauth_cred_t cred,
    int flags)
{
	struct shmobj *so = fp->f_shm;
	const krw_t op = (flags & FOF_UPDATE_OFFSET) ? RW_WRITER : RW_READER;
	const bool touch = uio->uio_resid > 0;	/* POSIX: nbyte > 0 */
	off_t off;
	vsize_t todo;
	int error = 0;

	rw_enter(&so->so_lock, op);
	off = *offp;
	if (off < 0) {
		error = SET_ERROR(EINVAL);
		goto out;
	}
	if (off < so->so_size) {
		uio->uio_offset = off;
		todo = MIN(uio->uio_resid, so->so_size - off);
		error = shm_copyout(so, uio, todo);
		if (flags & FOF_UPDATE_OFFSET)
			*offp = uio->uio_offset;
	}
out:
	rw_exit(&so->so_lock);
	if (error == 0 && touch)
		shm_touch(so, SHM_ATIME);
	return error;
}

/*
 * Copy in to where uio_offset says, up to end.  The pages are made before
 * they are written to, so that it is known how many there is room for.
 */
#define	SHM_WRITE_CHUNK	(16 * PAGE_SIZE)

static int
shm_copyin(struct shmobj *so, struct uio *uio, off_t end)
{
	off_t off, stop, got;
	int error, fillerror;

	KASSERT(rw_write_held(&so->so_lock));

	while ((off = uio->uio_offset) < end) {
		stop = MIN(end, (off_t)trunc_page(off) + SHM_WRITE_CHUNK);
		fillerror = uao_fill(so->so_uobj, off, stop, 0, &got);
		if (got > off) {
			error = ubc_uiomove(so->so_uobj, uio, got - off,
			    UVM_ADV_SEQUENTIAL, UBC_WRITE | UBC_PARTIALOK);
			if (error != 0)
				return error;
		}
		if (fillerror != 0)
			return fillerror;
	}
	return 0;
}

static int
shm_write(file_t *fp, off_t *offp, struct uio *uio, kauth_cred_t cred,
    int flags)
{
	struct shmobj *so = fp->f_shm;
	off_t off, end, oldsize, limit, room, keep;
	int error = 0;

	rw_enter(&so->so_lock, RW_WRITER);
	if (so->so_seals & SHM_SEAL_ANY_WRITE) {
		error = SET_ERROR(EPERM);
		goto out;
	}
	/* O_APPEND moves write(2), not pwrite(2) (POSIX). */
	off = (fp->f_flag & FAPPEND) && (flags & FOF_UPDATE_OFFSET) ?
	    so->so_size : *offp;
	if (off < 0) {
		error = SET_ERROR(EINVAL);
		goto out;
	}
	if (uio->uio_resid == 0)
		goto out;

	/*
	 * Each limit leaves what fits below it (POSIX: as many bytes as
	 * there is room for), and fails only when not one byte does: the
	 * largest size, the file size limit, a seal against growth, and in
	 * shm_copyin() the pages left in the name space.  To the first
	 * three, what is below the current size is always room.
	 */
	if (off >= SHM_MAXSIZE) {
		error = SET_ERROR(EFBIG);
		goto out;
	}
	end = off + (off_t)MIN((uint64_t)uio->uio_resid,
	    (uint64_t)(SHM_MAXSIZE - off));

	limit = (off_t)MIN(curproc->p_rlimit[RLIMIT_FSIZE].rlim_cur,
	    (rlim_t)SHM_MAXSIZE);
	if (end > limit && end > so->so_size) {
		room = MAX(limit, so->so_size);
		if (off >= room) {
			error = rlimit_fsize_fail();
			goto out;
		}
		end = room;
	}

	oldsize = so->so_size;
	if (end > so->so_size) {
		if (so->so_seals & F_SEAL_GROW) {
			if (off >= so->so_size) {
				error = SET_ERROR(EPERM);
				goto out;
			}
			end = so->so_size;
		} else
			shm_setsize_locked(so, end);
	}

	uio->uio_offset = off;
	error = shm_copyin(so, uio, end);
	if (error == ENOSPC && uio->uio_offset > off)
		error = 0;

	/*
	 * A short copy keeps only the growth it filled; none, when nothing
	 * was copied.  Below the seals: this undoes the call's own growth.
	 */
	if (so->so_size > oldsize) {
		keep = uio->uio_offset > off ?
		    MAX(oldsize, uio->uio_offset) : oldsize;
		if (keep < so->so_size)
			shm_setsize_locked(so, keep);
	}

	if (flags & FOF_UPDATE_OFFSET)
		*offp = uio->uio_offset;
	if (uio->uio_offset > off)
		shm_touch(so, SHM_MTIME | SHM_CTIME);
out:
	rw_exit(&so->so_lock);
	return error;
}

static int
shm_ioctl(file_t *fp, u_long cmd, void *data)
{
	struct shmobj *so = fp->f_shm;
	off_t n;

	switch (cmd) {
	case FIONBIO:
	case FIOASYNC:
		/* Memory never blocks and never signals. */
		return 0;

	case FIONREAD:
		rw_enter(&so->so_lock, RW_READER);
		n = so->so_size - fp->f_offset;
		rw_exit(&so->so_lock);
		*(int *)data = (int)MAX(0, MIN(n, INT_MAX));
		return 0;

	case FIONWRITE:
	case FIONSPACE:
		*(int *)data = 0;
		return 0;

	default:
		return SET_ERROR(EPASSTHROUGH);
	}
}

static int
shm_fcntl(file_t *fp, u_int cmd, void *data)
{
	struct shmobj *so = fp->f_shm;
	int seals, error = 0;

	switch (cmd) {
	case F_SETFL:
		/* O_NONBLOCK and O_ASYNC go to shm_ioctl. */
		return 0;

	case F_GETPATH:
		strlcpy(data, so->so_label, MAXPATHLEN);
		return 0;

	case F_ADD_SEALS:
		seals = *(int *)data;
		rw_enter(&so->so_lock, RW_WRITER);
		if (so->so_seals & F_SEAL_SEAL)
			error = SET_ERROR(EPERM);
		else if (seals & ~SHM_KNOWN_SEALS)
			error = SET_ERROR(EINVAL);
		else if ((fp->f_flag & FWRITE) == 0)
			error = SET_ERROR(EPERM);
		else if ((so->so_seals & F_SEAL_WRITE) == 0 &&
		    (seals & F_SEAL_WRITE) != 0 &&
		    so->so_uobj->uo_refs > 1) {
			/*
			 * Mappings hold the memory; refuse while any does.
			 * XXX only writable shared mappings matter.
			 */
			error = SET_ERROR(EBUSY);
		} else
			so->so_seals |= seals;
		rw_exit(&so->so_lock);
		return error;

	case F_GET_SEALS:
		rw_enter(&so->so_lock, RW_READER);
		*(int *)data = so->so_seals;
		rw_exit(&so->so_lock);
		return 0;

	default:
		return SET_ERROR(EINVAL);
	}
}

/* Like a regular file: always ready. */
static int
shm_poll(file_t *fp, int events)
{

	return events & (POLLIN | POLLOUT | POLLRDNORM | POLLWRNORM);
}

static int
shm_kqfilter(file_t *fp, struct knote *kn)
{

	switch (kn->kn_filter) {
	case EVFILT_READ:
	case EVFILT_WRITE:
		kn->kn_fop = &seltrue_filtops;
		return 0;
	default:
		return SET_ERROR(EINVAL);
	}
}

static int
shm_stat(file_t *fp, struct stat *st)
{
	struct shmobj *so = fp->f_shm;

	memset(st, 0, sizeof(*st));
	st->st_ino = so->so_ino;
	st->st_blksize = PAGE_SIZE;

	rw_enter(&so->so_lock, RW_READER);
	st->st_size = so->so_size;
	/* The pages in use, in memory or in swap. */
	st->st_blocks = (blkcnt_t)uao_charged(so->so_uobj) *
	    (PAGE_SIZE / S_BLKSIZE);
	rw_exit(&so->so_lock);

	mutex_enter(&so->so_mtx);
	st->st_mode = S_IFREG | so->so_mode;
	st->st_nlink = so->so_nlink;
	st->st_uid = so->so_uid;
	st->st_gid = so->so_gid;
	st->st_birthtimespec = so->so_btime;
	st->st_atimespec = so->so_atime;
	st->st_mtimespec = so->so_mtime;
	st->st_ctimespec = so->so_ctime;
	mutex_exit(&so->so_mtx);

	return 0;
}

static int
shm_close(file_t *fp)
{
	struct shmobj *so = fp->f_shm;

	fp->f_shm = NULL;
	shmobj_rele(so);
	return 0;
}

/*
 * The largest protection a mapping may have follows the open file, as
 * for a vnode: read with FREAD, write to a shared mapping with FWRITE and
 * no write seal, write to a private one always.
 */
static int
shm_mmap(file_t *fp, off_t *offp, size_t size, int prot, int *flagsp,
    int *advicep, struct uvm_object **uobjp, int *maxprotp)
{
	struct shmobj *so = fp->f_shm;
	vm_prot_t maxprot = VM_PROT_EXECUTE;
	int error = 0;

	/* uvm_mmap guarantees page-aligned offset and size.  */
	KASSERT(*offp == round_page(*offp));
	KASSERT(size == round_page(size));
	KASSERT(size > 0);

	rw_enter(&so->so_lock, RW_READER);

	if (*offp < 0) {
		error = SET_ERROR(EINVAL);
		goto out;
	}
	/*
	 * A mapping may reach past the end: its whole pages there give
	 * SIGBUS until the object grows over them (uao_set_bound).
	 */
	if ((uint64_t)size > (uint64_t)(__type_max(off_t) - *offp)) {
		error = SET_ERROR(EOVERFLOW);
		goto out;
	}

	if (fp->f_flag & FREAD)
		maxprot |= VM_PROT_READ;
	else if (prot & PROT_READ) {
		error = SET_ERROR(EACCES);
		goto out;
	}
	if (*flagsp & MAP_PRIVATE)
		maxprot |= VM_PROT_WRITE;
	else if ((fp->f_flag & FWRITE) == 0) {
		if (prot & PROT_WRITE) {
			error = SET_ERROR(EACCES);
			goto out;
		}
	} else if (so->so_seals & SHM_SEAL_ANY_WRITE) {
		if (prot & PROT_WRITE) {
			error = SET_ERROR(EPERM);
			goto out;
		}
	} else
		maxprot |= VM_PROT_WRITE;

	uao_reference(so->so_uobj);
	*uobjp = so->so_uobj;
	*maxprotp = maxprot;
	*advicep = UVM_ADV_RANDOM;
out:
	rw_exit(&so->so_lock);
	return error;
}

static int
shm_seek(file_t *fp, off_t delta, int whence, off_t *newoffp, int flags)
{
	struct shmobj *so = fp->f_shm;
	const krw_t op = (flags & FOF_UPDATE_OFFSET) ? RW_WRITER : RW_READER;
	off_t base, newoff;
	int error = 0;

	rw_enter(&so->so_lock, op);

	switch (whence) {
	case SEEK_CUR:
		base = fp->f_offset;
		break;
	case SEEK_END:
		base = so->so_size;
		break;
	case SEEK_SET:
		base = 0;
		break;
	case SEEK_DATA:
	case SEEK_HOLE:
		/*
		 * All data, then the virtual hole at the end; an offset
		 * before the start finds the first of either.
		 */
		if (delta >= so->so_size ||
		    (whence == SEEK_DATA && so->so_size == 0)) {
			error = SET_ERROR(ENXIO);
			goto out;
		}
		base = 0;
		delta = whence == SEEK_HOLE ? so->so_size : MAX(delta, 0);
		break;
	default:
		error = SET_ERROR(EINVAL);
		goto out;
	}

	if (delta > 0 ? base > __type_max(off_t) - delta : base + delta < 0) {
		error = SET_ERROR(delta > 0 ? EOVERFLOW : EINVAL);
		goto out;
	}
	newoff = base + delta;

	if (newoffp)
		*newoffp = newoff;
	if (flags & FOF_UPDATE_OFFSET)
		fp->f_offset = newoff;
out:
	rw_exit(&so->so_lock);
	return error;
}

static int
shm_fpathconf(file_t *fp, int name, register_t *retval)
{

	switch (name) {
	case _PC_FALLOC:
		*retval = 1;
		return 0;
	case _PC_FILESIZEBITS:
		*retval = 64;
		return 0;
	case _PC_LINK_MAX:
		*retval = 1;
		return 0;
	default:
		return SET_ERROR(EINVAL);
	}
}

/* Advice is accepted and has nothing to act on. */
static int
shm_posix_fadvise(file_t *fp, off_t offset, off_t len, int advice)
{

	if (offset < 0 || len < 0 ||
	    (len > 0 && __type_max(off_t) - offset < len))
		return SET_ERROR(EINVAL);
	switch (advice) {
	case POSIX_FADV_NORMAL:
	case POSIX_FADV_RANDOM:
	case POSIX_FADV_SEQUENTIAL:
	case POSIX_FADV_WILLNEED:
	case POSIX_FADV_DONTNEED:
	case POSIX_FADV_NOREUSE:
		return 0;
	default:
		return SET_ERROR(EINVAL);
	}
}

static int
shm_truncate(file_t *fp, off_t length)
{
	struct shmobj *so = fp->f_shm;
	bool changed;
	int error;

	if ((fp->f_flag & FWRITE) == 0)
		return SET_ERROR(EINVAL);

	rw_enter(&so->so_lock, RW_WRITER);
	changed = length != so->so_size;
	error = shm_fsizechk(so, length);
	if (error == 0)
		error = shm_resize_locked(so, length);
	rw_exit(&so->so_lock);
	/* POSIX: the times change when the size does. */
	if (error == 0 && changed)
		shm_touch(so, SHM_MTIME | SHM_CTIME);
	return error;
}

/*
 * Make the pages of the range, all or none, so that nothing done there
 * later fails for lack of room.  A range past the end extends the object,
 * which F_SEAL_GROW refuses.  A signal ends it: then the size is as before,
 * and below that some pages may have been made.
 */
static int
shm_fallocate(file_t *fp, off_t pos, off_t len)
{
	struct shmobj *so = fp->f_shm;
	const off_t end = pos + len;
	off_t oldsize, done;
	bool grow;
	int error = 0;

	rw_enter(&so->so_lock, RW_WRITER);
	oldsize = so->so_size;
	grow = end > oldsize;
	if (grow) {
		error = shm_fsizechk(so, end);
		if (error == 0)
			error = shm_resize_locked(so, end);
	}
	if (error == 0) {
		error = uao_fill(so->so_uobj, pos, end,
		    UAO_FILL_ALL | UAO_FILL_INTR, &done);
		if (error != 0 && grow)
			shm_setsize_locked(so, oldsize);
	}
	rw_exit(&so->so_lock);
	/* POSIX: the times change when the size does. */
	if (error == 0 && grow)
		shm_touch(so, SHM_MTIME | SHM_CTIME);
	return error;
}

static int
shm_chmod(file_t *fp, mode_t mode, struct lwp *l)
{
	struct shmobj *so = fp->f_shm;
	int error;

	mutex_enter(&so->so_mtx);
	error = kauth_authorize_system(l->l_cred, KAUTH_SYSTEM_POSIXSHM,
	    KAUTH_REQ_SYSTEM_POSIXSHM_CHMOD, so, NULL, NULL);
	if (error == 0) {
		so->so_mode = mode & ACCESSPERMS;
		getnanotime(&so->so_ctime);
	}
	mutex_exit(&so->so_mtx);
	return error;
}

/*
 * The mode holds no set-ID bits, so the two fchown calls do the same.
 */
static int
shm_chown(file_t *fp, uid_t uid, gid_t gid, struct lwp *l, int posix)
{
	struct shmobj *so = fp->f_shm;
	int error;

	mutex_enter(&so->so_mtx);
	error = kauth_authorize_system(l->l_cred, KAUTH_SYSTEM_POSIXSHM,
	    KAUTH_REQ_SYSTEM_POSIXSHM_CHOWN, so,
	    (void *)(uintptr_t)uid, (void *)(uintptr_t)gid);
	if (error == 0) {
		if (uid != (uid_t)-1)
			so->so_uid = uid;
		if (gid != (gid_t)-1)
			so->so_gid = gid;
		getnanotime(&so->so_ctime);
	}
	mutex_exit(&so->so_mtx);
	return error;
}

/*
 * Names.
 */

static struct shm_ns *
shm_ns_of(kauth_cred_t cred)
{

	return &shm_ns0;
}

/*
 * The process's root directory, referenced, for the names it sees:
 * NULL for the real root, so that chroot("/") changes nothing.
 */
static struct vnode *
shm_root(struct proc *p)
{
	struct cwdinfo *cwdi = p->p_cwdi;
	struct vnode *vp;

	rw_enter(&cwdi->cwdi_lock, RW_READER);
	vp = cwdi->cwdi_rdir;
	if (vp == rootvnode)
		vp = NULL;
	if (vp != NULL)
		vref(vp);
	rw_exit(&cwdi->cwdi_lock);
	return vp;
}

static void
shm_root_rele(struct vnode *vp)
{

	if (vp != NULL)
		vrele(vp);
}

/*
 * Copy in a name: leading slashes go (POSIX leaves a name without one
 * implementation-defined; this treats "x" and "/x" alike, as Linux does),
 * the rest must be a nonempty component without another slash.
 */
static int
shm_copyin_name(const char *uname, char *name, size_t *lenp)
{
	char *path, *p;
	size_t len;
	int error;

	path = PNBUF_GET();
	error = copyinstr(uname, path, MAXPATHLEN, NULL);
	if (error != 0)
		goto out;
	for (p = path; *p == '/'; p++)
		continue;
	len = strlen(p);
	if (len == 0 || strchr(p, '/') != NULL) {
		error = SET_ERROR(EINVAL);
		goto out;
	}
	if (len > NAME_MAX) {
		error = SET_ERROR(ENAMETOOLONG);
		goto out;
	}
	memcpy(name, p, len + 1);
	*lenp = len;
out:
	PNBUF_PUT(path);
	return error;
}

static struct shm_bucket *
shm_bucket(struct shm_ns *ns, struct vnode *root, const char *name,
    size_t len)
{
	uint32_t h;

	h = hash32_buf(&root, sizeof(root), HASH32_BUF_INIT);
	h = hash32_buf(name, len, h);
	return &ns->ns_hash[h & ns->ns_mask];
}

static struct shm_name *
shm_lookup(struct shm_ns *ns, struct vnode *root, const char *name,
    size_t len)
{
	struct shm_name *sn;

	KASSERT(rw_lock_held(&ns->ns_lock));

	LIST_FOREACH(sn, shm_bucket(ns, root, name, len), sn_hash) {
		if (sn->sn_root == root && sn->sn_len == len &&
		    memcmp(sn->sn_name, name, len) == 0) {
			/* NameLive: a name leads to a live, named object. */
			KASSERT(sn->sn_obj->so_refcnt > 0);
			KASSERT(sn->sn_obj->so_nlink == 1);
			return sn;
		}
	}
	return NULL;
}

/*
 * Take a reference to a named object for an open, if the credential may
 * have the access asked for.  Under the name space's lock, so that the
 * object cannot lose its last reference meanwhile.
 */
static int
shm_open_existing(struct shm_ns *ns, struct shmobj *so, kauth_cred_t cred,
    int acc)
{
	int error;

	KASSERT(rw_lock_held(&ns->ns_lock));

	mutex_enter(&so->so_mtx);
	error = kauth_authorize_system(cred, KAUTH_SYSTEM_POSIXSHM,
	    KAUTH_REQ_SYSTEM_POSIXSHM_OPEN, so, (void *)(uintptr_t)acc, NULL);
	mutex_exit(&so->so_mtx);
	if (error != 0)
		return SET_ERROR(EACCES);
	shmobj_ref(so);
	return 0;
}

#define	SHM_OPEN_FLAGS	(O_ACCMODE | O_CREAT | O_EXCL | O_TRUNC | \
			 O_CLOEXEC | O_CLOFORK | O_NOFOLLOW | O_NONBLOCK)

int
sys_shm_open(struct lwp *l, const struct sys_shm_open_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(const char *) name;
		syscallarg(int) oflag;
		syscallarg(mode_t) mode;
	} */
	const int oflag = SCARG(uap, oflag);
	kauth_cred_t cred = l->l_cred;
	struct proc *p = l->l_proc;
	struct shm_ns *ns;
	struct shm_name *sn, *newsn = NULL;
	struct shmobj *so = NULL, *newso = NULL;
	struct vnode *root;
	char name[NAME_MAX + 1], label[NAME_MAX + 2];
	size_t len;
	file_t *fp;
	int acc, error, fd;

	if (oflag & ~SHM_OPEN_FLAGS)
		return SET_ERROR(EINVAL);
	switch (oflag & O_ACCMODE) {
	case O_RDONLY:
		if (oflag & O_TRUNC)
			return SET_ERROR(EINVAL);
		acc = VREAD;
		break;
	case O_RDWR:
		acc = VREAD | VWRITE;
		break;
	default:
		return SET_ERROR(EINVAL);
	}

	error = shm_copyin_name(SCARG(uap, name), name, &len);
	if (error != 0)
		return error;

	RUN_ONCE(&shm_once, shm_init);
	ns = shm_ns_of(cred);

	error = fd_allocfile(&fp, &fd);
	if (error != 0)
		return error;
	root = shm_root(p);

	rw_enter(&ns->ns_lock, RW_READER);
	sn = shm_lookup(ns, root, name, len);
	if (sn != NULL) {
		if ((oflag & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL))
			error = SET_ERROR(EEXIST);
		else
			error = shm_open_existing(ns, sn->sn_obj, cred, acc);
		if (error == 0)
			so = sn->sn_obj;
	} else if ((oflag & O_CREAT) == 0)
		error = SET_ERROR(ENOENT);
	rw_exit(&ns->ns_lock);
	if (error != 0)
		goto fail;

	if (so == NULL) {
		/* Missed with O_CREAT: allocate, then insert unless beaten. */
		mutex_enter(&ns->ns_acct);
		if (ns->ns_objects >= ns->ns_maxobjects)
			error = SET_ERROR(ENOSPC);
		else
			ns->ns_objects++;
		mutex_exit(&ns->ns_acct);
		if (error != 0)
			goto fail;
		label[0] = '/';
		memcpy(label + 1, name, len + 1);
		newso = shmobj_create(cred,
		    SCARG(uap, mode) & ~p->p_cwdi->cwdi_cmask, label);
		KASSERT(newso->so_ns == ns);
		newso->so_counted = true;	/* the count taken above */
		newso->so_seals = F_SEAL_SEAL;
		newsn = kmem_alloc(sizeof(*newsn), KM_SLEEP);
		memcpy(newsn->sn_name, name, len + 1);
		newsn->sn_len = len;
		newsn->sn_root = root;

		rw_enter(&ns->ns_lock, RW_WRITER);
		sn = shm_lookup(ns, root, name, len);
		if (sn != NULL) {
			if (oflag & O_EXCL)
				error = SET_ERROR(EEXIST);
			else
				error = shm_open_existing(ns, sn->sn_obj, cred,
				    acc);
			if (error == 0)
				so = sn->sn_obj;
		} else {
			/* One reference for the name, one for the file. */
			newsn->sn_obj = newso;
			newso->so_nlink = 1;
			shmobj_ref(newso);
			LIST_INSERT_HEAD(shm_bucket(ns, root, name, len),
			    newsn, sn_hash);
			ns->ns_count++;
			so = newso;
			newso = NULL;
			newsn = NULL;
			root = NULL;	/* the name holds it now */
		}
		rw_exit(&ns->ns_lock);
		if (newso != NULL)
			shmobj_rele(newso);
		if (newsn != NULL)
			kmem_free(newsn, sizeof(*newsn));
		if (error != 0)
			goto fail;
	}

	if (oflag & O_TRUNC) {
		rw_enter(&so->so_lock, RW_WRITER);
		error = shm_resize_locked(so, 0);
		rw_exit(&so->so_lock);
		if (error != 0) {
			shmobj_rele(so);
			goto fail;
		}
		shm_touch(so, SHM_MTIME | SHM_CTIME);
	}

	fp->f_flag = FREAD | ((acc & VWRITE) ? FWRITE : 0) |
	    (oflag & O_NONBLOCK ? FNONBLOCK : 0);
	fp->f_type = DTYPE_SHM;
	fp->f_ops = &shmobj_fileops;
	fp->f_shm = so;
	/* POSIX: FD_CLOEXEC is set, whatever oflag says. */
	fd_set_exclose(l, fd, true);
	fd_set_foclose(l, fd, (oflag & O_CLOFORK) != 0);
	fd_affix(p, fp, fd);

	shm_root_rele(root);
	*retval = fd;
	return 0;

fail:
	shm_root_rele(root);
	fd_abort(p, fp, fd);
	return error;
}

int
sys_shm_unlink(struct lwp *l, const struct sys_shm_unlink_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(const char *) name;
	} */
	kauth_cred_t cred = l->l_cred;
	struct shm_ns *ns;
	struct shm_name *sn;
	struct shmobj *so;
	struct vnode *root;
	char name[NAME_MAX + 1];
	size_t len;
	int error;

	error = shm_copyin_name(SCARG(uap, name), name, &len);
	if (error != 0)
		return error;

	RUN_ONCE(&shm_once, shm_init);
	ns = shm_ns_of(cred);
	root = shm_root(l->l_proc);

	rw_enter(&ns->ns_lock, RW_WRITER);
	sn = shm_lookup(ns, root, name, len);
	if (sn == NULL) {
		rw_exit(&ns->ns_lock);
		shm_root_rele(root);
		return SET_ERROR(ENOENT);
	}
	so = sn->sn_obj;
	mutex_enter(&so->so_mtx);
	error = kauth_authorize_system(cred, KAUTH_SYSTEM_POSIXSHM,
	    KAUTH_REQ_SYSTEM_POSIXSHM_UNLINK, so, NULL, NULL);
	if (error == 0) {
		so->so_nlink = 0;
		getnanotime(&so->so_ctime);
	}
	mutex_exit(&so->so_mtx);
	if (error != 0) {
		rw_exit(&ns->ns_lock);
		shm_root_rele(root);
		return SET_ERROR(EACCES);
	}
	LIST_REMOVE(sn, sn_hash);
	ns->ns_count--;
	rw_exit(&ns->ns_lock);
	shm_root_rele(root);	/* only compared; the name holds its own */

	/* Only the name's reference: opens and mappings keep the object. */
	shm_root_rele(sn->sn_root);
	kmem_free(sn, sizeof(*sn));
	shmobj_rele(so);
	return 0;
}

/*
 * kern.posix.shm_*: the caller's name space, its use and its limits.
 * Each node's data pointer says which value it is.
 */
enum shm_sysctl { SHM_NAMES, SHM_OBJECTS, SHM_BYTES, SHM_MAXOBJECTS,
    SHM_MAXBYTES, SHM_NSYSCTL };

static u_quad_t shm_sysctl_which[SHM_NSYSCTL] = { SHM_NAMES, SHM_OBJECTS,
    SHM_BYTES, SHM_MAXOBJECTS, SHM_MAXBYTES };

static int
sysctl_kern_posix_shm(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	const int which = (int)*(const u_quad_t *)rnode->sysctl_data;
	struct shm_ns *ns;
	quad_t val;
	int error;

	RUN_ONCE(&shm_once, shm_init);
	ns = shm_ns_of(l->l_cred);

	switch (which) {
	case SHM_NAMES:
		rw_enter(&ns->ns_lock, RW_READER);
		val = ns->ns_count;
		rw_exit(&ns->ns_lock);
		break;
	case SHM_BYTES:
		shm_ns_settle(ns);
		val = ptoa(ns->ns_pages);
		shm_ns_unsettle(ns);
		break;
	default:
		mutex_enter(&ns->ns_acct);
		val = which == SHM_OBJECTS ? ns->ns_objects :
		    which == SHM_MAXOBJECTS ? ns->ns_maxobjects :
		    ns->ns_maxbytes;
		mutex_exit(&ns->ns_acct);
		break;
	}

	node.sysctl_data = &val;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error != 0 || newp == NULL)
		return error;
	if (val < 0)
		return SET_ERROR(EINVAL);

	/*
	 * Lowering a limit below the use refuses only new use.  No CPU may
	 * have credit from before.
	 */
	shm_ns_settle(ns);
	if (which == SHM_MAXOBJECTS)
		ns->ns_maxobjects = val;
	else
		ns->ns_maxbytes = val;
	shm_ns_unsettle(ns);
	return 0;
}

SYSCTL_SETUP(sysctl_kern_posix_shm_setup, "kern.posix.shm_* sysctls")
{
	static const struct {
		const char *name, *descr;
		bool writable;
	} nodes[SHM_NSYSCTL] = {
		[SHM_NAMES] = { "shm_names",
		    "Names of POSIX shared memory objects", false },
		[SHM_OBJECTS] = { "shm_objects",
		    "POSIX shared memory objects, named or once named",
		    false },
		[SHM_BYTES] = { "shm_bytes",
		    "Memory and swap in use by shared memory objects",
		    false },
		[SHM_MAXOBJECTS] = { "shm_maxobjects",
		    "Most POSIX shared memory objects", true },
		[SHM_MAXBYTES] = { "shm_maxbytes",
		    "Most memory and swap for shared memory objects", true },
	};
	const struct sysctlnode *rnode;
	size_t i;

	if (sysctl_createv(clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "posix", SYSCTL_DESCR("POSIX options"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL) != 0)
		return;
	for (i = 0; i < SHM_NSYSCTL; i++) {
		(void)sysctl_createv(clog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT | (nodes[i].writable ?
		    CTLFLAG_READWRITE : CTLFLAG_READONLY),
		    CTLTYPE_QUAD, nodes[i].name, SYSCTL_DESCR(nodes[i].descr),
		    sysctl_kern_posix_shm, 0, &shm_sysctl_which[i], 0,
		    CTL_CREATE, CTL_EOL);
	}
}
