/*	$NetBSD: kfifo.h,v 1.6 2021/12/19 12:33:02 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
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

#ifndef	_LINUX_KFIFO_H_
#define	_LINUX_KFIFO_H_

#include <sys/types.h>
#include <sys/errno.h>
#include <sys/mutex.h>

#include <linux/gfp.h>
#include <linux/slab.h>

/*
 * FIFOs of bytes.  The ring holds kfm_len bytes from index kfm_head
 * (read) to kfm_tail (write), wrapping at kfm_nbytes; its own lock
 * makes each operation atomic, so the _spinlocked forms, whose lock
 * Linux takes around them, are the plain ones.  As in Linux, kfifo_in
 * and kfifo_out copy as much as fits or is there and say how much.
 *
 * Sizes count bytes: right for struct kfifo, whose elements are bytes.
 * XXX Typed FIFOs (DECLARE_KFIFO with a wider type) count elements in
 * Linux; here they count bytes.
 */
struct kfifo_meta {
	kmutex_t	kfm_lock;
	size_t		kfm_head;
	size_t		kfm_tail;
	size_t		kfm_len;
	size_t		kfm_nbytes;
};

#define	_KFIFO_PTR_TYPE(TAG, TYPE)					      \
	struct TAG {							      \
		struct kfifo_meta	kf_meta;			      \
		TYPE			*kf_buf;			      \
	}

#define	_KFIFO_TYPE(TAG, TYPE, N)					      \
	struct TAG {							      \
		struct kfifo_meta	kf_meta;			      \
		TYPE			kf_buf[N];			      \
	}

#define	DECLARE_KFIFO_PTR(FIFO, TYPE)	_KFIFO_PTR_TYPE(, TYPE) FIFO
#define	DECLARE_KFIFO(FIFO, TYPE, N)	_KFIFO_TYPE(, TYPE, N) FIFO

#define	INIT_KFIFO(FIFO) do						      \
{									      \
	_init_kfifo(&(FIFO).kf_meta, sizeof((FIFO).kf_buf));		      \
} while (0)

#define	FINI_KFIFO(FIFO) do						      \
{									      \
	_fini_kfifo(&(FIFO).kf_meta);					      \
} while (0)

static inline void
_init_kfifo(struct kfifo_meta *meta, size_t nbytes)
{

	mutex_init(&meta->kfm_lock, MUTEX_DEFAULT, IPL_VM);
	meta->kfm_head = 0;
	meta->kfm_tail = 0;
	meta->kfm_len = 0;
	meta->kfm_nbytes = nbytes;
}

static inline void
_fini_kfifo(struct kfifo_meta *meta)
{

	mutex_destroy(&meta->kfm_lock);
}

_KFIFO_PTR_TYPE(kfifo, void);

#define	kfifo_alloc(FIFO, SIZE, GFP)					      \
	_kfifo_alloc(&(FIFO)->kf_meta, &(FIFO)->kf_buf, (SIZE), (GFP))

static inline int
_kfifo_alloc(struct kfifo_meta *meta, void *bufp, size_t nbytes, gfp_t gfp)
{
	void *buf;

	if (nbytes == 0)
		return -EINVAL;
	buf = kmalloc(nbytes, gfp);
	if (buf == NULL)
		return -ENOMEM;

	/* Type pun!  Hope void * == struct whatever *.  */
	memcpy(bufp, &buf, sizeof(void *));

	_init_kfifo(meta, nbytes);

	return 0;
}

#define	kfifo_free(FIFO)						      \
	_kfifo_free(&(FIFO)->kf_meta, &(FIFO)->kf_buf)

static inline void
_kfifo_free(struct kfifo_meta *meta, void *bufp)
{
	void *buf;

	mutex_destroy(&meta->kfm_lock);

	memcpy(&buf, bufp, sizeof(void *));
	kfree(buf);

	/* Paranoia.  */
	buf = NULL;
	memcpy(bufp, &buf, sizeof(void *));
}

#define	kfifo_len(FIFO)		((FIFO)->kf_meta.kfm_len)
#define	kfifo_size(FIFO)	((FIFO)->kf_meta.kfm_nbytes)
#define	kfifo_avail(FIFO)	(kfifo_size(FIFO) - kfifo_len(FIFO))
#define	kfifo_is_empty(FIFO)	(kfifo_len(FIFO) == 0)
#define	kfifo_is_full(FIFO)	(kfifo_avail(FIFO) == 0)

#define	kfifo_reset(FIFO)	_kfifo_reset(&(FIFO)->kf_meta)

static inline void
_kfifo_reset(struct kfifo_meta *meta)
{

	mutex_spin_enter(&meta->kfm_lock);
	meta->kfm_head = meta->kfm_tail = meta->kfm_len = 0;
	mutex_spin_exit(&meta->kfm_lock);
}

/* Copy n bytes out of the ring from index from; caller holds the lock.  */
static inline void
_kfifo_copy_out(const struct kfifo_meta *meta, const void *buf, size_t from,
    void *ptr, size_t n)
{
	const size_t first = MIN(n, meta->kfm_nbytes - from);

	memcpy(ptr, (const char *)buf + from, first);
	memcpy((char *)ptr + first, buf, n - first);
}

#define	kfifo_out_peek(FIFO, PTR, SIZE)					      \
	_kfifo_out_peek(&(FIFO)->kf_meta, (FIFO)->kf_buf, (PTR), (SIZE))

static inline size_t
_kfifo_out_peek(struct kfifo_meta *meta, const void *buf, void *ptr,
    size_t size)
{
	size_t n;

	mutex_spin_enter(&meta->kfm_lock);
	n = MIN(size, meta->kfm_len);
	_kfifo_copy_out(meta, buf, meta->kfm_head, ptr, n);
	mutex_spin_exit(&meta->kfm_lock);

	return n;
}

#define	kfifo_out(FIFO, PTR, SIZE)					      \
	_kfifo_out(&(FIFO)->kf_meta, (FIFO)->kf_buf, (PTR), (SIZE))
#define	kfifo_out_spinlocked(FIFO, PTR, SIZE, LOCK)			      \
	((void)(LOCK), kfifo_out(FIFO, PTR, SIZE))

static inline size_t
_kfifo_out(struct kfifo_meta *meta, const void *buf, void *ptr, size_t size)
{
	size_t n;

	mutex_spin_enter(&meta->kfm_lock);
	n = MIN(size, meta->kfm_len);
	_kfifo_copy_out(meta, buf, meta->kfm_head, ptr, n);
	meta->kfm_head = (meta->kfm_head + n) % meta->kfm_nbytes;
	meta->kfm_len -= n;
	mutex_spin_exit(&meta->kfm_lock);

	return n;
}

/*
 * For a FIFO with one reader: look at what is next in place, up to the
 * ring's end, then skip it.
 */
#define	kfifo_out_linear_ptr(FIFO, PTRP, SIZE)				      \
	_kfifo_out_linear_ptr(&(FIFO)->kf_meta, (FIFO)->kf_buf,		      \
	    (void *)(PTRP), (SIZE))
#define	kfifo_skip_count(FIFO, SIZE)					      \
	_kfifo_skip_count(&(FIFO)->kf_meta, (SIZE))

static inline size_t
_kfifo_out_linear_ptr(struct kfifo_meta *meta, void *buf, void *ptrp,
    size_t size)
{
	void *ptr;
	size_t n;

	mutex_spin_enter(&meta->kfm_lock);
	n = MIN(size, MIN(meta->kfm_len, meta->kfm_nbytes - meta->kfm_head));
	ptr = (char *)buf + meta->kfm_head;
	mutex_spin_exit(&meta->kfm_lock);
	memcpy(ptrp, &ptr, sizeof(ptr));

	return n;
}

static inline void
_kfifo_skip_count(struct kfifo_meta *meta, size_t size)
{
	size_t n;

	mutex_spin_enter(&meta->kfm_lock);
	n = MIN(size, meta->kfm_len);
	meta->kfm_head = (meta->kfm_head + n) % meta->kfm_nbytes;
	meta->kfm_len -= n;
	mutex_spin_exit(&meta->kfm_lock);
}

#define	kfifo_in(FIFO, PTR, SIZE)					      \
	_kfifo_in(&(FIFO)->kf_meta, (FIFO)->kf_buf, (PTR), (SIZE))
#define	kfifo_in_spinlocked(FIFO, PTR, SIZE, LOCK)			      \
	((void)(LOCK), kfifo_in(FIFO, PTR, SIZE))

static inline size_t
_kfifo_in(struct kfifo_meta *meta, void *buf, const void *ptr, size_t size)
{
	size_t n, first;

	mutex_spin_enter(&meta->kfm_lock);
	n = MIN(size, meta->kfm_nbytes - meta->kfm_len);
	first = MIN(n, meta->kfm_nbytes - meta->kfm_tail);
	memcpy((char *)buf + meta->kfm_tail, ptr, first);
	memcpy(buf, (const char *)ptr + first, n - first);
	meta->kfm_tail = (meta->kfm_tail + n) % meta->kfm_nbytes;
	meta->kfm_len += n;
	mutex_spin_exit(&meta->kfm_lock);

	return n;
}

#endif	/* _LINUX_KFIFO_H_ */
