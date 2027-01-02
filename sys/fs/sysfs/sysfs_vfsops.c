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
 * sysfs, the file system: mounting.  See sysfs.h.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/dirent.h>
#include <sys/errno.h>
#include <sys/module.h>
#include <sys/mount.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/systm.h>
#include <sys/vnode.h>

#include <uvm/uvm_extern.h>

#include <miscfs/genfs/genfs.h>

#include <fs/sysfs/sysfs.h>

MODULE(MODULE_CLASS_VFS, sysfs, NULL);

VFS_PROTOS(sysfs);

void
sysfs_init(void)
{

	(void)sysfs_node_root();
}

void
sysfs_reinit(void)
{
}

void
sysfs_done(void)
{
}

int
sysfs_mount(struct mount *mp, const char *path, void *data, size_t *data_len)
{
	int error;

	if (mp->mnt_flag & MNT_GETARGS) {
		*data_len = 0;
		return 0;
	}
	/* There are no options to change.  */
	if (mp->mnt_flag & MNT_UPDATE)
		return EOPNOTSUPP;

	/*
	 * Programs look for the PCI devices here: where there is a PCI
	 * bus, its module shows them.  Elsewhere there is none to load.
	 */
	(void)module_autoload("sysfs_pci", MODULE_CLASS_DRIVER);

	mp->mnt_flag |= MNT_LOCAL | MNT_RDONLY;
	mp->mnt_stat.f_namemax = MAXNAMLEN;
	mp->mnt_iflag |= IMNT_MPSAFE | IMNT_SHRLOOKUP | IMNT_SHROPEN;
	mp->mnt_fs_bshift = PAGE_SHIFT;
	mp->mnt_dev_bshift = DEV_BSHIFT;
	mp->mnt_ts_res = 1;			/* the system clock */
	vfs_getnewfsid(mp);

	error = set_statvfs_info(path, UIO_USERSPACE, "sysfs", UIO_SYSSPACE,
	    mp->mnt_op->vfs_name, mp, curlwp);
	return error;
}

int
sysfs_start(struct mount *mp, int flags)
{

	return 0;
}

int
sysfs_unmount(struct mount *mp, int mntflags)
{

	return vflush(mp, NULL, (mntflags & MNT_FORCE) ? FORCECLOSE : 0);
}

int
sysfs_root(struct mount *mp, int lktype, struct vnode **vpp)
{
	struct sysfs_node *root = sysfs_node_root();
	int error;

	error = vcache_get(mp, &root, sizeof(root), vpp);
	if (error)
		return error;
	error = vn_lock(*vpp, lktype);
	if (error) {
		vrele(*vpp);
		*vpp = NULL;
	}
	return error;
}

int
sysfs_sync(struct mount *mp, int waitfor, kauth_cred_t cred)
{

	return 0;
}

int
sysfs_vget(struct mount *mp, ino_t ino, int lktype, struct vnode **vpp)
{

	return EOPNOTSUPP;
}

/*
 * A vnode's key is its node's address.  The vnode has a reference to
 * the node, so the address means this node as long as the vnode exists;
 * who looks one up has a reference meanwhile.
 */
int
sysfs_loadvnode(struct mount *mp, struct vnode *vp, const void *key,
    size_t key_len, const void **new_key)
{
	struct sysfs_node *sn;

	KASSERT(key_len == sizeof(sn));
	memcpy(&sn, key, key_len);

	sysfs_node_hold(sn);
	vp->v_tag = VT_SYSFS;
	vp->v_op = sysfs_vnodeop_p;
	vp->v_type = sn->sn_type;
	if (sn->sn_parent == NULL)
		vp->v_vflag |= VV_ROOT;
	vp->v_data = sn;
	uvm_vnp_setsize(vp, 0);
	*new_key = (void *)&vp->v_data;
	return 0;
}

static const struct vnodeopv_desc *const sysfs_vnodeopv_descs[] = {
	&sysfs_vnodeop_opv_desc,
	NULL,
};

struct vfsops sysfs_vfsops = {
	.vfs_name = MOUNT_SYSFS,
	.vfs_min_mount_data = 0,
	.vfs_mount = sysfs_mount,
	.vfs_start = sysfs_start,
	.vfs_unmount = sysfs_unmount,
	.vfs_root = sysfs_root,
	.vfs_quotactl = (void *)eopnotsupp,
	.vfs_statvfs = genfs_statvfs,
	.vfs_sync = sysfs_sync,
	.vfs_vget = sysfs_vget,
	.vfs_loadvnode = sysfs_loadvnode,
	.vfs_fhtovp = (void *)eopnotsupp,
	.vfs_vptofh = (void *)eopnotsupp,
	.vfs_init = sysfs_init,
	.vfs_reinit = sysfs_reinit,
	.vfs_done = sysfs_done,
	.vfs_snapshot = (void *)eopnotsupp,
	.vfs_extattrctl = (void *)eopnotsupp,
	.vfs_suspendctl = genfs_suspendctl,
	.vfs_renamelock_enter = genfs_renamelock_enter,
	.vfs_renamelock_exit = genfs_renamelock_exit,
	.vfs_fsync = (void *)eopnotsupp,
	.vfs_opv_descs = sysfs_vnodeopv_descs
};

static int
sysfs_modcmd(modcmd_t cmd, void *arg)
{
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		return vfs_attach(&sysfs_vfsops);
	case MODULE_CMD_FINI:
		error = vfs_detach(&sysfs_vfsops);
		if (error)
			return error;
		/* Modules that add nodes require this one: they are gone. */
		sysfs_tree_fini();
		return 0;
	default:
		return ENOTTY;
	}
}
