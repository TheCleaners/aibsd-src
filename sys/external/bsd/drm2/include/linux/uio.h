/*	$NetBSD$	*/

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

#ifndef _INCLUDE_LINUX_UIO_H_
#define _INCLUDE_LINUX_UIO_H_

#include <sys/types.h>

#include <linux/compiler.h>
#include <linux/types.h>

/*
 * Iterators over the data of a read or write: here one buffer, in user
 * or kernel space (Linux's ubuf and kvec kinds with one segment).  The
 * direction is the data's: a source for writes, a destination for
 * reads.
 */
#define	ITER_DEST	0
#define	ITER_SOURCE	1

struct kvec {
	void	*iov_base;
	size_t	iov_len;
};

struct iov_iter {
	int		data_source;	/* ITER_SOURCE or ITER_DEST */
	bool		user;		/* ubuf, else kvec */
	union {
		void __user	*ubuf;
		void		*kbuf;
	};
	size_t		count;		/* bytes left */
};

static inline void
iov_iter_ubuf(struct iov_iter *i, unsigned int direction, void __user *buf,
    size_t count)
{
	*i = (struct iov_iter){ .data_source = direction, .user = true,
	    .ubuf = buf, .count = count };
}

static inline void
iov_iter_kvec(struct iov_iter *i, unsigned int direction,
    const struct kvec *kvec, unsigned long nr_segs, size_t count)
{
	KASSERT(nr_segs == 1);
	KASSERT(count <= kvec->iov_len);
	*i = (struct iov_iter){ .data_source = direction, .user = false,
	    .kbuf = kvec->iov_base, .count = count };
}

static inline size_t
iov_iter_count(const struct iov_iter *i)
{
	return i->count;
}

/*
 * Take up to bytes bytes from a source iterator into addr; the value
 * is the number taken (less at a user page that cannot be read).
 */
static inline size_t
copy_from_iter(void *addr, size_t bytes, struct iov_iter *i)
{
	size_t n = MIN(bytes, i->count);

	KASSERT(i->data_source == ITER_SOURCE);
	if (i->user) {
		if (copyin(i->ubuf, addr, n) != 0)
			return 0;
		i->ubuf = (char __user *)i->ubuf + n;
	} else {
		memcpy(addr, i->kbuf, n);
		i->kbuf = (char *)i->kbuf + n;
	}
	i->count -= n;
	return n;
}

#include <linux/fs.h>

#endif	/* _INCLUDE_LINUX_UIO_H_ */
