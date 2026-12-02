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

#ifndef _LINUX_IOMMU_H_
#define _LINUX_IOMMU_H_

#include <linux/errno.h>
#include <linux/gfp.h>
#include <linux/types.h>

/*
 * IOMMUs: NetBSD's DMA is not translated by an IOMMU here, so a device
 * has no IOMMU domain -- which drivers take as identity mapping, DMA
 * addresses being physical addresses.
 */
struct device;

#define	IOMMU_DOMAIN_BLOCKED	0
#define	IOMMU_DOMAIN_IDENTITY	1
#define	IOMMU_DOMAIN_UNMANAGED	2
#define	IOMMU_DOMAIN_DMA	3

struct iommu_domain {
	unsigned	type;
};

static inline struct iommu_domain *
iommu_get_domain_for_dev(struct device *dev)
{
	(void)dev;
	return NULL;
}

/*
 * No IOMMU API yet (roadmap: K2): no domain is ever handed out, so
 * these are reached only through one, never; they fail cleanly.
 */
#define	IOMMU_READ	__BIT(0)
#define	IOMMU_WRITE	__BIT(1)

static inline int
iommu_map(struct iommu_domain *domain, unsigned long iova, phys_addr_t pa,
    size_t size, int prot, gfp_t gfp)
{
	(void)domain; (void)iova; (void)pa; (void)size; (void)prot; (void)gfp;
	return -ENODEV;
}

static inline size_t
iommu_unmap(struct iommu_domain *domain, unsigned long iova, size_t size)
{
	(void)domain; (void)iova; (void)size;
	return 0;
}

/* Tegra's SMMU stream ids: none.  */
static inline bool
tegra_dev_iommu_get_stream_id(struct device *dev, uint32_t *sid)
{
	(void)dev; (void)sid;
	return false;
}

#endif	/* _LINUX_IOMMU_H_ */
