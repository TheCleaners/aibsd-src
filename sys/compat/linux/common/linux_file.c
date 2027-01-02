/*	$NetBSD: linux_file.c,v 1.137 2026/09/20 13:43:51 riastradh Exp $	*/

/*-
 * Copyright (c) 1995, 1998, 2008 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Frank van der Linden and Eric Haszlakiewicz.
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
 * Functions in multiarch:
 *	linux_sys_llseek	: linux_llseek.c
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_file.c,v 1.137 2026/09/20 13:43:51 riastradh Exp $");

#include <sys/types.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/namei.h>
#include <sys/proc.h>
#include <sys/file.h>
#include <sys/fcntl.h>
#include <sys/stat.h>
#include <sys/vfs_syscalls.h>
#include <sys/filedesc.h>
#include <sys/pipe.h>
#include <sys/ioctl.h>
#include <sys/kernel.h>
#include <sys/mount.h>
#include <sys/namei.h>
#include <sys/vnode.h>
#include <sys/tty.h>
#include <sys/socketvar.h>
#include <sys/conf.h>
#include <sys/rnd.h>
#include <sys/pipe.h>
#include <sys/fstrans.h>
#include <sys/syscallargs.h>
#include <sys/vfs_syscalls.h>

#include <miscfs/specfs/specdev.h>

#include <compat/linux/common/linux_types.h>
#include <compat/linux/common/linux_signal.h>
#include <compat/linux/common/linux_fcntl.h>
#include <compat/linux/common/linux_util.h>
#include <compat/linux/common/linux_machdep.h>
#include <compat/linux/common/linux_ipc.h>
#include <compat/linux/common/linux_sem.h>

#include <compat/linux/linux_syscallargs.h>

#ifdef DEBUG_LINUX
#define DPRINTF(a, ...)	uprintf(a, __VA_ARGS__)
#else
#define DPRINTF(a, ...)
#endif

#define LINUX_COPY_CHUNK	(128 * 1024)

static int bsd_to_linux_ioflags(int);
#if !defined(__aarch64__) && !defined(__amd64__)
static void bsd_to_linux_stat(struct stat *, struct linux_stat *);
#endif

conv_linux_flock(linux, flock)

/*
 * Some file-related calls are handled here. The usual flag conversion
 * an structure conversion is done, and alternate emul path searching.
 */

/*
 * The next two functions convert between the Linux and NetBSD values
 * of the flags used in open(2) and fcntl(2).
 */
int
linux_to_bsd_ioflags(int lflags)
{
	int res = 0;

	/* All the other flags mean nothing with it.  */
	if ((lflags & LINUX_O_PATH) != 0) {
		res = O_PATH;
		lflags &= LINUX_O_DIRECTORY | LINUX_O_NOFOLLOW |
		    LINUX_O_CLOEXEC;
	}

	res |= cvtto_bsd_mask(lflags, LINUX_O_WRONLY, O_WRONLY);
	res |= cvtto_bsd_mask(lflags, LINUX_O_RDONLY, O_RDONLY);
	res |= cvtto_bsd_mask(lflags, LINUX_O_RDWR, O_RDWR);

	res |= cvtto_bsd_mask(lflags, LINUX_O_CREAT, O_CREAT);
	res |= cvtto_bsd_mask(lflags, LINUX_O_EXCL, O_EXCL);
	res |= cvtto_bsd_mask(lflags, LINUX_O_NOCTTY, O_NOCTTY);
	res |= cvtto_bsd_mask(lflags, LINUX_O_TRUNC, O_TRUNC);
	res |= cvtto_bsd_mask(lflags, LINUX_O_APPEND, O_APPEND);
	res |= cvtto_bsd_mask(lflags, LINUX_O_NONBLOCK, O_NONBLOCK);
	res |= cvtto_bsd_mask(lflags, LINUX_O_NDELAY, O_NDELAY);
	res |= cvtto_bsd_mask(lflags, LINUX_O_SYNC, O_FSYNC);
	res |= cvtto_bsd_mask(lflags, LINUX_FASYNC, O_ASYNC);
	res |= cvtto_bsd_mask(lflags, LINUX_O_DIRECT, O_DIRECT);
	res |= cvtto_bsd_mask(lflags, LINUX_O_DIRECTORY, O_DIRECTORY);
	res |= cvtto_bsd_mask(lflags, LINUX_O_NOFOLLOW, O_NOFOLLOW);
	res |= cvtto_bsd_mask(lflags, LINUX_O_CLOEXEC, O_CLOEXEC);

	return res;
}

static int
bsd_to_linux_ioflags(int bflags)
{
	int res = 0;

	res |= cvtto_linux_mask(bflags, O_PATH, LINUX_O_PATH);
	res |= cvtto_linux_mask(bflags, O_WRONLY, LINUX_O_WRONLY);
	res |= cvtto_linux_mask(bflags, O_RDONLY, LINUX_O_RDONLY);
	res |= cvtto_linux_mask(bflags, O_RDWR, LINUX_O_RDWR);

	res |= cvtto_linux_mask(bflags, O_CREAT, LINUX_O_CREAT);
	res |= cvtto_linux_mask(bflags, O_EXCL, LINUX_O_EXCL);
	res |= cvtto_linux_mask(bflags, O_NOCTTY, LINUX_O_NOCTTY);
	res |= cvtto_linux_mask(bflags, O_TRUNC, LINUX_O_TRUNC);
	res |= cvtto_linux_mask(bflags, O_APPEND, LINUX_O_APPEND);
	res |= cvtto_linux_mask(bflags, O_NONBLOCK, LINUX_O_NONBLOCK);
	res |= cvtto_linux_mask(bflags, O_NDELAY, LINUX_O_NDELAY);
	res |= cvtto_linux_mask(bflags, O_FSYNC, LINUX_O_SYNC);
	res |= cvtto_linux_mask(bflags, O_ASYNC, LINUX_FASYNC);
	res |= cvtto_linux_mask(bflags, O_DIRECT, LINUX_O_DIRECT);
	res |= cvtto_linux_mask(bflags, O_DIRECTORY, LINUX_O_DIRECTORY);
	res |= cvtto_linux_mask(bflags, O_NOFOLLOW, LINUX_O_NOFOLLOW);
	res |= cvtto_linux_mask(bflags, O_CLOEXEC, LINUX_O_CLOEXEC);

	return res;
}

static inline off_t
linux_hilo_to_off_t(unsigned long hi, unsigned long lo)
{
#ifdef _LP64
	/*
	 * Linux discards the "hi" portion on LP64 platforms; even though
	 * glibc puts of the upper 32-bits of the offset into the "hi"
	 * argument regardless, the "lo" argument has all the bits in
	 * this case.
	 */
	(void) hi;
	return (off_t)lo;
#else
	return (((off_t)hi) << 32) | lo;
#endif /* _LP64 */
}

#if !defined(__aarch64__)
/*
 * creat(2) is an obsolete function, but it's present as a Linux
 * system call, so let's deal with it.
 *
 * Note: On the Alpha this doesn't really exist in Linux, but it's defined
 * in syscalls.master anyway so this doesn't have to be special cased.
 *
 * Just call open(2) with the TRUNC, CREAT and WRONLY flags.
 */
int
linux_sys_creat(struct lwp *l, const struct linux_sys_creat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(const char *) path;
		syscallarg(linux_umode_t) mode;
	} */
	struct sys_open_args oa;

	memset(&oa, 0, sizeof(oa));
	SCARG(&oa, path) = SCARG(uap, path);
	SCARG(&oa, flags) = O_CREAT | O_TRUNC | O_WRONLY;
	SCARG(&oa, mode) = SCARG(uap, mode);

	return sys_open(l, &oa, retval);
}
#endif

/*
 * The master side of a pseudoterminal is never a controlling terminal on
 * Linux.  Here it would take the terminal from the process that the slave
 * side is meant for, and that one's TIOCSCTTY would fail.
 */
static bool
linux_is_pty_master(struct vnode *vp)
{
	const char *driver;

	if (vp->v_type != VCHR)
		return false;
	driver = cdevsw_getname(major(vp->v_rdev));
	return driver != NULL &&
	    (strcmp(driver, "ptc") == 0 || strcmp(driver, "ptm") == 0);
}

static void
linux_open_ctty(struct lwp *l, int flags, int fd)
{
	struct proc *p = l->l_proc;

	/*
	 * this bit from sunos_misc.c (and svr4_fcntl.c).
	 * If we are a session leader, and we don't have a controlling
	 * terminal yet, and the O_NOCTTY flag is not set, try to make
	 * this the controlling terminal.
	 */
	if (!(flags & O_NOCTTY) && SESS_LEADER(p) && !(p->p_lflag & PL_CONTROLT)) {
		file_t *fp;

		fp = fd_getfile(fd);

		/* ignore any error, just give it a try */
		if (fp != NULL) {
			if (fp->f_type == DTYPE_VNODE &&
			    !linux_is_pty_master(fp->f_vnode)) {
				(fp->f_ops->fo_ioctl) (fp, TIOCSCTTY, NULL);
			}
			fd_putfile(fd);
		}
	}
}

/*
 * open(2). Take care of the different flag values, and let the
 * NetBSD syscall do the real work. See if this operation
 * gives the current process a controlling terminal.
 * (XXX is this necessary?)
 */
int
linux_sys_open(struct lwp *l, const struct linux_sys_open_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(const char *) path;
		syscallarg(int) flags;
		syscallarg(linux_umode_t) mode;
	} */
	int error, fl;
	struct sys_open_args boa;

	fl = linux_to_bsd_ioflags(SCARG(uap, flags));

	memset(&boa, 0, sizeof(boa));
	SCARG(&boa, path) = SCARG(uap, path);
	SCARG(&boa, flags) = fl;
	SCARG(&boa, mode) = SCARG(uap, mode);

	if ((error = sys_open(l, &boa, retval)))
		return error;

	linux_open_ctty(l, fl, *retval);
	return 0;
}

int
linux_sys_openat(struct lwp *l, const struct linux_sys_openat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) path;
		syscallarg(int) flags;
		syscallarg(linux_umode_t) mode;
	} */
	int error, fl;
	struct sys_openat_args boa;

	fl = linux_to_bsd_ioflags(SCARG(uap, flags));

	memset(&boa, 0, sizeof(boa));
	SCARG(&boa, fd) = SCARG(uap, fd);
	SCARG(&boa, path) = SCARG(uap, path);
	SCARG(&boa, oflags) = fl;
	SCARG(&boa, mode) = SCARG(uap, mode);

	if ((error = sys_openat(l, &boa, retval)))
		return error;

	linux_open_ctty(l, fl, *retval);
	return 0;
}

#ifdef _LP64
/* open(2) with limits on where the path may lead. */
int
linux_sys_openat2(struct lwp *l, const struct linux_sys_openat2_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) path;
		syscallarg(struct linux_open_how *) how;
		syscallarg(size_t) size;
	} */
	static const struct {
		uint64_t	lflag;
		int		nflag;
	} limits[] = {
		{ LINUX_RESOLVE_NO_XDEV,	RNOXDEV },
		{ LINUX_RESOLVE_NO_MAGICLINKS,	RNOMAGICLINKS },
		{ LINUX_RESOLVE_NO_SYMLINKS,	RNOSYMLINKS },
		{ LINUX_RESOLVE_BENEATH,	RBENEATH },
		{ LINUX_RESOLVE_IN_ROOT,	RINROOT },
	};
	const uint64_t valid = LINUX_O_ACCMODE |
	    LINUX_O_CREAT | LINUX_O_EXCL | LINUX_O_NOCTTY | LINUX_O_TRUNC |
	    LINUX_O_APPEND | LINUX_O_NONBLOCK | LINUX_O_SYNC |
	    LINUX___O_SYNC | LINUX_FASYNC | LINUX_O_DIRECT |
	    LINUX_O_LARGEFILE | LINUX_O_DIRECTORY | LINUX_O_NOFOLLOW |
	    LINUX_O_NOATIME | LINUX_O_CLOEXEC | LINUX_O_PATH |
	    LINUX___O_TMPFILE;
	const size_t size = SCARG(uap, size);
	struct linux_open_how how;
	uint64_t resolve, more[8];
	size_t off, n, i;
	int error, fl, nmode, fd;

	/* A later version may be longer: all right if that's all zero. */
	if (size < sizeof(how))
		return EINVAL;
	if (size > PAGE_SIZE)
		return E2BIG;
	error = copyin(SCARG(uap, how), &how, sizeof(how));
	if (error)
		return error;
	for (off = sizeof(how); off < size; off += n) {
		n = MIN(size - off, sizeof(more));
		memset(more, 0, sizeof(more));
		error = copyin((const char *)SCARG(uap, how) + off, more, n);
		if (error)
			return error;
		for (i = 0; i < __arraycount(more); i++) {
			if (more[i] != 0)
				return E2BIG;
		}
	}

	/* Unlike open(2), this refuses what it doesn't know. */
	if ((how.flags & ~valid) != 0)
		return EINVAL;
	if ((how.flags & (LINUX_O_CREAT | LINUX___O_TMPFILE)) != 0) {
		if ((how.mode & ~(uint64_t)ALLPERMS) != 0)
			return EINVAL;
	} else if (how.mode != 0)
		return EINVAL;
	if ((how.flags & LINUX_O_PATH) != 0 &&
	    (how.flags & ~(uint64_t)(LINUX_O_PATH | LINUX_O_DIRECTORY |
	    LINUX_O_NOFOLLOW | LINUX_O_CLOEXEC)) != 0)
		return EINVAL;

	resolve = how.resolve;
	nmode = 0;
	for (i = 0; i < __arraycount(limits); i++) {
		if ((resolve & limits[i].lflag) != 0)
			nmode |= limits[i].nflag;
		resolve &= ~limits[i].lflag;
	}
	if ((resolve & ~(uint64_t)LINUX_RESOLVE_CACHED) != 0 ||
	    (nmode & (RBENEATH | RINROOT)) == (RBENEATH | RINROOT))
		return EINVAL;

	/* Only without I/O, which we can't tell.  They try again. */
	if ((resolve & LINUX_RESOLVE_CACHED) != 0)
		return EAGAIN;
	if ((how.flags & LINUX___O_TMPFILE) != 0)
		return EOPNOTSUPP;

	fl = linux_to_bsd_ioflags(how.flags);
	error = do_sys_openat(l, SCARG(uap, fd), SCARG(uap, path), fl,
	    how.mode, nmode, &fd);
	if (error)
		return error;
	linux_open_ctty(l, fl, fd);
	*retval = fd;
	return 0;
}

/* Locks that belong to the open file, not to the process. */
static int
linux_ofd_lock(int fd, int cmd, void *arg)
{
	struct linux_flock lfl;
	struct flock bfl;
	int error;

	error = copyin(arg, &lfl, sizeof(lfl));
	if (error)
		return error;
	if (lfl.l_pid != 0)
		return EINVAL;
	linux_to_bsd_flock(&bfl, &lfl);
	error = do_fcntl_lock(fd, cmd == LINUX_F_OFD_GETLK ? F_OFD_GETLK :
	    cmd == LINUX_F_OFD_SETLK ? F_OFD_SETLK : F_OFD_SETLKW, &bfl);
	if (error || cmd != LINUX_F_OFD_GETLK)
		return error;
	bsd_to_linux_flock(&lfl, &bfl);
	return copyout(&lfl, arg, sizeof(lfl));
}
#endif

/*
 * The size of a pipe is ours to choose, so ask for no more than it has.
 */
static int
linux_pipe_size(int fd, int cmd, size_t want, register_t *retval)
{
	struct pipe *pipe;
	file_t *fp;
	size_t size;

	if ((fp = fd_getfile(fd)) == NULL)
		return EBADF;
	if (fp->f_type != DTYPE_PIPE) {
		fd_putfile(fd);
		return EBADF;
	}
	pipe = fp->f_pipe;
	mutex_enter(pipe->pipe_lock);
	/* The buffer is at the end that reads. */
	if ((fp->f_flag & FREAD) == 0 && pipe->pipe_peer != NULL)
		pipe = pipe->pipe_peer;
	size = pipe->pipe_buffer.size;
	mutex_exit(pipe->pipe_lock);
	fd_putfile(fd);

	if (cmd == LINUX_F_SETPIPE_SZ && want > size)
		return EPERM;
	*retval = size;
	return 0;
}

/*
 * Most actions in the fcntl() call are straightforward; simply
 * pass control to the NetBSD system call. A few commands need
 * conversions after the actual system call has done its work,
 * because the flag values and lock structure are different.
 */
int
linux_sys_fcntl(struct lwp *l, const struct linux_sys_fcntl_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(int) cmd;
		syscallarg(void *) arg;
	} */
	struct proc *p = l->l_proc;
	int fd, cmd, error;
	u_long val;
	void *arg;
	struct sys_fcntl_args fca;
	file_t *fp;
	struct vnode *vp;
	struct vattr va;
	long pgid;
	struct pgrp *pgrp;
	struct tty *tp;

	fd = SCARG(uap, fd);
	cmd = SCARG(uap, cmd);
	arg = SCARG(uap, arg);

	memset(&fca, 0, sizeof(fca));

	switch (cmd) {

	case LINUX_F_DUPFD:
		cmd = F_DUPFD;
		break;

	case LINUX_F_GETFD:
		cmd = F_GETFD;
		break;

	case LINUX_F_SETFD:
		cmd = F_SETFD;
		break;

	case LINUX_F_GETFL:
		SCARG(&fca, fd) = fd;
		SCARG(&fca, cmd) = F_GETFL;
		SCARG(&fca, arg) = arg;
		if ((error = sys_fcntl(l, &fca, retval)))
			return error;
		retval[0] = bsd_to_linux_ioflags(retval[0]);
		return 0;

	case LINUX_F_SETFL: {
		file_t	*fp1 = NULL;

		val = linux_to_bsd_ioflags((unsigned long)SCARG(uap, arg));
		/*
		 * Linux seems to have same semantics for sending SIGIO to the
		 * read side of socket, but slightly different semantics
		 * for SIGIO to the write side.  Rather than sending the SIGIO
		 * every time it's possible to write (directly) more data, it
		 * only sends SIGIO if last write(2) failed due to insufficient
		 * memory to hold the data. This is compatible enough
		 * with NetBSD semantics to not do anything about the
		 * difference.
		 *
		 * Linux does NOT send SIGIO for pipes. Deal with socketpair
		 * ones and DTYPE_PIPE ones. For these, we don't set
		 * the underlying flags (we don't pass O_ASYNC flag down
		 * to sys_fcntl()), but set the FASYNC flag for file descriptor,
		 * so that F_GETFL would report the ASYNC i/o is on.
		 */
		if (val & O_ASYNC) {
			if (((fp1 = fd_getfile(fd)) == NULL))
			    return (EBADF);
			if (((fp1->f_type == DTYPE_SOCKET) && fp1->f_data
			      && ((struct socket *)fp1->f_data)->so_state & SS_ISAPIPE)
			    || (fp1->f_type == DTYPE_PIPE))
				val &= ~O_ASYNC;
			else {
				/* not a pipe, do not modify anything */
				fd_putfile(fd);
				fp1 = NULL;
			}
		}

		SCARG(&fca, fd) = fd;
		SCARG(&fca, cmd) = F_SETFL;
		SCARG(&fca, arg) = (void *) val;

		error = sys_fcntl(l, &fca, retval);

		/* Now set the FASYNC flag for pipes */
		if (fp1) {
			if (!error) {
				mutex_enter(&fp1->f_lock);
				fp1->f_flag |= FASYNC;
				mutex_exit(&fp1->f_lock);
			}
			fd_putfile(fd);
		}

		return (error);
	    }

	case LINUX_F_GETLK:
		do_linux_getlk(fd, cmd, arg, linux, flock);

	case LINUX_F_SETLK:
	case LINUX_F_SETLKW:
		do_linux_setlk(fd, cmd, arg, linux, flock, LINUX_F_SETLK);

	case LINUX_F_SETOWN:
	case LINUX_F_GETOWN:
		/*
		 * We need to route fcntl() for tty descriptors around normal
		 * fcntl(), since NetBSD tty TIOC{G,S}PGRP semantics is too
		 * restrictive for Linux F_{G,S}ETOWN. For non-tty descriptors,
		 * this is not a problem.
		 */
		if ((fp = fd_getfile(fd)) == NULL)
			return EBADF;

		/* Check it's a character device vnode */
		if (fp->f_type != DTYPE_VNODE
		    || (vp = (struct vnode *)fp->f_data) == NULL
		    || vp->v_type != VCHR) {
			fd_putfile(fd);

	    not_tty:
			/* Not a tty, proceed with common fcntl() */
			cmd = cmd == LINUX_F_SETOWN ? F_SETOWN : F_GETOWN;
			break;
		}

		vn_lock(vp, LK_SHARED | LK_RETRY);
		error = VOP_GETATTR(vp, &va, l->l_cred);
		VOP_UNLOCK(vp);

		fd_putfile(fd);

		if (error)
			return error;

		if ((tp = cdev_tty(va.va_rdev)) == NULL)
			goto not_tty;

		/* set tty pg_id appropriately */
		mutex_enter(&proc_lock);
		if (cmd == LINUX_F_GETOWN) {
			retval[0] = tp->t_pgrp ? tp->t_pgrp->pg_id : NO_PGID;
			mutex_exit(&proc_lock);
			return 0;
		}
		if ((long)arg <= 0) {
			pgid = -(long)arg;
		} else {
			struct proc *p1 = proc_find((long)arg);
			if (p1 == NULL) {
				mutex_exit(&proc_lock);
				return (ESRCH);
			}
			pgid = (long)p1->p_pgrp->pg_id;
		}
		pgrp = pgrp_find(pgid);
		if (pgrp == NULL || pgrp->pg_session != p->p_session) {
			mutex_exit(&proc_lock);
			return EPERM;
		}
		tp->t_pgrp = pgrp;
		mutex_exit(&proc_lock);
		return 0;

	case LINUX_F_DUPFD_CLOEXEC:
		cmd = F_DUPFD_CLOEXEC;
		break;

	case LINUX_F_ADD_SEALS:
		cmd = F_ADD_SEALS;
		break;

	case LINUX_F_GET_SEALS:
		cmd = F_GET_SEALS;
		break;

#ifdef _LP64
	case LINUX_F_OFD_GETLK:
	case LINUX_F_OFD_SETLK:
	case LINUX_F_OFD_SETLKW:
		return linux_ofd_lock(fd, cmd, arg);
#endif

	case LINUX_F_GETPIPE_SZ:
	case LINUX_F_SETPIPE_SZ:
		return linux_pipe_size(fd, cmd, (uintptr_t)arg, retval);

	case LINUX_F_DUPFD_QUERY:
		cmd = F_DUPFD_QUERY;
		break;

	default:
		return EINVAL;
	}

	SCARG(&fca, fd) = fd;
	SCARG(&fca, cmd) = cmd;
	SCARG(&fca, arg) = arg;

	return sys_fcntl(l, &fca, retval);
}

/*
 * The devices that Linux numbers by decree, by the driver and the minor
 * number that they have here.  Programs check the numbers: daemon(3) of the
 * GNU C library refuses a /dev/null that is not 1,3.
 */
static const struct linux_stddev {
	const char	*driver;
	devminor_t	minor;
	devmajor_t	linux_major;
	devminor_t	linux_minor;
} linux_stddevs[] = {
	{ "mem",	DEV_MEM,		1, 1 },
	{ "mem",	DEV_KMEM,		1, 2 },
	{ "mem",	DEV_NULL,		1, 3 },
	{ "mem",	DEV_ZERO,		1, 5 },
	{ "mem",	DEV_FULL,		1, 7 },
	{ "rnd",	RND_DEV_RANDOM,		1, 8 },
	{ "rnd",	RND_DEV_URANDOM,	1, 9 },
	{ "ctty",	0,			5, 0 },
	{ "cons",	0,			5, 1 },
	{ "ptm",	0,			5, 2 },	/* ptmx */
};

/* The number of a device file, as a Linux program is to see it. */
dev_t
linux_rdev(const struct stat *st)
{
	const struct linux_stddev *sd;
	const char *driver;
	size_t i;

	/*
	 * The translations are of character devices; a block device's
	 * major number means another driver.
	 */
	if (!S_ISCHR(st->st_mode))
		return st->st_rdev;

	driver = cdevsw_getname(major(st->st_rdev));
	for (i = 0; driver != NULL && i < __arraycount(linux_stddevs); i++) {
		sd = &linux_stddevs[i];
		if (minor(st->st_rdev) == sd->minor &&
		    strcmp(driver, sd->driver) == 0)
			return makedev(sd->linux_major, sd->linux_minor);
	}
	return linux_fakedev(st->st_rdev, 1);
}

/* The other way, for mknod(2): a Linux program means Linux's numbers. */
static dev_t
linux_native_rdev(mode_t mode, unsigned int dev)
{
	const struct linux_stddev *sd;
	devmajor_t major;
	size_t i;

	for (i = 0; S_ISCHR(mode) && i < __arraycount(linux_stddevs); i++) {
		sd = &linux_stddevs[i];
		if (dev != makedev(sd->linux_major, sd->linux_minor))
			continue;
		major = devsw_name2chr(sd->driver, NULL, 0);
		if (major != NODEVMAJOR)
			return makedev(major, sd->minor);
	}

	/*
	 * Linux device numbers uses 8 bits for minor and 8 bits
	 * for major. Due to how we map our major and minor,
	 * this just fits into our dev_t. Just mask off the
	 * upper 16bit to remove any random junk.
	 */
	return dev & 0xffff;
}

#if !defined(__aarch64__) && !defined(__amd64__)
/*
 * Convert a NetBSD stat structure to a Linux stat structure.
 * Only the order of the fields and the padding in the structure
 * is different. linux_fakedev is a machine-dependent function
 * which optionally converts device driver major/minor numbers
 * (XXX horrible, but what can you do against code that compares
 * things against constant major device numbers? sigh)
 */
static void
bsd_to_linux_stat(struct stat *bsp, struct linux_stat *lsp)
{

	memset(lsp, 0, sizeof(*lsp));
	lsp->lst_dev     = linux_fakedev(bsp->st_dev, 0);
	lsp->lst_ino     = bsp->st_ino;
	lsp->lst_mode    = (linux_mode_t)bsp->st_mode;
	if (bsp->st_nlink >= (1 << 15))
		lsp->lst_nlink = (1 << 15) - 1;
	else
		lsp->lst_nlink = (linux_nlink_t)bsp->st_nlink;
	lsp->lst_uid     = bsp->st_uid;
	lsp->lst_gid     = bsp->st_gid;
	lsp->lst_rdev    = linux_rdev(bsp);
	lsp->lst_size    = bsp->st_size;
	lsp->lst_blksize = bsp->st_blksize;
	lsp->lst_blocks  = bsp->st_blocks;
	lsp->lst_atime   = bsp->st_atime;
	lsp->lst_mtime   = bsp->st_mtime;
	lsp->lst_ctime   = bsp->st_ctime;
#ifdef LINUX_STAT_HAS_NSEC
	lsp->lst_atime_nsec   = bsp->st_atimensec;
	lsp->lst_mtime_nsec   = bsp->st_mtimensec;
	lsp->lst_ctime_nsec   = bsp->st_ctimensec;
#endif
}

/*
 * The stat functions below are plain sailing. stat and lstat are handled
 * by one function to avoid code duplication.
 */
int
linux_sys_fstat(struct lwp *l, const struct linux_sys_fstat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(linux_stat *) sp;
	} */
	struct linux_stat tmplst;
	struct stat tmpst;
	int error;

	error = do_sys_fstat(SCARG(uap, fd), &tmpst);
	if (error != 0)
		return error;
	bsd_to_linux_stat(&tmpst, &tmplst);

	return copyout(&tmplst, SCARG(uap, sp), sizeof tmplst);
}

static int
linux_stat1(const struct linux_sys_stat_args *uap, register_t *retval,
    int flags)
{
	struct linux_stat tmplst;
	struct stat tmpst;
	int error;

	error = do_sys_stat(SCARG(uap, path), flags, &tmpst);
	if (error != 0)
		return error;

	bsd_to_linux_stat(&tmpst, &tmplst);

	return copyout(&tmplst, SCARG(uap, sp), sizeof tmplst);
}

int
linux_sys_stat(struct lwp *l, const struct linux_sys_stat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(const char *) path;
		syscallarg(struct linux_stat *) sp;
	} */

	return linux_stat1(uap, retval, FOLLOW);
}

/* Note: this is "newlstat" in the Linux sources */
/*	(we don't bother with the old lstat currently) */
int
linux_sys_lstat(struct lwp *l, const struct linux_sys_lstat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(const char *) path;
		syscallarg(struct linux_stat *) sp;
	} */

	return linux_stat1((const void *)uap, retval, NOFOLLOW);
}
#endif /* !__aarch64__ && !__amd64__ */

/*
 * The following syscalls are mostly here because of the alternate path check.
 */

/*
 * With AT_EMPTY_PATH an empty path stands for the file of the descriptor
 * itself, however it was opened, or for the current directory.
 */
int
linux_is_empty_path(const char *path, int lflag, bool *empty)
{
	uint8_t c;
	int error;

	*empty = false;
	if ((lflag & LINUX_AT_EMPTY_PATH) == 0)
		return 0;
	error = ufetch_8((const uint8_t *)path, &c);
	if (error == 0)
		*empty = c == '\0';
	return error;
}

/*
 * The file that such a call means.  "*vpp" is its vnode, referenced, if it
 * has one.  "*fpp" is the file of the descriptor, held, unless the current
 * directory is meant.  linux_empty_done() lets go of both.
 */
int
linux_empty_file(struct lwp *l, int fd, struct vnode **vpp, file_t **fpp)
{
	struct cwdinfo * const cwdi = l->l_proc->p_cwdi;
	file_t *fp;

	*vpp = NULL;
	*fpp = NULL;
	if (fd == LINUX_AT_FDCWD) {
		rw_enter(&cwdi->cwdi_lock, RW_READER);
		*vpp = cwdi->cwdi_cdir;
		vref(*vpp);
		rw_exit(&cwdi->cwdi_lock);
		return 0;
	}
	if ((fp = fd_getfile(fd)) == NULL)
		return EBADF;
	if (fp->f_type == DTYPE_VNODE || fp->f_type == DTYPE_PATH) {
		*vpp = fp->f_vnode;
		vref(*vpp);
	}
	*fpp = fp;
	return 0;
}

void
linux_empty_done(int fd, struct vnode *vp, file_t *fp)
{

	if (vp != NULL)
		vrele(vp);
	if (fp != NULL)
		fd_putfile(fd);
}

int
linux_do_linkat(struct lwp *l, int fd1, const char *name1, int fd2,
    const char *name2, int lflag, register_t *retval)
{
	struct vnode *vp;
	file_t *fp;
	bool empty;
	int error;

	if (lflag & ~(LINUX_AT_SYMLINK_FOLLOW | LINUX_AT_EMPTY_PATH))
		return EINVAL;
	error = linux_is_empty_path(name1, lflag, &empty);
	if (error != 0)
		return error;
	if (!empty)
		return do_sys_linkat(l, fd1, name1, fd2, name2,
		    lflag & LINUX_AT_SYMLINK_FOLLOW, retval);

	error = linux_empty_file(l, fd1, &vp, &fp);
	if (error != 0)
		return error;
	/*
	 * A descriptor that was handed to us must not become a name, unless
	 * we may look anywhere.
	 */
	if (vp == NULL)
		error = EXDEV;
	else if (fp != NULL && fp->f_cred != l->l_cred &&
	    kauth_authorize_generic(l->l_cred, KAUTH_GENERIC_ISSUSER,
	    NULL) != 0)
		error = ENOENT;
	else
		error = do_sys_linkat_vnode(l, vp, fd2, name2);
	linux_empty_done(fd1, vp, fp);
	return error;
}

int
linux_sys_linkat(struct lwp *l, const struct linux_sys_linkat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd1;
		syscallarg(const char *) name1;
		syscallarg(int) fd2;
		syscallarg(const char *) name2;
		syscallarg(int) flags;
	} */
	return linux_do_linkat(l, SCARG(uap, fd1), SCARG(uap, name1),
	    SCARG(uap, fd2), SCARG(uap, name2), SCARG(uap, flags), retval);
}

static int
linux_unlink_dircheck(const char *path)
{
	struct nameidata nd;
	struct pathbuf *pb;
	int error;

	/*
	 * Linux returns EISDIR if unlink(2) is called on a directory.
	 * We return EPERM in such cases. To emulate correct behaviour,
	 * check if the path points to directory and return EISDIR if this
	 * is the case.
	 *
	 * XXX this should really not copy in the path buffer twice...
	 */
	error = pathbuf_copyin(path, &pb);
	if (error) {
		return error;
	}
	NDINIT(&nd, LOOKUP, FOLLOW | LOCKLEAF | TRYEMULROOT, pb);
	if (namei(&nd) == 0) {
		struct stat sb;

		if (vn_stat(nd.ni_vp, &sb) == 0
		    && S_ISDIR(sb.st_mode))
			error = EISDIR;

		vput(nd.ni_vp);
	}
	pathbuf_destroy(pb);
	return error ? error : EPERM;
}

int
linux_sys_unlink(struct lwp *l, const struct linux_sys_unlink_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(const char *) path;
	} */
	int error;

	error = sys_unlink(l, (const void *)uap, retval);
	if (error == EPERM)
		error = linux_unlink_dircheck(SCARG(uap, path));

	return error;
}

int
linux_sys_unlinkat(struct lwp *l, const struct linux_sys_unlinkat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) path;
		syscallarg(int) flag;
	} */
	struct sys_unlinkat_args ua;
	int error;

	if (SCARG(uap, flag) & ~LINUX_AT_REMOVEDIR)
		return EINVAL;

	memset(&ua, 0, sizeof(ua));
	SCARG(&ua, fd) = SCARG(uap, fd);
	SCARG(&ua, path) = SCARG(uap, path);
	SCARG(&ua, flag) = linux_to_bsd_atflags(SCARG(uap, flag));

	error = sys_unlinkat(l, &ua, retval);
	if (error == EPERM)
		error = linux_unlink_dircheck(SCARG(uap, path));

	return error;
}

int
linux_sys_mknod(struct lwp *l, const struct linux_sys_mknod_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(const char *) path;
		syscallarg(linux_umode_t) mode;
		syscallarg(unsigned) dev;
	} */
	struct linux_sys_mknodat_args ua;

	memset(&ua, 0, sizeof(ua));
	SCARG(&ua, fd) = LINUX_AT_FDCWD;
	SCARG(&ua, path) = SCARG(uap, path);
	SCARG(&ua, mode) = SCARG(uap, mode);
	SCARG(&ua, dev) = SCARG(uap, dev);

	return linux_sys_mknodat(l, &ua, retval);
}

int
linux_sys_mknodat(struct lwp *l, const struct linux_sys_mknodat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) path;
		syscallarg(linux_umode_t) mode;
		syscallarg(unsigned) dev;
	} */

	/*
	 * BSD handles FIFOs separately
	 */
	if (S_ISFIFO(SCARG(uap, mode))) {
		struct sys_mkfifoat_args bma;

		memset(&bma, 0, sizeof(bma));
		SCARG(&bma, fd) = SCARG(uap, fd);
		SCARG(&bma, path) = SCARG(uap, path);
		SCARG(&bma, mode) = SCARG(uap, mode);
		return sys_mkfifoat(l, &bma, retval);
	} else {

		return do_sys_mknodat(l, SCARG(uap, fd), SCARG(uap, path),
		    SCARG(uap, mode),
		    linux_native_rdev(SCARG(uap, mode), SCARG(uap, dev)),
		    UIO_USERSPACE);
	}
}

int
linux_sys_fchmodat(struct lwp *l, const struct linux_sys_fchmodat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) path;
		syscallarg(linux_umode_t) mode;
	} */

	return do_sys_chmodat(l, SCARG(uap, fd), SCARG(uap, path),
			      SCARG(uap, mode), AT_SYMLINK_FOLLOW);
}

int
linux_do_fchownat(struct lwp *l, int fd, const char *path, uid_t uid,
    gid_t gid, int lflag)
{
	struct vnode *vp;
	file_t *fp;
	bool empty;
	int error;

	if (lflag & ~(LINUX_AT_SYMLINK_NOFOLLOW | LINUX_AT_EMPTY_PATH))
		return EINVAL;
	error = linux_is_empty_path(path, lflag, &empty);
	if (error != 0)
		return error;
	if (!empty)
		return do_sys_chownat(l, fd, path, uid, gid,
		    linux_to_bsd_atflags(lflag));

	error = linux_empty_file(l, fd, &vp, &fp);
	if (error != 0)
		return error;
	if (vp != NULL)
		error = vn_change_owner(vp, uid, gid, l, 0);
	else if (fp->f_ops->fo_chown != NULL)
		error = (*fp->f_ops->fo_chown)(fp, uid, gid, l, 0);
	else
		error = EINVAL;
	linux_empty_done(fd, vp, fp);
	return error;
}

int
linux_sys_fchownat(struct lwp *l, const struct linux_sys_fchownat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) path;
		syscallarg(uid_t) owner;
		syscallarg(gid_t) group;
		syscallarg(int) flag;
	} */
	return linux_do_fchownat(l, SCARG(uap, fd), SCARG(uap, path),
	    SCARG(uap, owner), SCARG(uap, group), SCARG(uap, flag));
}

int
linux_do_fchmodat2(struct lwp *l, int fd, const char *path, int mode,
    int lflag)
{
	struct vnode *vp;
	file_t *fp;
	bool empty;
	int error;

	if (lflag & ~(LINUX_AT_SYMLINK_NOFOLLOW | LINUX_AT_EMPTY_PATH))
		return EINVAL;
	error = linux_is_empty_path(path, lflag, &empty);
	if (error != 0)
		return error;
	if (empty) {
		error = linux_empty_file(l, fd, &vp, &fp);
		if (error != 0)
			return error;
		if (vp != NULL)
			error = vn_change_mode(vp, mode, l);
		else if (fp->f_ops->fo_chmod != NULL)
			error = (*fp->f_ops->fo_chmod)(fp, mode, l);
		else
			error = EINVAL;
		linux_empty_done(fd, vp, fp);
		return error;
	}
	if ((lflag & LINUX_AT_SYMLINK_NOFOLLOW) == 0)
		return do_sys_chmodat(l, fd, path, mode, AT_SYMLINK_FOLLOW);

	/* Linux has no modes for symbolic links. */
	error = fd_nameiat_simple_user(l, fd, path,
	    NSM_NOFOLLOW_TRYEMULROOT, &vp);
	if (error != 0)
		return error;
	error = vp->v_type == VLNK ? EOPNOTSUPP : vn_change_mode(vp, mode, l);
	vrele(vp);
	return error;
}

int
linux_sys_fchmodat2(struct lwp *l, const struct linux_sys_fchmodat2_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) path;
		syscallarg(linux_umode_t) mode;
		syscallarg(int) flags;
	} */

	return linux_do_fchmodat2(l, SCARG(uap, fd), SCARG(uap, path),
	    SCARG(uap, mode), SCARG(uap, flags));
}

int
linux_sys_faccessat(struct lwp *l, const struct linux_sys_faccessat_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) path;
		syscallarg(int) amode;
	} */

	return do_sys_accessat(l, SCARG(uap, fd), SCARG(uap, path),
	     SCARG(uap, amode), AT_SYMLINK_FOLLOW);
}

/*
 * This is just fsync() for now (just as it is in the Linux kernel)
 * Note: this is not implemented under Linux on Alpha and Arm
 *	but should still be defined in our syscalls.master.
 *	(syscall #148 on the arm)
 */
int
linux_sys_fdatasync(struct lwp *l, const struct linux_sys_fdatasync_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
	} */

	return sys_fsync(l, (const void *)uap, retval);
}

/*
 * pread(2).
 */
int
linux_sys_pread(struct lwp *l, const struct linux_sys_pread_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(void *) buf;
		syscallarg(size_t) nbyte;
		syscallarg(off_t) offset;
	} */
	struct sys_pread_args pra;

	memset(&pra, 0, sizeof(pra));
	SCARG(&pra, fd) = SCARG(uap, fd);
	SCARG(&pra, buf) = SCARG(uap, buf);
	SCARG(&pra, nbyte) = SCARG(uap, nbyte);
	SCARG(&pra, PAD) = 0;
	SCARG(&pra, offset) = SCARG(uap, offset);

	return sys_pread(l, &pra, retval);
}

/*
 * pwrite(2).
 */
int
linux_sys_pwrite(struct lwp *l, const struct linux_sys_pwrite_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(void *) buf;
		syscallarg(size_t) nbyte;
		syscallarg(off_t) offset;
	} */
	struct sys_pwrite_args pra;

	memset(&pra, 0, sizeof(pra));
	SCARG(&pra, fd) = SCARG(uap, fd);
	SCARG(&pra, buf) = SCARG(uap, buf);
	SCARG(&pra, nbyte) = SCARG(uap, nbyte);
	SCARG(&pra, PAD) = 0;
	SCARG(&pra, offset) = SCARG(uap, offset);

	return sys_pwrite(l, &pra, retval);
}

/*
 * preadv(2)
 */
int
linux_sys_preadv(struct lwp *l, const struct linux_sys_preadv_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const struct iovec *) iovp;
		syscallarg(int) iovcnt;
		syscallarg(unsigned long) off_lo;
		syscallarg(unsigned long) off_hi;
	} */
	struct sys_preadv_args ua;

	memset(&ua, 0, sizeof(ua));
	SCARG(&ua, fd) = SCARG(uap, fd);
	SCARG(&ua, iovp) = SCARG(uap, iovp);
	SCARG(&ua, iovcnt) = SCARG(uap, iovcnt);
	SCARG(&ua, PAD) = 0;
	SCARG(&ua, offset) = linux_hilo_to_off_t(SCARG(uap, off_hi),
						 SCARG(uap, off_lo));
	return sys_preadv(l, &ua, retval);
}

/*
 * pwritev(2)
 */
int
linux_sys_pwritev(struct lwp *l, const struct linux_sys_pwritev_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const struct iovec *) iovp;
		syscallarg(int) iovcnt;
		syscallarg(unsigned long) off_lo;
		syscallarg(unsigned long) off_hi;
	} */
	struct sys_pwritev_args ua;

	memset(&ua, 0, sizeof(ua));
	SCARG(&ua, fd) = SCARG(uap, fd);
	SCARG(&ua, iovp) = (const void *)SCARG(uap, iovp);
	SCARG(&ua, iovcnt) = SCARG(uap, iovcnt);
	SCARG(&ua, PAD) = 0;
	SCARG(&ua, offset) = linux_hilo_to_off_t(SCARG(uap, off_hi),
						 SCARG(uap, off_lo));
	return sys_pwritev(l, &ua, retval);
}

/*
 * writev(2)
 */
int
linux_sys_writev(struct lwp *l, const struct linux_sys_writev_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const struct iovec *) iovp;
		syscallarg(int) iovcnt;
	} */

	int iovcnt = SCARG(uap, iovcnt);

	if (iovcnt == 0) {
		*retval = 0;
		return 0;
	}

	struct sys_writev_args wra;

	memset(&wra, 0, sizeof(wra));
	SCARG(&wra, fd) = SCARG(uap, fd);
	SCARG(&wra, iovp) = SCARG(uap, iovp);
	SCARG(&wra, iovcnt) = iovcnt;

	return sys_writev(l, &wra, retval);
}

int
linux_sys_dup3(struct lwp *l, const struct linux_sys_dup3_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) from;
		syscallarg(int) to;
		syscallarg(int) flags;
	} */
	int flags;

	flags = linux_to_bsd_ioflags(SCARG(uap, flags));
	if ((flags & ~O_CLOEXEC) != 0)
		return EINVAL;

	if (SCARG(uap, from) == SCARG(uap, to))
		return EINVAL;

	return dodup(l, SCARG(uap, from), SCARG(uap, to), flags, retval);
}

int
linux_to_bsd_atflags(int lflags)
{
	int bflags = 0;

	if (lflags & LINUX_AT_SYMLINK_NOFOLLOW)
		bflags |= AT_SYMLINK_NOFOLLOW;
	if (lflags & LINUX_AT_REMOVEDIR)
		bflags |= AT_REMOVEDIR;
	if (lflags & LINUX_AT_SYMLINK_FOLLOW)
		bflags |= AT_SYMLINK_FOLLOW;

	return bflags;
}

int
linux_do_faccessat2(struct lwp *l, int fd, const char *path, int mode,
    int lflag)
{
	struct vnode *vp;
	file_t *fp;
	bool empty;
	int error;

	if (lflag & ~(LINUX_AT_EACCESS | LINUX_AT_SYMLINK_NOFOLLOW |
	    LINUX_AT_EMPTY_PATH))
		return EINVAL;
	error = linux_is_empty_path(path, lflag, &empty);
	if (error != 0)
		return error;
	if (!empty)
		return do_sys_accessat(l, fd, path, mode,
		    linux_to_bsd_atflags(lflag));

	error = linux_empty_file(l, fd, &vp, &fp);
	if (error != 0)
		return error;
	if (vp != NULL)
		error = do_sys_access_vnode(l, vp, mode,
		    linux_to_bsd_atflags(lflag));
	else if ((mode & ~(R_OK | W_OK | X_OK)) != 0)
		error = EINVAL;
	else
		error = (mode & X_OK) != 0 ? EACCES : 0;
	linux_empty_done(fd, vp, fp);
	return error;
}

int
linux_sys_faccessat2(lwp_t *l, const struct linux_sys_faccessat2_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) path;
		syscallarg(int) amode;
		syscallarg(int) flags;
	} */
	return linux_do_faccessat2(l, SCARG(uap, fd), SCARG(uap, path),
	    SCARG(uap, amode), SCARG(uap, flags));
}

int
linux_sys_sync_file_range(lwp_t *l,
    const struct linux_sys_sync_file_range_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(off_t) offset;
		syscallarg(off_t) nbytes;
		syscallarg(unsigned int) flags;
	} */

	struct sys_fsync_range_args ua;

	if (SCARG(uap, offset) < 0 || SCARG(uap, nbytes) < 0 ||
	    ((SCARG(uap, flags) & ~LINUX_SYNC_FILE_RANGE_ALL) != 0))
		return EINVAL;
	if (SCARG(uap, flags) == 0)
		return 0;

	memset(&ua, 0, sizeof(ua));

	/* Fill ua with uap */
	SCARG(&ua, fd) = SCARG(uap, fd);
	/*
	 * There's no promise about the file's size and blocks on Linux, but
	 * ours has to be one of the kinds that fsync_range(2) knows.
	 */
	SCARG(&ua, flags) = FDATASYNC;

	/* Round down offset to page boundary */
	SCARG(&ua, start) = rounddown(SCARG(uap, offset), PAGE_SIZE);
	SCARG(&ua, length) = SCARG(uap, nbytes);
	if (SCARG(&ua, length) != 0) {
		/* Round up length to nbytes+offset to page boundary */
		SCARG(&ua, length) = roundup(SCARG(uap, nbytes)
		    + SCARG(uap, offset) - SCARG(&ua, start), PAGE_SIZE);
	}

	return sys_fsync_range(l, &ua, retval);
}

int
linux_sys_syncfs(lwp_t *l, const struct linux_sys_syncfs_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
	} */

	const int fd = SCARG(uap, fd);
	struct mount *mp;
	file_t *fp;
	int asyncflag, error;

	/* This holds the file, and the file holds the vnode. */
	if ((error = fd_getvnode(fd, &fp)) != 0)
		return error;
	mp = fp->f_vnode->v_mount;

	/* Unlike sync(2), this waits, and tells about errors. */
	mutex_enter(mp->mnt_updating);
	if ((mp->mnt_flag & MNT_RDONLY) == 0) {
		asyncflag = mp->mnt_flag & MNT_ASYNC;
		mp->mnt_flag &= ~MNT_ASYNC;
		error = VFS_SYNC(mp, MNT_WAIT, l->l_cred);
		mp->mnt_flag |= asyncflag;
	}
	mutex_exit(mp->mnt_updating);

	fd_putfile(fd);
	return error;
}

int
linux_sys_renameat2(struct lwp *l, const struct linux_sys_renameat2_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fromfd;
		syscallarg(const char *) from;
		syscallarg(int) tofd;
		syscallarg(const char *) to;
		syscallarg(unsigned int) flags;
	} */

	struct sys_renameat_args ua;

	memset(&ua, 0, sizeof(ua));
	SCARG(&ua, fromfd) = SCARG(uap, fromfd);
	SCARG(&ua, from) = SCARG(uap, from);
	SCARG(&ua, tofd) = SCARG(uap, tofd);
	SCARG(&ua, to) = SCARG(uap, to);

	unsigned int flags = SCARG(uap, flags);
	int error;

	if (flags != 0) {
		if (flags & ~LINUX_RENAME_ALL)
			return EINVAL;
		if ((flags & LINUX_RENAME_EXCHANGE) != 0 &&
		    (flags & (LINUX_RENAME_NOREPLACE | LINUX_RENAME_WHITEOUT))
		    != 0)
			return EINVAL;
		/*
		 * Suppoting renameat2 flags without support from file systems
		 * becomes a messy affair cause of locks and how VOP_RENAME
		 * protocol is implemented. So, return EOPNOTSUPP for now.
		 */
		return EOPNOTSUPP;
	}

	error = sys_renameat(l, &ua, retval);
	return error;
}

/*
 * Copy up to len bytes from one file to another.  With a pointer to an
 * offset, copy from or to there and leave the file's own offset alone.
 * Counts what was written; an error after that isn't one.
 */
static int
linux_copy_file(struct lwp *l, file_t *fp_in, off_t *off_in, file_t *fp_out,
    off_t *off_out, size_t len, register_t *retval)
{
	struct uio auio;
	struct iovec aiov;
	size_t bufsize, nread, nwritten, total = 0;
	off_t pos;
	char *buf;
	int error = 0;

	if (len == 0) {
		*retval = 0;
		return 0;
	}

	bufsize = MIN(len, LINUX_COPY_CHUNK);
	buf = kmem_alloc(bufsize, KM_SLEEP);

	while (total < len) {
		aiov.iov_base = buf;
		aiov.iov_len = MIN(bufsize, len - total);
		auio.uio_iov = &aiov;
		auio.uio_iovcnt = 1;
		auio.uio_resid = aiov.iov_len;
		auio.uio_rw = UIO_READ;
		UIO_SETUP_SYSSPACE(&auio);

		/*
		 * Read without moving the offset: less may be written than
		 * is read.
		 */
		if (off_in != NULL)
			pos = *off_in;
		else {
			mutex_enter(&fp_in->f_lock);
			pos = fp_in->f_offset;
			mutex_exit(&fp_in->f_lock);
		}
		nread = auio.uio_resid;
		error = (*fp_in->f_ops->fo_read)(fp_in, &pos, &auio,
		    fp_in->f_cred, 0);
		nread -= auio.uio_resid;
		if (nread == 0)
			break;

		aiov.iov_base = buf;
		aiov.iov_len = nread;
		auio.uio_iov = &aiov;
		auio.uio_iovcnt = 1;
		auio.uio_resid = nread;
		auio.uio_rw = UIO_WRITE;
		UIO_SETUP_SYSSPACE(&auio);

		if (off_out != NULL)
			error = (*fp_out->f_ops->fo_write)(fp_out, off_out,
			    &auio, fp_out->f_cred, 0);
		else
			error = (*fp_out->f_ops->fo_write)(fp_out,
			    &fp_out->f_offset, &auio, fp_out->f_cred,
			    FOF_UPDATE_OFFSET);
		nwritten = nread - auio.uio_resid;

		if (off_out != NULL)
			*off_out += nwritten;
		if (off_in != NULL)
			*off_in += nwritten;
		else {
			mutex_enter(&fp_in->f_lock);
			fp_in->f_offset += nwritten;
			mutex_exit(&fp_in->f_lock);
		}
		total += nwritten;
		if (error != 0 || nwritten < nread)
			break;

		/* A long copy can be interrupted. */
		if (preempt_needed())
			preempt();
		if (total < len && sigispending(l, 0)) {
			error = EINTR;
			break;
		}
	}
	kmem_free(buf, bufsize);

	if (error == EPIPE && fp_out->f_type == DTYPE_SOCKET) {
		mutex_enter(&proc_lock);
		psignal(l->l_proc, SIGPIPE);
		mutex_exit(&proc_lock);
	}
	if (total != 0)
		error = 0;
	*retval = total;
	return error;
}

int
linux_sys_copy_file_range(lwp_t *l,
    const struct linux_sys_copy_file_range_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) fd_in;
		syscallarg(unsigned long) off_in;
		syscallarg(int) fd_out;
		syscallarg(unsigned long) off_out;
		syscallarg(size_t) len;
		syscallarg(unsigned int) flags;
	} */
	const off_t OFF_MAX = __type_max(off_t);
	const int fd_in = SCARG(uap, fd_in);
	const int fd_out = SCARG(uap, fd_out);
	const size_t len = SCARG(uap, len);
	file_t *fp_in, *fp_out;
	off_t off_in, off_out;
	int error;

	if (SCARG(uap, flags) != 0)
		return EINVAL;

	error = fd_getvnode(fd_in, &fp_in);
	if (error)
		return error;
	error = fd_getvnode(fd_out, &fp_out);
	if (error) {
		fd_putfile(fd_in);
		return error;
	}

	if (fp_in->f_vnode->v_type == VDIR || fp_out->f_vnode->v_type == VDIR) {
		error = EISDIR;
		goto out;
	}
	if (fp_in->f_vnode->v_type != VREG || fp_out->f_vnode->v_type != VREG) {
		error = EINVAL;
		goto out;
	}
	if ((fp_in->f_flag & FREAD) == 0 ||
	    (fp_out->f_flag & FWRITE) == 0 ||
	    (fp_out->f_flag & FAPPEND) != 0) {
		error = EBADF;
		goto out;
	}

	if (SCARG(uap, off_in) != NULL)
		error = copyin(SCARG(uap, off_in), &off_in, sizeof(off_in));
	else
		off_in = fp_in->f_offset;
	if (error)
		goto out;
	if (SCARG(uap, off_out) != NULL)
		error = copyin(SCARG(uap, off_out), &off_out, sizeof(off_out));
	else
		off_out = fp_out->f_offset;
	if (error)
		goto out;

	if ((uint64_t)off_in + len < len || (uint64_t)off_out + len < len) {
		error = EOVERFLOW;
		goto out;
	}
	if (off_in < 0 || off_out < 0) {
		error = EINVAL;
		goto out;
	}
	if (len > OFF_MAX - off_out || len > OFF_MAX - off_in) {
		error = EOVERFLOW;
		goto out;
	}

	/* The two ranges may not overlap. */
	if (fp_in->f_vnode == fp_out->f_vnode && len > 0 &&
	    off_in < off_out + (off_t)len && off_out < off_in + (off_t)len) {
		error = EINVAL;
		goto out;
	}

	error = linux_copy_file(l, fp_in,
	    SCARG(uap, off_in) != NULL ? &off_in : NULL, fp_out,
	    SCARG(uap, off_out) != NULL ? &off_out : NULL, len, retval);
	if (error)
		goto out;

	if (SCARG(uap, off_in) != NULL)
		error = copyout(&off_in, SCARG(uap, off_in), sizeof(off_in));
	if (error == 0 && SCARG(uap, off_out) != NULL)
		error = copyout(&off_out, SCARG(uap, off_out), sizeof(off_out));
out:
	fd_putfile(fd_out);
	fd_putfile(fd_in);
	return error;
}

#ifdef _LP64
/*
 * sendfile(2): from a file to anything that can be written.
 */
int
linux_sys_sendfile(struct lwp *l, const struct linux_sys_sendfile_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) out_fd;
		syscallarg(int) in_fd;
		syscallarg(off_t *) offset;
		syscallarg(size_t) count;
	} */
	const int fd_in = SCARG(uap, in_fd);
	const int fd_out = SCARG(uap, out_fd);
	/* As much as Linux does at a time. */
	const size_t len = MIN(SCARG(uap, count), INT_MAX & ~PAGE_MASK);
	file_t *fp_in, *fp_out;
	off_t off;
	int error;

	if ((fp_in = fd_getfile(fd_in)) == NULL)
		return EBADF;
	if ((fp_out = fd_getfile(fd_out)) == NULL) {
		fd_putfile(fd_in);
		return EBADF;
	}

	if ((fp_in->f_flag & FREAD) == 0 || (fp_out->f_flag & FWRITE) == 0) {
		error = EBADF;
		goto out;
	}
	if (fp_in->f_type != DTYPE_VNODE ||
	    (fp_in->f_vnode->v_type != VREG &&
	     fp_in->f_vnode->v_type != VBLK) ||
	    (fp_out->f_flag & FAPPEND) != 0) {
		error = EINVAL;
		goto out;
	}

	if (SCARG(uap, offset) != NULL) {
		error = copyin(SCARG(uap, offset), &off, sizeof(off));
		if (error)
			goto out;
		if (off < 0) {
			error = EINVAL;
			goto out;
		}
	}
	error = linux_copy_file(l, fp_in,
	    SCARG(uap, offset) != NULL ? &off : NULL, fp_out, NULL, len,
	    retval);
	if (error == 0 && SCARG(uap, offset) != NULL)
		error = copyout(&off, SCARG(uap, offset), sizeof(off));
out:
	fd_putfile(fd_out);
	fd_putfile(fd_in);
	return error;
}

/*
 * preadv2(2) and pwritev2(2): an offset of -1 is the file's own.  Of the
 * flags, we know those that ask for more than we can only by being slower,
 * and refuse those that a program must know about.
 */
static int
linux_rwf_check(int flags, bool wr)
{
	int ok = LINUX_RWF_HIPRI | LINUX_RWF_DONTCACHE;

	if (wr)
		ok |= LINUX_RWF_DSYNC | LINUX_RWF_SYNC;
	return (flags & ~ok) != 0 ? EOPNOTSUPP : 0;
}

int
linux_sys_preadv2(struct lwp *l, const struct linux_sys_preadv2_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const struct iovec *) iovp;
		syscallarg(unsigned long) iovcnt;
		syscallarg(unsigned long) offlo;
		syscallarg(unsigned long) offhi;
		syscallarg(int) flags;
	} */
	off_t off = SCARG(uap, offlo);
	int error;

	error = linux_rwf_check(SCARG(uap, flags), false);
	if (error)
		return error;
	if (SCARG(uap, iovcnt) > IOV_MAX || off < -1)
		return EINVAL;
	return do_filereadv(SCARG(uap, fd), SCARG(uap, iovp),
	    SCARG(uap, iovcnt), off == -1 ? NULL : &off,
	    off == -1 ? FOF_UPDATE_OFFSET : 0, retval);
}

int
linux_sys_pwritev2(struct lwp *l, const struct linux_sys_pwritev2_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const struct iovec *) iovp;
		syscallarg(unsigned long) iovcnt;
		syscallarg(unsigned long) offlo;
		syscallarg(unsigned long) offhi;
		syscallarg(int) flags;
	} */
	const int fd = SCARG(uap, fd);
	const int flags = SCARG(uap, flags);
	off_t off = SCARG(uap, offlo);
	struct sys_fsync_range_args fsa;
	register_t dummy;
	int error;

	error = linux_rwf_check(flags, true);
	if (error)
		return error;
	if (SCARG(uap, iovcnt) > IOV_MAX || off < -1)
		return EINVAL;
	error = do_filewritev(fd, SCARG(uap, iovp), SCARG(uap, iovcnt),
	    off == -1 ? NULL : &off, off == -1 ? FOF_UPDATE_OFFSET : 0,
	    retval);
	if (error || (flags & (LINUX_RWF_DSYNC | LINUX_RWF_SYNC)) == 0)
		return error;

	memset(&fsa, 0, sizeof(fsa));
	SCARG(&fsa, fd) = fd;
	SCARG(&fsa, flags) = (flags & LINUX_RWF_SYNC) != 0 ?
	    FFILESYNC : FDATASYNC;
	return sys_fsync_range(l, &fsa, &dummy);
}
#endif /* _LP64 */

#define LINUX_NOT_SUPPORTED(fun) \
int \
fun(struct lwp *l, const struct fun##_args *uap, register_t *retval) \
{ \
	return EOPNOTSUPP; \
}

LINUX_NOT_SUPPORTED(linux_sys_setxattr)
LINUX_NOT_SUPPORTED(linux_sys_lsetxattr)
LINUX_NOT_SUPPORTED(linux_sys_fsetxattr)

LINUX_NOT_SUPPORTED(linux_sys_getxattr)
LINUX_NOT_SUPPORTED(linux_sys_lgetxattr)
LINUX_NOT_SUPPORTED(linux_sys_fgetxattr)

LINUX_NOT_SUPPORTED(linux_sys_listxattr)
LINUX_NOT_SUPPORTED(linux_sys_llistxattr)
LINUX_NOT_SUPPORTED(linux_sys_flistxattr)

LINUX_NOT_SUPPORTED(linux_sys_removexattr)
LINUX_NOT_SUPPORTED(linux_sys_lremovexattr)
LINUX_NOT_SUPPORTED(linux_sys_fremovexattr)

/*
 * For now just return EOPNOTSUPP, this makes glibc posix_fallocate()
 * to fallback to emulation.
 * XXX Right now no filesystem actually implements fallocate support,
 * so no need for mapping.
 */
LINUX_NOT_SUPPORTED(linux_sys_fallocate)

/*
 * Copy what one pipe holds into another, without taking it out.  dash(1)
 * reads lines from pipes with this.
 */
int
linux_do_tee(struct lwp *l, int fdin, int fdout, size_t len,
    unsigned int flags, register_t *retval)
{
	file_t *in, *out;
	size_t done;
	int error;

	if ((flags & ~LINUX_SPLICE_F_ALL) != 0)
		return EINVAL;
	if ((in = fd_getfile(fdin)) == NULL)
		return EBADF;
	if ((out = fd_getfile(fdout)) == NULL) {
		fd_putfile(fdin);
		return EBADF;
	}
	error = pipe_tee(in, out, len,
	    (flags & LINUX_SPLICE_F_NONBLOCK) != 0, &done);
	if (error == EPIPE && (out->f_flag & FNOSIGPIPE) == 0) {
		mutex_enter(&proc_lock);
		psignal(l->l_proc, SIGPIPE);
		mutex_exit(&proc_lock);
	}
	fd_putfile(fdout);
	fd_putfile(fdin);
	if (error == 0)
		*retval = done;
	return error;
}

int
linux_sys_tee(struct lwp *l, const struct linux_sys_tee_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) infd;
		syscallarg(int) outfd;
		syscallarg(size_t) len;
		syscallarg(unsigned int) flags;
	} */

	return linux_do_tee(l, SCARG(uap, infd), SCARG(uap, outfd),
	    SCARG(uap, len), SCARG(uap, flags), retval);
}
