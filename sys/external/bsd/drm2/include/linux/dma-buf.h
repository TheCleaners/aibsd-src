/*	$NetBSD: dma-buf.h,v 1.12 2021/12/19 12:01:40 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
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

#ifndef	_LINUX_DMA_BUF_H_
#define	_LINUX_DMA_BUF_H_

/*
 * dma-bufs: buffers shared between drivers and processes.  BSD
 * implementation of the Linux API (Linux's dma-buf.c is GPL), written
 * from its documentation and DRM's use of it.  A dma-buf owns a Linux
 * file (see <linux/fs.h>): its references are the file's, and the
 * exporter's release runs when the last goes.  See linux_dma_buf.c.
 */

#include <linux/file_netbsd.h>
#include <linux/device_netbsd.h>

#include <sys/types.h>
#include <sys/mutex.h>

#include <linux/dma-mapping.h>
#include <linux/dma-resv.h>
#include <linux/err.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/iosys-map.h>
#include <linux/list.h>
#include <linux/scatterlist.h>

struct device;
struct dma_buf;
struct dma_buf_attachment;
struct module;
struct vm_area_struct;

struct dma_buf_ops {
	int	(*attach)(struct dma_buf *, struct dma_buf_attachment *);
	void	(*detach)(struct dma_buf *, struct dma_buf_attachment *);
	int	(*pin)(struct dma_buf_attachment *);
	void	(*unpin)(struct dma_buf_attachment *);
	struct sg_table *
		(*map_dma_buf)(struct dma_buf_attachment *,
		    enum dma_data_direction);
	void	(*unmap_dma_buf)(struct dma_buf_attachment *,
		    struct sg_table *, enum dma_data_direction);
	void	(*release)(struct dma_buf *);
	int	(*begin_cpu_access)(struct dma_buf *, enum dma_data_direction);
	int	(*end_cpu_access)(struct dma_buf *, enum dma_data_direction);
	int	(*mmap)(struct dma_buf *, struct vm_area_struct *);
	int	(*vmap)(struct dma_buf *, struct iosys_map *);
	void	(*vunmap)(struct dma_buf *, struct iosys_map *);
};

struct dma_buf {
	size_t				size;
	struct file			*file;
	struct list_head		attachments;
	const struct dma_buf_ops	*ops;
	unsigned			vmapping_counter;
	struct iosys_map		vmap_ptr;
	const char			*exp_name;
	const char			*name;
	struct module			*owner;
	void				*priv;
	struct dma_resv			*resv;

	/* NetBSD */
	kmutex_t			db_lock;	/* attachments, vmap */
	struct dma_resv_poll		db_resv_poll;
	struct dma_resv			db_resv_int[];	/* if no resv given */
};

struct dma_buf_attach_ops {
	bool	allow_peer2peer;
	/* The exporter moved the buffer: drop mappings (resv held).  */
	void	(*invalidate_mappings)(struct dma_buf_attachment *);
};

struct dma_buf_attachment {
	struct dma_buf			*dmabuf;
	struct device			*dev;
	struct list_head		node;
	bool				peer2peer;
	const struct dma_buf_attach_ops	*importer_ops;
	void				*importer_priv;
	void				*priv;
};

struct dma_buf_export_info {
	const char			*exp_name;
	struct module			*owner;
	const struct dma_buf_ops	*ops;
	size_t				size;
	int				flags;
	struct dma_resv			*resv;
	void				*priv;
};

#define	DEFINE_DMA_BUF_EXPORT_INFO(name)				      \
	struct dma_buf_export_info name = {				      \
		.exp_name = "unknown",					      \
		.owner = THIS_MODULE,					      \
	}

#define	dma_buf_attach			linux_dma_buf_attach
#define	dma_buf_invalidate_mappings	linux_dma_buf_invalidate_mappings
#define	dma_buf_begin_cpu_access	linux_dma_buf_begin_cpu_access
#define	dma_buf_detach			linux_dma_buf_detach
#define	dma_buf_dynamic_attach		linux_dma_buf_dynamic_attach
#define	dma_buf_end_cpu_access		linux_dma_buf_end_cpu_access
#define	dma_buf_export			linux_dma_buf_export
#define	dma_buf_fd			linux_dma_buf_fd
#define	dma_buf_fd_install		linux_dma_buf_fd_install
#define	dma_buf_get			linux_dma_buf_get
#define	dma_buf_map_attachment		linux_dma_buf_map_attachment
#define	dma_buf_map_attachment_unlocked	linux_dma_buf_map_attachment_unlocked
#define	dma_buf_mmap			linux_dma_buf_mmap
#define	dma_buf_pin			linux_dma_buf_pin
#define	dma_buf_put			linux_dma_buf_put
#define	dma_buf_unmap_attachment	linux_dma_buf_unmap_attachment
#define	dma_buf_unmap_attachment_unlocked linux_dma_buf_unmap_attachment_unlocked
#define	dma_buf_unpin			linux_dma_buf_unpin
#define	dma_buf_vmap			linux_dma_buf_vmap
#define	dma_buf_vmap_unlocked		linux_dma_buf_vmap_unlocked
#define	dma_buf_vunmap			linux_dma_buf_vunmap
#define	dma_buf_vunmap_unlocked		linux_dma_buf_vunmap_unlocked
#define	get_dma_buf			linux_get_dma_buf
#define	is_dma_buf_file			linux_is_dma_buf_file

struct dma_buf *
	dma_buf_export(const struct dma_buf_export_info *);
int	dma_buf_fd(struct dma_buf *, int);
void	dma_buf_fd_install(struct dma_buf *, int);
struct dma_buf *
	dma_buf_get(int);
void	get_dma_buf(struct dma_buf *);
void	dma_buf_put(struct dma_buf *);
bool	is_dma_buf_file(struct file *);

void	dma_buf_invalidate_mappings(struct dma_buf *);
struct dma_buf_attachment *
	dma_buf_attach(struct dma_buf *, struct device *);
struct dma_buf_attachment *
	dma_buf_dynamic_attach(struct dma_buf *, struct device *,
	    const struct dma_buf_attach_ops *, void *);
void	dma_buf_detach(struct dma_buf *, struct dma_buf_attachment *);
int	dma_buf_pin(struct dma_buf_attachment *);
void	dma_buf_unpin(struct dma_buf_attachment *);
struct sg_table *
	dma_buf_map_attachment(struct dma_buf_attachment *,
	    enum dma_data_direction);
struct sg_table *
	dma_buf_map_attachment_unlocked(struct dma_buf_attachment *,
	    enum dma_data_direction);
void	dma_buf_unmap_attachment(struct dma_buf_attachment *,
	    struct sg_table *, enum dma_data_direction);
void	dma_buf_unmap_attachment_unlocked(struct dma_buf_attachment *,
	    struct sg_table *, enum dma_data_direction);

int	dma_buf_begin_cpu_access(struct dma_buf *, enum dma_data_direction);
int	dma_buf_end_cpu_access(struct dma_buf *, enum dma_data_direction);
int	dma_buf_mmap(struct dma_buf *, struct vm_area_struct *, unsigned long);
int	dma_buf_vmap(struct dma_buf *, struct iosys_map *);
void	dma_buf_vunmap(struct dma_buf *, struct iosys_map *);
int	dma_buf_vmap_unlocked(struct dma_buf *, struct iosys_map *);
void	dma_buf_vunmap_unlocked(struct dma_buf *, struct iosys_map *);

static inline bool
dma_buf_is_dynamic(struct dma_buf *dmabuf)
{

	return dmabuf->ops->pin != NULL;
}

static inline bool
dma_buf_attachment_is_dynamic(struct dma_buf_attachment *attach)
{

	return attach->importer_ops != NULL;
}

#endif	/* _LINUX_DMA_BUF_H_ */
