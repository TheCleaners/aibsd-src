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

#ifndef _INCLUDE_LINUX_RELAY_H_
#define _INCLUDE_LINUX_RELAY_H_

/*
 * Relay channels: buffers a driver fills and user space reads through
 * debugfs files (i915's GuC log stream).  There is no debugfs here
 * (<linux/debugfs.h>), so no channel can be opened: relay_open fails,
 * and the driver reports that the stream is not available.  The other
 * calls take an open channel and are never reached.
 */

#include <linux/fs.h>
#include <linux/types.h>

struct dentry;
struct rchan;

struct rchan_buf {
	void		*start;
	struct rchan	*chan;
	size_t		offset;
	size_t		subbufs_produced;
	size_t		subbufs_consumed;
};

struct rchan_callbacks {
	int		(*subbuf_start)(struct rchan_buf *, void *, void *);
	struct dentry	*(*create_buf_file)(const char *, struct dentry *,
			    umode_t, struct rchan_buf *, int *);
	int		(*remove_buf_file)(struct dentry *);
};

struct rchan {
	size_t		subbuf_size;
	size_t		n_subbufs;
	size_t		alloc_size;
	const struct rchan_callbacks *cb;
	void		*private_data;
	struct rchan_buf *buf;
};

/* The read side of a channel's file: none can be created.  */
static const struct file_operations relay_file_operations __unused = {
	.owner = NULL,
};

static inline struct rchan *
relay_open(const char *base_filename, struct dentry *parent,
    size_t subbuf_size, size_t n_subbufs, const struct rchan_callbacks *cb,
    void *private_data)
{
	(void)base_filename; (void)parent; (void)subbuf_size;
	(void)n_subbufs; (void)cb; (void)private_data;
	return NULL;
}

static inline void
relay_close(struct rchan *chan)
{
	KASSERT(chan == NULL);
}

static inline void
relay_flush(struct rchan *chan)
{
	KASSERT(chan == NULL);
}

static inline void *
relay_reserve(struct rchan *chan, size_t length)
{
	(void)length;
	KASSERT(chan == NULL);
	return NULL;
}

static inline bool
relay_buf_full(struct rchan_buf *buf)
{
	return buf->subbufs_produced - buf->subbufs_consumed >=
	    buf->chan->n_subbufs;
}

#endif	/* _INCLUDE_LINUX_RELAY_H_ */
