/*	$NetBSD: linux_inotify.c,v 1.11 2026/09/20 13:48:00 riastradh Exp $	*/

/*-
 * Copyright (c) 2023 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Theodore Preduta.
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
#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_inotify.c,v 1.11 2026/09/20 13:48:00 riastradh Exp $");

#include <sys/param.h>
#include <sys/inotify.h>
#include <sys/namei.h>
#include <sys/syscallargs.h>

#include <compat/linux/common/linux_machdep.h>
#include <compat/linux/common/linux_inotify.h>
#include <compat/linux/common/linux_ipc.h>
#include <compat/linux/common/linux_sem.h>
#include <compat/linux/common/linux_signal.h>

#include <compat/linux/linux_syscallargs.h>

/*
 * inotify(2).  The native calls do the work, see kern/vfs_inotify.c.  The
 * events and their layout are the same; only the flags of inotify_init1(2)
 * have other values, and paths are looked up in the emulation root first.
 */
__CTASSERT(sizeof(struct linux_inotify_event) == sizeof(struct inotify_event));
__CTASSERT(offsetof(struct linux_inotify_event, name) ==
    offsetof(struct inotify_event, name));
__CTASSERT(LINUX_IN_ACCESS == IN_ACCESS);
__CTASSERT(LINUX_IN_MODIFY == IN_MODIFY);
__CTASSERT(LINUX_IN_ATTRIB == IN_ATTRIB);
__CTASSERT(LINUX_IN_CLOSE_WRITE == IN_CLOSE_WRITE);
__CTASSERT(LINUX_IN_CLOSE_NOWRITE == IN_CLOSE_NOWRITE);
__CTASSERT(LINUX_IN_OPEN == IN_OPEN);
__CTASSERT(LINUX_IN_MOVED_FROM == IN_MOVED_FROM);
__CTASSERT(LINUX_IN_MOVED_TO == IN_MOVED_TO);
__CTASSERT(LINUX_IN_CREATE == IN_CREATE);
__CTASSERT(LINUX_IN_DELETE == IN_DELETE);
__CTASSERT(LINUX_IN_DELETE_SELF == IN_DELETE_SELF);
__CTASSERT(LINUX_IN_MOVE_SELF == IN_MOVE_SELF);
__CTASSERT(LINUX_IN_UNMOUNT == IN_UNMOUNT);
__CTASSERT(LINUX_IN_Q_OVERFLOW == IN_Q_OVERFLOW);
__CTASSERT(LINUX_IN_IGNORED == IN_IGNORED);
__CTASSERT(LINUX_IN_ONLYDIR == IN_ONLYDIR);
__CTASSERT(LINUX_IN_DONT_FOLLOW == IN_DONT_FOLLOW);
__CTASSERT(LINUX_IN_EXCL_UNLINK == IN_EXCL_UNLINK);
__CTASSERT(LINUX_IN_MASK_CREATE == IN_MASK_CREATE);
__CTASSERT(LINUX_IN_MASK_ADD == IN_MASK_ADD);
__CTASSERT(LINUX_IN_ISDIR == IN_ISDIR);
__CTASSERT(LINUX_IN_ONESHOT == IN_ONESHOT);

#ifndef __aarch64__
/*
 * inotify_init(2).  Initialize a new inotify fd with flags=0.
 */
int
linux_sys_inotify_init(struct lwp *l, const void *v, register_t *retval)
{

	return do_inotify_init(l, 0, retval);
}
#endif

/*
 * inotify_init1(2).  Initialize a new inotify fd with the given flags.
 */
int
linux_sys_inotify_init1(struct lwp *l,
    const struct linux_sys_inotify_init1_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) flags;
	} */
	const int lflags = SCARG(uap, flags);
	int flags = 0;

	if ((lflags & ~LINUX_IN_ALL_FLAGS) != 0)
		return EINVAL;
	if ((lflags & LINUX_IN_NONBLOCK) != 0)
		flags |= IN_NONBLOCK;
	if ((lflags & LINUX_IN_CLOEXEC) != 0)
		flags |= IN_CLOEXEC;

	return do_inotify_init(l, flags, retval);
}

/*
 * inotify_add_watch(2).  Watch a file, or change the mask of its watch.
 */
int
linux_sys_inotify_add_watch(struct lwp *l,
    const struct linux_sys_inotify_add_watch_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(const char *) pathname;
		syscallarg(uint32_t) mask;
	} */

	return do_inotify_add_watch(l, SCARG(uap, fd), SCARG(uap, pathname),
	    SCARG(uap, mask), TRYEMULROOT, retval);
}

/*
 * inotify_rm_watch(2).  End a watch.
 */
int
linux_sys_inotify_rm_watch(struct lwp *l,
    const struct linux_sys_inotify_rm_watch_args *uap, register_t *retval)
{
	/* {
		syscallarg(int) fd;
		syscallarg(int) wd;
	} */

	return do_inotify_rm_watch(l, SCARG(uap, fd), SCARG(uap, wd), retval);
}
