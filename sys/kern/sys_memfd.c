/*	$NetBSD: sys_memfd.c,v 1.14 2026/12/18 22:28:13 christos Exp $	*/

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
__KERNEL_RCSID(0, "$NetBSD: sys_memfd.c,v 1.14 2026/12/18 22:28:13 christos Exp $");

#include <sys/param.h>
#include <sys/types.h>

#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/kauth.h>
#include <sys/lwp.h>
#include <sys/mman.h>
#include <sys/proc.h>
#include <sys/sdt.h>
#include <sys/shmobj.h>
#include <sys/syscallargs.h>

static const char memfd_prefix[] = "memfd:";

/*
 * memfd_create(2).  Create a file descriptor associated with anonymous
 * memory: a shared memory object without a name, with the mode a Linux
 * memfd has (0777, changeable with fchmod(2)).
 */
int
sys_memfd_create(struct lwp *l, const struct sys_memfd_create_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(const char *) name;
		syscallarg(unsigned int) flags;
	} */
	char label[NAME_MAX + 1];
	int error, fd;
	file_t *fp;
	struct shmobj *so;
	struct proc *p = l->l_proc;
	const unsigned int flags = SCARG(uap, flags);

	if (flags & ~(MFD_CLOEXEC|MFD_CLOFORK|MFD_ALLOW_SEALING))
		return SET_ERROR(EINVAL);

	CTASSERT(sizeof(memfd_prefix) < NAME_MAX); /* sanity check */
	strcpy(label, memfd_prefix);
	error = copyinstr(SCARG(uap, name), &label[sizeof(memfd_prefix) - 1],
	    sizeof(label) - sizeof(memfd_prefix), NULL);
	if (error != 0)
		return error;

	error = fd_allocfile(&fp, &fd);
	if (error != 0)
		return error;

	so = shmobj_create(l->l_cred, ACCESSPERMS, label);
	if ((flags & MFD_ALLOW_SEALING) == 0)
		so->so_seals |= F_SEAL_SEAL;

	fp->f_flag = FREAD|FWRITE;
	fp->f_type = DTYPE_MEMFD;
	fp->f_ops = &shmobj_fileops;
	fp->f_shm = so;
	fd_set_exclose(l, fd, (flags & MFD_CLOEXEC) != 0);
	fd_set_foclose(l, fd, (flags & MFD_CLOFORK) != 0);
	fd_affix(p, fp, fd);

	*retval = fd;
	return 0;
}
