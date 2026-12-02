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

#ifndef _UAPI_LINUX_DMA_BUF_H_
#define _UAPI_LINUX_DMA_BUF_H_

/*
 * The dma-buf ioctls, for kernel and user space: the same names, layouts
 * and command numbers' parts as Linux's <linux/dma-buf.h>, encoded by
 * this system's _IOW/_IOWR.  Programs written for Linux build against
 * it unchanged.
 */

#include <sys/types.h>
#include <sys/ioccom.h>

/* DMA_BUF_IOCTL_SYNC: bracket CPU access to a mapping of the buffer.  */
struct dma_buf_sync {
	uint64_t	flags;
};

#define	DMA_BUF_SYNC_READ	(1 << 0)
#define	DMA_BUF_SYNC_WRITE	(2 << 0)
#define	DMA_BUF_SYNC_RW		(DMA_BUF_SYNC_READ | DMA_BUF_SYNC_WRITE)
#define	DMA_BUF_SYNC_START	(0 << 2)
#define	DMA_BUF_SYNC_END	(1 << 2)
#define	DMA_BUF_SYNC_VALID_FLAGS_MASK					      \
	(DMA_BUF_SYNC_RW | DMA_BUF_SYNC_END)

#define	DMA_BUF_NAME_LEN	32

/*
 * DMA_BUF_IOCTL_EXPORT_SYNC_FILE: a sync file for the buffer's current
 * fences -- with DMA_BUF_SYNC_READ its writers', with DMA_BUF_SYNC_WRITE
 * all of them.  DMA_BUF_IOCTL_IMPORT_SYNC_FILE: add a sync file's fence
 * to the buffer, as a writer's (DMA_BUF_SYNC_WRITE) or a reader's.
 */
struct dma_buf_export_sync_file {
	uint32_t	flags;
	int32_t		fd;
};

struct dma_buf_import_sync_file {
	uint32_t	flags;
	int32_t		fd;
};

#define	DMA_BUF_BASE		'b'
#define	DMA_BUF_IOCTL_SYNC	_IOW(DMA_BUF_BASE, 0, struct dma_buf_sync)

/*
 * DMA_BUF_SET_NAME: name the buffer.  The argument is the address of a
 * NUL-terminated string of at most DMA_BUF_NAME_LEN bytes, passed as
 * the ioctl's argument itself, as on Linux.  Linux numbers the command
 * as if it wrote a pointer (_IOW), but a NetBSD ioctl with a payload
 * copies that many bytes in from the address -- the string's first
 * bytes, not the address.  So here the command has no payload (_IO)
 * and the address reaches the driver unchanged.  Linux's 32- and
 * 64-bit spellings, _A and _B, name the same command.
 */
#define	DMA_BUF_SET_NAME	_IO(DMA_BUF_BASE, 1)
#define	DMA_BUF_SET_NAME_A	DMA_BUF_SET_NAME
#define	DMA_BUF_SET_NAME_B	DMA_BUF_SET_NAME

#define	DMA_BUF_IOCTL_EXPORT_SYNC_FILE					      \
	_IOWR(DMA_BUF_BASE, 2, struct dma_buf_export_sync_file)
#define	DMA_BUF_IOCTL_IMPORT_SYNC_FILE					      \
	_IOW(DMA_BUF_BASE, 3, struct dma_buf_import_sync_file)

#endif	/* _UAPI_LINUX_DMA_BUF_H_ */
