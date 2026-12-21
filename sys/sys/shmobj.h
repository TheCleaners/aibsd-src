/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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

#ifndef _SYS_SHMOBJ_H_
#define _SYS_SHMOBJ_H_

/*
 * Shared memory objects: the memory behind memfd_create(2) and, with a
 * name, shm_open(2).  An object is anonymous memory with a size, a mode,
 * an owner and times; every open file holds a reference, and so does a
 * name entry while the object has one.  Mappings hold the memory (the
 * uvm object), not the shmobj.
 */

#if defined(_KERNEL) || defined(_KMEMUSER)

#include <sys/param.h>
#include <sys/types.h>
#include <sys/mutex.h>
#include <sys/rwlock.h>
#include <sys/time.h>

struct file;
struct shm_ns;
struct uvm_object;

struct shmobj {
	/*
	 * so_lock orders contents against size: readers of the data hold
	 * it shared, anything that changes so_size or so_seals, or moves
	 * a file offset, holds it exclusive.  It is held across copies to
	 * and from user space, so it is a sleepable lock.
	 */
	krwlock_t		so_lock;
	struct uvm_object	*so_uobj;
	off_t			so_size;
	int			so_seals;

	/* so_mtx: the attributes; never held across a sleep. */
	kmutex_t		so_mtx;
	mode_t			so_mode;	/* permission bits only */
	uid_t			so_uid;
	gid_t			so_gid;
	nlink_t			so_nlink;	/* 1 while named */
	struct timespec		so_btime;
	struct timespec		so_atime;
	struct timespec		so_mtime;
	struct timespec		so_ctime;

	volatile unsigned	so_refcnt;	/* files + name entry */
	ino_t			so_ino;		/* unique, for st_ino */
	struct shm_ns		*so_ns;		/* charged to */
	bool			so_counted;	/* one of ns_objects */
	char			so_label[NAME_MAX + 2];	/* F_GETPATH: "/" name */
};

/* fcntl(2) seals; F_SEAL_ANY_WRITE: either write seal. */
#define	SHM_SEAL_ANY_WRITE	(F_SEAL_WRITE | F_SEAL_FUTURE_WRITE)
#define	SHM_KNOWN_SEALS		(F_SEAL_SEAL | F_SEAL_SHRINK | F_SEAL_GROW | \
				 F_SEAL_WRITE | F_SEAL_FUTURE_WRITE)

#endif	/* _KERNEL || _KMEMUSER */

#ifdef _KERNEL

extern const struct fileops shmobj_fileops;

struct shmobj *shmobj_create(kauth_cred_t, mode_t, const char *);
void	shmobj_ref(struct shmobj *);
void	shmobj_rele(struct shmobj *);

#endif	/* _KERNEL */

#endif	/* _SYS_SHMOBJ_H_ */
