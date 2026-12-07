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

#ifndef _LINUX_DMAENGINE_H_
#define _LINUX_DMAENGINE_H_

/*
 * Linux's DMA engine API (generic DMA controllers drivers request
 * channels from).  No controller is provided: requests fail with
 * -ENODEV, and drivers take their non-DMA paths.
 */

#include <sys/errno.h>

#include <linux/err.h>
#include <linux/types.h>

enum dma_transaction_type {
	DMA_MEMCPY,
	DMA_SLAVE,
	DMA_CYCLIC,
	DMA_TX_TYPE_END,
};

typedef struct { unsigned long bits; } dma_cap_mask_t;

struct dma_chan;

enum dma_slave_buswidth {
	DMA_SLAVE_BUSWIDTH_UNDEFINED = 0,
	DMA_SLAVE_BUSWIDTH_1_BYTE = 1,
	DMA_SLAVE_BUSWIDTH_2_BYTES = 2,
	DMA_SLAVE_BUSWIDTH_4_BYTES = 4,
	DMA_SLAVE_BUSWIDTH_8_BYTES = 8,
};

enum dma_transfer_direction {
	DMA_MEM_TO_MEM,
	DMA_MEM_TO_DEV,
	DMA_DEV_TO_MEM,
	DMA_DEV_TO_DEV,
};

struct dma_slave_config {
	enum dma_transfer_direction direction;
	phys_addr_t		src_addr;
	phys_addr_t		dst_addr;
	enum dma_slave_buswidth	src_addr_width;
	enum dma_slave_buswidth	dst_addr_width;
	u32			src_maxburst;
	u32			dst_maxburst;
};

static inline void
dma_cap_zero(dma_cap_mask_t *mask)
{
	mask->bits = 0;
}

#define	dma_cap_zero(mask)	dma_cap_zero(&(mask))

static inline void
__dma_cap_set(enum dma_transaction_type type, dma_cap_mask_t *mask)
{
	mask->bits |= 1UL << type;
}

#define	dma_cap_set(type, mask)	__dma_cap_set((type), &(mask))

static inline struct dma_chan *
__dma_request_chan_by_mask(const dma_cap_mask_t *mask)
{
	return ERR_PTR(-ENODEV);
}

#define	dma_request_chan_by_mask(mask)	__dma_request_chan_by_mask(mask)

static inline void
dma_release_channel(struct dma_chan *chan)
{
}

#endif	/* _LINUX_DMAENGINE_H_ */
