/*	$NetBSD: file.h,v 1.7 2021/12/19 10:39:06 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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

#ifndef _LINUX_FILE_H_
#define _LINUX_FILE_H_

/*
 * Descriptors for Linux files.  Linux reserves a descriptor number
 * first (get_unused_fd_flags), creates the file independently, then
 * installs it (fd_install) or gives the number back (put_unused_fd).
 * See linux_kfile.c for how this maps onto NetBSD's fd_allocfile,
 * fd_affix and fd_abort.
 */

#include <linux/file_netbsd.h>

#include <linux/cleanup.h>
#include <linux/fs.h>

#define	fd_install		linux_fd_install
#define	fget			linux_fget
#define	get_unused_fd_flags	linux_get_unused_fd_flags
#define	put_unused_fd		linux_put_unused_fd

int	get_unused_fd_flags(unsigned);
void	put_unused_fd(unsigned);
void	fd_install(unsigned, struct file *);
struct file *
	fget(unsigned);

/* A borrowed reference to the Linux file behind a descriptor.  */
struct fd {
	struct file	*file;
};

static inline struct fd
fdget(unsigned fd)
{

	return (struct fd){ .file = fget(fd) };
}

static inline void
fdput(struct fd f)
{

	if (f.file != NULL)
		fput(f.file);
}

#define	fd_file(f)	((f).file)
#define	fd_empty(f)	((f).file == NULL)

DEFINE_CLASS(fd, struct fd, fdput(_T), fdget(fd), int fd)

#endif  /* _LINUX_FILE_H_ */
