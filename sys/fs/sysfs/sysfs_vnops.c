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
 * sysfs, the file system: vnode operations.  See sysfs.h.
 *
 * Reading a text file calls its function once per pass, not once per
 * read(2): a read at offset 0 gets fresh text, and what follows at later
 * offsets comes from the same text.  Otherwise a value that grows a
 * digit between a program's first read and the one that finds the end
 * would come out with a character too many.  Vnode operations do not
 * see the open file, so the text is remembered per reading thread.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/dirent.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/kauth.h>
#include <sys/kmem.h>
#include <sys/lwp.h>
#include <sys/malloc.h>
#include <sys/mount.h>
#include <sys/namei.h>
#include <sys/proc.h>
#include <sys/stat.h>
#include <sys/systm.h>
#include <sys/vnode.h>

#include <miscfs/genfs/genfs.h>

#include <fs/sysfs/sysfs.h>

/* Threads whose text a file remembers; the oldest makes room.  */
#define	SYSFS_NSNAPS	16

static int
sysfs_lookup(void *v)
{
	struct vop_lookup_v2_args /* {
		struct vnode *a_dvp;
		struct vnode **a_vpp;
		struct componentname *a_cnp;
	} */ *ap = v;
	struct vnode *dvp = ap->a_dvp;
	struct componentname *cnp = ap->a_cnp;
	struct sysfs_node *dir = VTOSYSFS(dvp);
	struct sysfs_node *sn;
	int error;

	*ap->a_vpp = NULL;
	if (dvp->v_type != VDIR)
		return ENOTDIR;
	error = VOP_ACCESS(dvp, VEXEC, cnp->cn_cred);
	if (error)
		return error;
	if ((cnp->cn_flags & ISLASTCN) &&
	    (cnp->cn_nameiop == DELETE || cnp->cn_nameiop == RENAME))
		return EROFS;
	if (cnp->cn_namelen == 1 && cnp->cn_nameptr[0] == '.') {
		vref(dvp);
		*ap->a_vpp = dvp;
		return 0;
	}

	mutex_enter(&sysfs_lock);
	if (cnp->cn_flags & ISDOTDOT) {
		sn = dir->sn_parent;
		if (sn != NULL && sn->sn_dead)
			sn = NULL;
	} else {
		sn = sysfs_node_find(dir, cnp->cn_nameptr, cnp->cn_namelen);
	}
	if (sn != NULL)
		sn->sn_refs++;
	mutex_exit(&sysfs_lock);
	if (sn == NULL) {
		return (cnp->cn_flags & ISLASTCN) &&
		    cnp->cn_nameiop == CREATE ? EROFS : ENOENT;
	}
	error = vcache_get(dvp->v_mount, &sn, sizeof(sn), ap->a_vpp);
	sysfs_node_rele(sn);
	/*
	 * Lookups do not use it, since nodes go away behind the back of
	 * the name cache, but it knows the way from a file to its name.
	 */
	if (error == 0 && (cnp->cn_flags & ISDOTDOT) == 0) {
		cache_enter(dvp, *ap->a_vpp, cnp->cn_nameptr,
		    cnp->cn_namelen, cnp->cn_flags);
	}
	return error;
}

static int
sysfs_open(void *v)
{
	struct vop_open_args /* {
		struct vnode *a_vp;
		int a_mode;
		kauth_cred_t a_cred;
	} */ *ap = v;

	return (ap->a_mode & FWRITE) ? EROFS : 0;
}

/* Take the calling thread's text off the file's list.  */
static struct sysfs_snapshot *
sysfs_snapshot_take(struct sysfs_node *sn)
{
	const struct lwp *l = curlwp;
	struct sysfs_snapshot *ss;

	mutex_enter(&sysfs_lock);
	TAILQ_FOREACH(ss, &sn->sn_snaps, ss_entry) {
		if (ss->ss_pid == l->l_proc->p_pid && ss->ss_lid == l->l_lid) {
			TAILQ_REMOVE(&sn->sn_snaps, ss, ss_entry);
			sn->sn_nsnaps--;
			break;
		}
	}
	mutex_exit(&sysfs_lock);
	return ss;
}

static void
sysfs_snapshot_free(struct sysfs_snapshot *ss)
{

	if (ss != NULL)
		kmem_free(ss, sizeof(*ss) + ss->ss_len);
}

static void
sysfs_snapshot_put(struct sysfs_node *sn, struct sysfs_snapshot *ss)
{
	struct sysfs_snapshot *old = NULL;

	mutex_enter(&sysfs_lock);
	if (sn->sn_nsnaps == SYSFS_NSNAPS) {
		old = TAILQ_FIRST(&sn->sn_snaps);
		TAILQ_REMOVE(&sn->sn_snaps, old, ss_entry);
		sn->sn_nsnaps--;
	}
	TAILQ_INSERT_TAIL(&sn->sn_snaps, ss, ss_entry);
	sn->sn_nsnaps++;
	mutex_exit(&sysfs_lock);
	sysfs_snapshot_free(old);
}

static int
sysfs_close(void *v)
{
	struct vop_close_args /* {
		struct vnode *a_vp;
		int a_fflag;
		kauth_cred_t a_cred;
	} */ *ap = v;

	if (ap->a_vp->v_type == VREG)
		sysfs_snapshot_free(sysfs_snapshot_take(VTOSYSFS(ap->a_vp)));
	return 0;
}

static int
sysfs_access(void *v)
{
	struct vop_access_args /* {
		struct vnode *a_vp;
		accmode_t a_accmode;
		kauth_cred_t a_cred;
	} */ *ap = v;
	struct vnode *vp = ap->a_vp;
	const struct sysfs_node *sn = VTOSYSFS(vp);

	if (ap->a_accmode & VWRITE)
		return EROFS;
	return kauth_authorize_vnode(ap->a_cred,
	    KAUTH_ACCESS_ACTION(ap->a_accmode, vp->v_type, sn->sn_mode),
	    vp, NULL, genfs_can_access(vp, ap->a_cred, 0, 0, sn->sn_mode,
	    NULL, ap->a_accmode));
}

static int
sysfs_getattr(void *v)
{
	struct vop_getattr_args /* {
		struct vnode *a_vp;
		struct vattr *a_vap;
		kauth_cred_t a_cred;
	} */ *ap = v;
	struct vnode *vp = ap->a_vp;
	struct sysfs_node *sn = VTOSYSFS(vp);
	struct vattr *vap = ap->a_vap;
	char *path;

	vattr_null(vap);
	vap->va_type = vp->v_type;
	vap->va_mode = sn->sn_mode;
	vap->va_uid = 0;
	vap->va_gid = 0;
	vap->va_fsid = vp->v_mount->mnt_stat.f_fsidx.__fsid_val[0];
	vap->va_fileid = sn->sn_id;
	vap->va_gen = 0;
	vap->va_flags = 0;
	vap->va_rdev = VNOVAL;
	vap->va_blocksize = PAGE_SIZE;
	vap->va_atime = vap->va_mtime = vap->va_ctime = vap->va_birthtime =
	    sn->sn_time;
	vap->va_bytes = 0;
	vap->va_filerev = 0;
	vap->va_vaflags = 0;
	vap->va_nlink = 1;
	vap->va_size = sn->sn_size;
	switch (vp->v_type) {
	case VDIR:
		mutex_enter(&sysfs_lock);
		vap->va_nlink = 2 + sn->sn_nsubdirs;
		mutex_exit(&sysfs_lock);
		break;
	case VLNK:
		path = kmem_alloc(MAXPATHLEN, KM_SLEEP);
		if (sysfs_node_linkpath(sn, path, MAXPATHLEN) == 0)
			vap->va_size = strlen(path);
		kmem_free(path, MAXPATHLEN);
		break;
	default:
		break;
	}
	return 0;
}

static int
sysfs_setattr(void *v)
{

	return EROFS;
}

static int
sysfs_read_text(struct sysfs_node *sn, struct uio *uio)
{
	struct sysfs_snapshot *ss;
	char *page;
	size_t len = 0;
	int error;

	ss = sysfs_snapshot_take(sn);
	if (ss == NULL || uio->uio_offset == 0) {
		sysfs_snapshot_free(ss);
		page = sysfs_page_get();
		error = sysfs_node_enter(sn);
		if (error) {
			sysfs_page_put(page);
			return error;
		}
		error = (*sn->sn_ops->sfo_show)(sn->sn_arg0, sn->sn_arg1,
		    page, &len);
		sysfs_node_exit(sn);
		if (error) {
			sysfs_page_put(page);
			return error;
		}
		if (len > PAGE_SIZE) {
			printf("sysfs: %s: %zu bytes of text\n", sn->sn_name,
			    len);
			len = PAGE_SIZE;
		}
		ss = kmem_alloc(sizeof(*ss) + len, KM_SLEEP);
		ss->ss_pid = curproc->p_pid;
		ss->ss_lid = curlwp->l_lid;
		ss->ss_len = len;
		memcpy(ss->ss_text, page, len);
		sysfs_page_put(page);
	}
	if ((size_t)uio->uio_offset >= ss->ss_len) {
		/* The end, seen by the reader: done with this text.  */
		sysfs_snapshot_free(ss);
		return 0;
	}
	error = uiomove(ss->ss_text + uio->uio_offset,
	    MIN(uio->uio_resid, ss->ss_len - uio->uio_offset), uio);
	sysfs_snapshot_put(sn, ss);
	return error;
}

static int
sysfs_read_bytes(struct sysfs_node *sn, struct uio *uio)
{
	char *page;
	size_t len, want;
	int error = 0;

	page = sysfs_page_get();
	while (uio->uio_resid > 0) {
		want = MIN(uio->uio_resid, PAGE_SIZE);
		if (sn->sn_size != 0) {
			if ((size_t)uio->uio_offset >= sn->sn_size)
				break;
			want = MIN(want, sn->sn_size - uio->uio_offset);
		}
		len = want;
		if ((error = sysfs_node_enter(sn)) != 0)
			break;
		error = (*sn->sn_ops->sfo_read)(sn->sn_arg0, sn->sn_arg1,
		    page, uio->uio_offset, &len);
		sysfs_node_exit(sn);
		if (error || len == 0)
			break;
		KASSERTMSG(len <= want, "%s: %zu > %zu", sn->sn_name, len,
		    want);
		error = uiomove(page, len, uio);
		if (error || len < want)
			break;
	}
	sysfs_page_put(page);
	return error;
}

static int
sysfs_read(void *v)
{
	struct vop_read_args /* {
		struct vnode *a_vp;
		struct uio *a_uio;
		int a_ioflag;
		kauth_cred_t a_cred;
	} */ *ap = v;
	struct sysfs_node *sn = VTOSYSFS(ap->a_vp);
	struct uio *uio = ap->a_uio;

	if (ap->a_vp->v_type == VDIR)
		return EISDIR;
	if (ap->a_vp->v_type != VREG)
		return EINVAL;
	if (uio->uio_offset < 0)
		return EINVAL;
	if (uio->uio_resid == 0)
		return 0;
	if (sn->sn_ops->sfo_show != NULL)
		return sysfs_read_text(sn, uio);
	if (sn->sn_ops->sfo_read != NULL)
		return sysfs_read_bytes(sn, uio);
	return EIO;
}

static int
sysfs_readlink(void *v)
{
	struct vop_readlink_args /* {
		struct vnode *a_vp;
		struct uio *a_uio;
		kauth_cred_t a_cred;
	} */ *ap = v;
	char *path;
	int error;

	path = kmem_alloc(MAXPATHLEN, KM_SLEEP);
	error = sysfs_node_linkpath(VTOSYSFS(ap->a_vp), path, MAXPATHLEN);
	if (error == 0)
		error = uiomove(path, MIN(strlen(path), ap->a_uio->uio_resid),
		    ap->a_uio);
	kmem_free(path, MAXPATHLEN);
	return error;
}

/*
 * An offset in a directory is the lowest file number still to come,
 * after 0 and 1 for "." and "..": children are in the order of their
 * numbers, and new ones come last, so entries that come and go between
 * two calls disturb nothing.
 */
static int
sysfs_readdir(void *v)
{
	struct vop_readdir_args /* {
		struct vnode *a_vp;
		struct uio *a_uio;
		kauth_cred_t a_cred;
		int *a_eofflag;
		off_t **a_cookies;
		int *a_ncookies;
	} */ *ap = v;
	struct sysfs_node *dir = VTOSYSFS(ap->a_vp);
	struct sysfs_node *sn;
	struct uio *uio = ap->a_uio;
	struct dirent *dp;
	off_t *cookies = NULL;
	size_t maxcookies = 0, ncookies = 0;
	off_t off, next;
	bool eof = false;
	int error = 0;

	if (ap->a_vp->v_type != VDIR)
		return ENOTDIR;
	if (uio->uio_offset < 0)
		return EINVAL;
	if (ap->a_ncookies != NULL) {
		maxcookies = uio->uio_resid / _DIRENT_MINSIZE((struct dirent *)0)
		    + 1;
		cookies = malloc(maxcookies * sizeof(*cookies), M_TEMP,
		    M_WAITOK);
	}

	dp = kmem_alloc(sizeof(*dp), KM_SLEEP);
	for (off = uio->uio_offset;; off = next) {
		memset(dp, 0, sizeof(*dp));
		if (off < 2) {
			mutex_enter(&sysfs_lock);
			dp->d_fileno = off == 0 || dir->sn_parent == NULL ?
			    dir->sn_id : dir->sn_parent->sn_id;
			mutex_exit(&sysfs_lock);
			dp->d_type = DT_DIR;
			dp->d_namlen = off + 1;
			memcpy(dp->d_name, "..", dp->d_namlen);
			next = off + 1;
		} else {
			mutex_enter(&sysfs_lock);
			TAILQ_FOREACH(sn, &dir->sn_children, sn_entry) {
				if (sn->sn_id >= (uint64_t)off)
					break;
			}
			if (sn == NULL) {
				mutex_exit(&sysfs_lock);
				eof = true;
				break;
			}
			dp->d_fileno = sn->sn_id;
			dp->d_type = vtype2dt(sn->sn_type);
			dp->d_namlen = sn->sn_namelen;
			memcpy(dp->d_name, sn->sn_name, sn->sn_namelen);
			next = sn->sn_id + 1;
			mutex_exit(&sysfs_lock);
		}
		dp->d_reclen = _DIRENT_SIZE(dp);
		if (dp->d_reclen > uio->uio_resid) {
			if (off == uio->uio_offset)
				error = EINVAL;	/* not even one fits */
			break;
		}
		/* uiomove counts uio_offset up in bytes; set it below.  */
		error = uiomove(dp, dp->d_reclen, uio);
		if (error)
			break;
		if (cookies != NULL) {
			KASSERT(ncookies < maxcookies);
			cookies[ncookies++] = next;
		}
	}
	kmem_free(dp, sizeof(*dp));
	uio->uio_offset = off;
	if (ap->a_eofflag != NULL)
		*ap->a_eofflag = eof;
	if (cookies != NULL) {
		if (error) {
			free(cookies, M_TEMP);
			cookies = NULL;
			ncookies = 0;
		}
		*ap->a_cookies = cookies;
		*ap->a_ncookies = ncookies;
	}
	return error;
}

static int
sysfs_inactive(void *v)
{
	struct vop_inactive_v2_args /* {
		struct vnode *a_vp;
		bool *a_recycle;
	} */ *ap = v;
	struct sysfs_node *sn = VTOSYSFS(ap->a_vp);
	TAILQ_HEAD(, sysfs_snapshot) snaps = TAILQ_HEAD_INITIALIZER(snaps);
	struct sysfs_snapshot *ss;

	mutex_enter(&sysfs_lock);
	*ap->a_recycle = sn->sn_dead;
	TAILQ_CONCAT(&snaps, &sn->sn_snaps, ss_entry);
	sn->sn_nsnaps = 0;
	mutex_exit(&sysfs_lock);
	while ((ss = TAILQ_FIRST(&snaps)) != NULL) {
		TAILQ_REMOVE(&snaps, ss, ss_entry);
		sysfs_snapshot_free(ss);
	}
	return 0;
}

static int
sysfs_reclaim(void *v)
{
	struct vop_reclaim_v2_args /* {
		struct vnode *a_vp;
	} */ *ap = v;
	struct vnode *vp = ap->a_vp;
	struct sysfs_node *sn = VTOSYSFS(vp);

	VOP_UNLOCK(vp);
	/* The key was in v_data; vcache is done with it.  */
	vp->v_data = NULL;
	sysfs_node_rele(sn);
	return 0;
}

static int
sysfs_print(void *v)
{
	struct vop_print_args /* {
		struct vnode *a_vp;
	} */ *ap = v;
	const struct sysfs_node *sn = VTOSYSFS(ap->a_vp);

	printf("tag VT_SYSFS, node %" PRIu64 " \"%s\"%s, %u refs, "
	    "%u calls\n", sn->sn_id, sn->sn_name,
	    sn->sn_dead ? " (removed)" : "", sn->sn_refs, sn->sn_active);
	return 0;
}

int (**sysfs_vnodeop_p)(void *);
static const struct vnodeopv_entry_desc sysfs_vnodeop_entries[] = {
	{ &vop_default_desc, vn_default_error },
	{ &vop_parsepath_desc, genfs_parsepath },
	{ &vop_lookup_desc, sysfs_lookup },
	{ &vop_create_desc, genfs_eopnotsupp },
	{ &vop_mknod_desc, genfs_eopnotsupp },
	{ &vop_open_desc, sysfs_open },
	{ &vop_close_desc, sysfs_close },
	{ &vop_access_desc, sysfs_access },
	{ &vop_accessx_desc, genfs_accessx },
	{ &vop_getattr_desc, sysfs_getattr },
	{ &vop_setattr_desc, sysfs_setattr },
	{ &vop_read_desc, sysfs_read },
	{ &vop_write_desc, genfs_eopnotsupp },
	{ &vop_fallocate_desc, genfs_eopnotsupp },
	{ &vop_fdiscard_desc, genfs_eopnotsupp },
	{ &vop_ioctl_desc, genfs_enoioctl },
	{ &vop_fcntl_desc, genfs_fcntl },
	{ &vop_poll_desc, genfs_poll },
	{ &vop_kqfilter_desc, genfs_kqfilter },
	{ &vop_revoke_desc, genfs_revoke },
	{ &vop_mmap_desc, genfs_eopnotsupp },
	{ &vop_fsync_desc, genfs_nullop },
	{ &vop_seek_desc, genfs_seek },
	{ &vop_remove_desc, genfs_eopnotsupp },
	{ &vop_link_desc, genfs_erofs_link },
	{ &vop_rename_desc, genfs_eopnotsupp },
	{ &vop_mkdir_desc, genfs_eopnotsupp },
	{ &vop_rmdir_desc, genfs_eopnotsupp },
	{ &vop_symlink_desc, genfs_erofs_symlink },
	{ &vop_readdir_desc, sysfs_readdir },
	{ &vop_readlink_desc, sysfs_readlink },
	{ &vop_abortop_desc, genfs_abortop },
	{ &vop_inactive_desc, sysfs_inactive },
	{ &vop_reclaim_desc, sysfs_reclaim },
	{ &vop_lock_desc, genfs_lock },
	{ &vop_unlock_desc, genfs_unlock },
	{ &vop_bmap_desc, genfs_eopnotsupp },
	{ &vop_strategy_desc, genfs_badop },
	{ &vop_print_desc, sysfs_print },
	{ &vop_islocked_desc, genfs_islocked },
	{ &vop_pathconf_desc, genfs_pathconf },
	{ &vop_advlock_desc, genfs_einval },
	{ &vop_bwrite_desc, genfs_eopnotsupp },
	{ &vop_putpages_desc, genfs_null_putpages },
	{ NULL, NULL }
};
const struct vnodeopv_desc sysfs_vnodeop_opv_desc =
	{ &sysfs_vnodeop_p, sysfs_vnodeop_entries };
