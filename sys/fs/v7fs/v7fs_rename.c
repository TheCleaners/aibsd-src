/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Rename for v7fs, on genfs_sane_rename: both directories and both
 * files are locked, and looked up again under the locks, before
 * anything is changed.  A directory's inode is held in its vnode, so
 * changing a directory that is not locked loses updates and can leave
 * ".." entries that lead in a circle.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");
#if defined _KERNEL_OPT
#include "opt_v7fs.h"
#endif

#include <sys/param.h>
#include <sys/kauth.h>
#include <sys/mount.h>
#include <sys/namei.h>
#include <sys/vnode.h>

#include <uvm/uvm_extern.h>

#include <miscfs/genfs/genfs.h>

#include <fs/v7fs/v7fs.h>
#include <fs/v7fs/v7fs_impl.h>
#include <fs/v7fs/v7fs_inode.h>
#include <fs/v7fs/v7fs_dirent.h>
#include <fs/v7fs/v7fs_file.h>
#include <fs/v7fs/v7fs_extern.h>

static struct v7fs_inode *
v7fs_vtoi(struct vnode *vp)
{

	return &((struct v7fs_node *)vp->v_data)->inode;
}

/* Has the directory been removed, while somebody still refers to it? */
static bool
v7fs_rmdired_p(struct vnode *vp)
{

	KASSERT(VOP_ISLOCKED(vp) == LK_EXCLUSIVE);
	KASSERT(vp->v_type == VDIR);

	return v7fs_inode_nlink(v7fs_vtoi(vp)) == 0;
}

static bool
v7fs_gro_directory_empty_p(struct mount *mp, kauth_cred_t cred,
    struct vnode *vp, struct vnode *dvp)
{

	KASSERT(VOP_ISLOCKED(vp) == LK_EXCLUSIVE);

	/* "." and ".."; removed entries leave no holes. */
	return v7fs_inode_filesize(v7fs_vtoi(vp)) ==
	    sizeof(struct v7fs_dirent) * 2;
}

static int
v7fs_gro_rename_check_possible(struct mount *mp,
    struct vnode *fdvp, struct vnode *fvp,
    struct vnode *tdvp, struct vnode *tvp)
{

	return 0;
}

static int
v7fs_gro_rename_check_permitted(struct mount *mp, kauth_cred_t cred,
    struct vnode *fdvp, struct vnode *fvp,
    struct vnode *tdvp, struct vnode *tvp)
{
	const struct v7fs_inode *fdi = v7fs_vtoi(fdvp), *tdi = v7fs_vtoi(tdvp);

	return genfs_ufslike_rename_check_permitted(cred,
	    fdvp, fdi->mode, fdi->uid, fvp, v7fs_vtoi(fvp)->uid,
	    tdvp, tdi->mode, tdi->uid, tvp, tvp ? v7fs_vtoi(tvp)->uid : 0);
}

static int
v7fs_gro_remove_check_possible(struct mount *mp,
    struct vnode *dvp, struct vnode *vp)
{

	return 0;
}

static int
v7fs_gro_remove_check_permitted(struct mount *mp, kauth_cred_t cred,
    struct vnode *dvp, struct vnode *vp)
{
	const struct v7fs_inode *di = v7fs_vtoi(dvp);

	return genfs_ufslike_remove_check_permitted(cred,
	    dvp, di->mode, di->uid, vp, v7fs_vtoi(vp)->uid);
}

/* Read back the inode of a file whose link count changed on disk. */
static int
v7fs_reload(struct v7fs_self *fs, struct vnode *vp, nlink_t *nlinkp)
{
	struct v7fs_inode *inode = v7fs_vtoi(vp);
	int error;

	error = v7fs_inode_load(fs, inode, inode->inode_number);
	if (error)
		return error;
	uvm_vnp_setsize(vp, v7fs_inode_filesize(inode));
	*nlinkp = v7fs_inode_nlink(inode);

	return 0;
}

static int
v7fs_gro_rename(struct mount *mp, kauth_cred_t cred,
    struct vnode *fdvp, struct componentname *fcnp,
    void *fde, struct vnode *fvp,
    struct vnode *tdvp, struct componentname *tcnp,
    void *tde, struct vnode *tvp, nlink_t *tvp_nlinkp)
{
	struct v7fs_self *fs = VFSTOV7FS(mp)->core;
	int error;

	KASSERT(fdvp != fvp);
	KASSERT(tdvp != tvp);
	KASSERT(fvp != tvp);
	KASSERT(VOP_ISLOCKED(fdvp) == LK_EXCLUSIVE);
	KASSERT(VOP_ISLOCKED(fvp) == LK_EXCLUSIVE);
	KASSERT(VOP_ISLOCKED(tdvp) == LK_EXCLUSIVE);
	KASSERT((tvp == NULL) || (VOP_ISLOCKED(tvp) == LK_EXCLUSIVE));

	error = v7fs_file_rename(fs,
	    v7fs_vtoi(fdvp), fcnp->cn_nameptr, fcnp->cn_namelen,
	    v7fs_vtoi(tdvp), tcnp->cn_nameptr, tcnp->cn_namelen);

	/* The target may be gone even if a later step failed. */
	if (tvp != NULL) {
		int error1 = v7fs_reload(fs, tvp, tvp_nlinkp);

		if (error == 0)
			error = error1;
	}
	uvm_vnp_setsize(tdvp, v7fs_inode_filesize(v7fs_vtoi(tdvp)));
	uvm_vnp_setsize(fdvp, v7fs_inode_filesize(v7fs_vtoi(fdvp)));

	return error;
}

static int
v7fs_gro_remove(struct mount *mp, kauth_cred_t cred,
    struct vnode *dvp, struct componentname *cnp, void *de,
    struct vnode *vp, nlink_t *tvp_nlinkp)
{
	struct v7fs_self *fs = VFSTOV7FS(mp)->core;
	int error;

	KASSERT(vp->v_type != VDIR);
	KASSERT(VOP_ISLOCKED(dvp) == LK_EXCLUSIVE);
	KASSERT(VOP_ISLOCKED(vp) == LK_EXCLUSIVE);

	error = v7fs_file_deallocate(fs, v7fs_vtoi(dvp), cnp->cn_nameptr,
	    cnp->cn_namelen);
	uvm_vnp_setsize(dvp, v7fs_inode_filesize(v7fs_vtoi(dvp)));
	if (error)
		return error;

	return v7fs_reload(fs, vp, tvp_nlinkp);
}

static int
v7fs_gro_lookup(struct mount *mp, struct vnode *dvp,
    struct componentname *cnp, void *de_ret, struct vnode **vp_ret)
{
	struct vnode *vp;
	int error;

	KASSERT(VOP_ISLOCKED(dvp) == LK_EXCLUSIVE);

	cnp->cn_flags &= ~MODMASK;
	cnp->cn_flags |= LOCKPARENT | LOCKLEAF;

	error = relookup(dvp, &vp, cnp, 0);
	if (error)
		return error;
	if (vp == NULL)
		return ENOENT;

	/* The caller locks the files itself, in its own order. */
	VOP_UNLOCK(vp);
	*vp_ret = vp;

	return 0;
}

static int
v7fs_gro_lock_directory(struct mount *mp, struct vnode *vp)
{
	int error;

	error = vn_lock(vp, LK_EXCLUSIVE);
	if (error)
		return error;
	if (v7fs_rmdired_p(vp)) {
		VOP_UNLOCK(vp);
		return ENOENT;
	}

	return 0;
}

/*
 * Climb from tdvp to the root, looking for fdvp.  If it is on the way,
 * return its child there, referenced but not locked.
 */
static int
v7fs_gro_genealogy(struct mount *mp, kauth_cred_t cred,
    struct vnode *fdvp, struct vnode *tdvp,
    struct vnode **intermediate_node_ret)
{
	struct v7fs_self *fs = VFSTOV7FS(mp)->core;
	const v7fs_ino_t fdino = v7fs_vtoi(fdvp)->inode_number;
	struct vnode *vp, *dvp;
	v7fs_ino_t parent;
	uint32_t depth;
	int error;

	KASSERT(fdvp != tdvp);

	error = v7fs_gro_lock_directory(mp, tdvp);
	if (error)
		return error;
	vp = tdvp;
	vref(vp);

	/* A longer path than there are inode numbers is a loop. */
	for (depth = 0; depth <= (v7fs_ino_t)~0; depth++) {
		if ((vp->v_vflag & VV_ROOT) != 0) {
			vput(vp);
			*intermediate_node_ret = NULL;
			return 0;
		}

		error = v7fs_directory_parent(fs, v7fs_vtoi(vp), &parent);
		if (error) {
			vput(vp);
			return error;
		}
		if (parent == fdino) {
			VOP_UNLOCK(vp);
			*intermediate_node_ret = vp;
			return 0;
		}

		/* The child must go first: directories lock downwards. */
		vput(vp);
		error = v7fs_vget(mp, parent, LK_EXCLUSIVE, &dvp);
		if (error)
			return error;
		vp = dvp;
		if (vp->v_type != VDIR) {
			vput(vp);
			return EIO;
		}
		if (v7fs_rmdired_p(vp)) {
			vput(vp);
			return ENOENT;
		}
	}
	vput(vp);

	return EIO;
}

static const struct genfs_rename_ops v7fs_genfs_rename_ops = {
	.gro_directory_empty_p		= v7fs_gro_directory_empty_p,
	.gro_rename_check_possible	= v7fs_gro_rename_check_possible,
	.gro_rename_check_permitted	= v7fs_gro_rename_check_permitted,
	.gro_remove_check_possible	= v7fs_gro_remove_check_possible,
	.gro_remove_check_permitted	= v7fs_gro_remove_check_permitted,
	.gro_rename			= v7fs_gro_rename,
	.gro_remove			= v7fs_gro_remove,
	.gro_lookup			= v7fs_gro_lookup,
	.gro_genealogy			= v7fs_gro_genealogy,
	.gro_lock_directory		= v7fs_gro_lock_directory,
};

static int
v7fs_sane_rename(struct vnode *fdvp, struct componentname *fcnp,
    struct vnode *tdvp, struct componentname *tcnp,
    kauth_cred_t cred, bool posixly_correct)
{
	int fde, tde;	/* v7fs finds its entries by name */

	return genfs_sane_rename(&v7fs_genfs_rename_ops,
	    fdvp, fcnp, &fde, tdvp, tcnp, &tde, cred, posixly_correct);
}

int
v7fs_rename(void *v)
{

	return genfs_insane_rename(v, &v7fs_sane_rename);
}
