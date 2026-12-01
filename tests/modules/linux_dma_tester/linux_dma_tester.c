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

/*
 * Kernel side of t_linux_dma: the Linux DMA API and scatterlists of the
 * DRM compat layer (drmkms_linux: linux_dma.c, <linux/scatterlist.h>)
 * on real bus_dma(9) tags -- the PCI bus's, on x86.  Rump has neither
 * bus_dma nor physical addresses, so this runs in a real kernel.
 * kern.linux_dma_test.run = N runs case N; .result says "ok" or what
 * went wrong.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <linux/device_netbsd.h>

#include <sys/param.h>
#include <sys/types.h>
#include <sys/bus.h>
#include <sys/kmem.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <uvm/uvm.h>

#include <dev/mm.h>
#include <dev/pci/pcivar.h>

#include <linux/device.h>
#include <linux/dma-mapping.h>
#include <linux/mm_types.h>
#include <linux/scatterlist.h>

static char result[256];

#define	FAIL(...)	do {						      \
	snprintf(result, sizeof(result), "line %d: ", __LINE__);	      \
	snprintf(result + strlen(result), sizeof(result) - strlen(result),    \
	    __VA_ARGS__);						      \
	goto out;							      \
} while (0)
#define	CHECK(cond)	do {						      \
	if (!(cond))							      \
		FAIL("%s", #cond);					      \
} while (0)

static struct device dev;
static u64 dev_mask;

static int
dev_setup(void)
{

	memset(&dev, 0, sizeof(dev));
	dev_mask = DMA_BIT_MASK(32);
	dev.dma_mask = &dev_mask;
	dev.coherent_dma_mask = DMA_BIT_MASK(32);
	return linux_dma_init(&dev, &pci_bus_dma_tag, &pci_bus_dma64_tag);
}

static struct page *
to_page(struct vm_page *pg)
{

	return container_of(pg, struct page, p_vmp);
}

/* A page below or above 4GB, or NULL if there is no RAM there.  */
static struct vm_page *
alloc_page_in(paddr_t low, paddr_t high, struct pglist *pl)
{

	TAILQ_INIT(pl);
	if (uvm_pglistalloc(PAGE_SIZE, low, high, PAGE_SIZE, 0, pl, 1, 1))
		return NULL;
	return TAILQ_FIRST(pl);
}

/* 1. Masks and tags.  */
static void
test_masks(void)
{

	CHECK(dev_setup() == 0);
	CHECK(dma_get_mask(&dev) == DMA_BIT_MASK(32));
	CHECK(dma_set_mask_and_coherent(&dev, DMA_BIT_MASK(64)) == 0);
	CHECK(dma_get_mask(&dev) == DMA_BIT_MASK(64));
	CHECK(dev.coherent_dma_mask == DMA_BIT_MASK(64));
	CHECK(!dma_addressing_limited(&dev));
	CHECK(dma_set_mask(&dev, DMA_BIT_MASK(40)) == 0);	/* subregion */
	CHECK(dma_set_mask(&dev, DMA_BIT_MASK(32)) == 0);
	if (ptoa(uvm_physseg_get_highest_frame()) > DMA_BIT_MASK(32))
		CHECK(dma_addressing_limited(&dev));
	CHECK(dma_set_mask(&dev, DMA_BIT_MASK(16)) == -EIO);
	CHECK(dma_get_max_seg_size(&dev) == 65536);
	CHECK(dma_set_max_seg_size(&dev, UINT_MAX) == 0);
	CHECK(dma_get_max_seg_size(&dev) == UINT_MAX);
	strlcpy(result, "ok", sizeof(result));
out:	linux_dma_fini(&dev);
}

/* 2. Single mappings: within the mask 1:1; beyond, no bounce: error.  */
static void
test_single(void)
{
	struct pglist lo, hi;
	struct vm_page *plo = NULL, *phi = NULL;
	dma_addr_t a;

	CHECK(dev_setup() == 0);
	plo = alloc_page_in(0, DMA_BIT_MASK(32), &lo);
	if (plo == NULL)
		FAIL("no page below 4GB");
	phi = alloc_page_in((paddr_t)DMA_BIT_MASK(32) + 1, ~(paddr_t)0, &hi);

	a = dma_map_page(&dev, to_page(plo), 16, 100, DMA_TO_DEVICE);
	CHECK(!dma_mapping_error(&dev, a));
	CHECK(a == VM_PAGE_TO_PHYS(plo) + 16);
	dma_sync_single_for_cpu(&dev, a, 100, DMA_TO_DEVICE);
	dma_sync_single_for_device(&dev, a, 100, DMA_TO_DEVICE);
	dma_unmap_page(&dev, a, 100, DMA_TO_DEVICE);

	if (phi != NULL) {
		/* 32-bit mask, page above 4GB: refused, not silently bad.  */
		a = dma_map_page(&dev, to_page(phi), 0, PAGE_SIZE,
		    DMA_BIDIRECTIONAL);
		CHECK(dma_mapping_error(&dev, a));
		/* With a 64-bit mask it maps 1:1.  */
		CHECK(dma_set_mask(&dev, DMA_BIT_MASK(64)) == 0);
		a = dma_map_page(&dev, to_page(phi), 0, PAGE_SIZE,
		    DMA_BIDIRECTIONAL);
		CHECK(!dma_mapping_error(&dev, a));
		CHECK(a == VM_PAGE_TO_PHYS(phi));
		dma_unmap_page(&dev, a, PAGE_SIZE, DMA_BIDIRECTIONAL);
	}

	/* Device memory, for peer-to-peer.  */
	CHECK(dma_set_mask(&dev, DMA_BIT_MASK(64)) == 0);
	a = dma_map_resource(&dev, 0xe0000000, PAGE_SIZE, DMA_BIDIRECTIONAL, 0);
	CHECK(a == 0xe0000000);
	dma_unmap_resource(&dev, a, PAGE_SIZE, DMA_BIDIRECTIONAL, 0);
	/* Without RAM above 4GB the beyond-the-mask part is not run.  */
	strlcpy(result, "ok", sizeof(result));
out:	if (plo != NULL)
		uvm_pglistfree(&lo);
	if (phi != NULL)
		uvm_pglistfree(&hi);
	linux_dma_fini(&dev);
}

/*
 * 3. Tables from pages: contiguous runs merge (up to the segment size),
 * long tables chain, the page iterator gives the pages back.
 */
#define	NRUN	64		/* contiguous pages */
#define	NSINGLE	200		/* separate pages */
#define	NPAGES	(NRUN + NSINGLE)

static struct page *pages[NPAGES];
static struct pglist run;

static int
alloc_pages_for_table(void)
{
	struct vm_page *pg;
	int i = 0;

	TAILQ_INIT(&run);
	if (uvm_pglistalloc(ptoa(NRUN), 0, ~(paddr_t)0, PAGE_SIZE, 0, &run,
		1, 1))
		return ENOMEM;
	TAILQ_FOREACH(pg, &run, pageq.queue)
		pages[i++] = to_page(pg);
	for (; i < NPAGES; i++) {
		/* Every other page, so that they cannot merge.  */
		pg = uvm_pagealloc(NULL, 0, NULL, 0);
		if (pg == NULL)
			return ENOMEM;
		pages[i] = to_page(pg);
	}
	return 0;
}

static void
free_pages_for_table(void)
{
	int i;

	for (i = NRUN; i < NPAGES; i++)
		if (pages[i] != NULL)
			uvm_pagefree(&pages[i]->p_vmp);
	uvm_pglistfree(&run);
	memset(pages, 0, sizeof(pages));
}

static int
count_runs(int from, int to, size_t maxseg)
{
	int i, n = 0;
	size_t len = 0;

	for (i = from; i < to; i++) {
		if (i > from && len + PAGE_SIZE <= maxseg &&
		    page_to_phys(pages[i]) == page_to_phys(pages[i - 1]) +
		    PAGE_SIZE) {
			len += PAGE_SIZE;
			continue;
		}
		n++;
		len = PAGE_SIZE;
	}
	return n;
}

static void
test_table(void)
{
	struct sg_table sgt;
	struct sg_page_iter it;
	bool have = false;
	int i, expect;

	if (alloc_pages_for_table())
		FAIL("no pages");
	expect = count_runs(0, NPAGES, 65536);
	CHECK(sg_alloc_table_from_pages_segment(&sgt, pages, NPAGES, 0,
	    ptoa(NPAGES), 65536, GFP_KERNEL) == 0);
	have = true;
	CHECK((int)sgt.orig_nents == expect);
	CHECK(expect > (int)SG_MAX_SINGLE_ALLOC || sgt.orig_nents == sgt.nents);
	CHECK(sg_nents(sgt.sgl) == (int)sgt.orig_nents);

	i = 0;
	for_each_sgtable_page(&sgt, &it, 0) {
		CHECK(i < NPAGES);
		CHECK(sg_page_iter_page(&it) == pages[i]);
		i++;
	}
	CHECK(i == NPAGES);

	/* The contiguous run is in 64K segments.  */
	CHECK(sgt.sgl->length <= 65536);
	strlcpy(result, "ok", sizeof(result));
out:	if (have)
		sg_free_table(&sgt);
	free_pages_for_table();
}

/* 4. Mapping a table: DMA segments cover it, addresses 1:1.  */
static void
test_map_table(void)
{
	struct sg_table sgt;
	struct scatterlist *sg;
	bool have = false, mapped = false;
	size_t total = 0;
	int i;

	CHECK(dev_setup() == 0);
	CHECK(dma_set_mask_and_coherent(&dev, DMA_BIT_MASK(64)) == 0);
	CHECK(dma_set_max_seg_size(&dev, UINT_MAX) == 0);
	if (alloc_pages_for_table())
		FAIL("no pages");
	CHECK(sg_alloc_table_from_pages_segment(&sgt, pages, NPAGES, 0,
	    ptoa(NPAGES), 65536, GFP_KERNEL) == 0);
	have = true;
	CHECK(dma_map_sgtable(&dev, &sgt, DMA_BIDIRECTIONAL, 0) == 0);
	mapped = true;
	CHECK(sgt.nents >= 1 && sgt.nents <= sgt.orig_nents);
	for_each_sgtable_dma_sg(&sgt, sg, i) {
		CHECK(sg_dma_len(sg) > 0);
		total += sg_dma_len(sg);
	}
	CHECK(total == ptoa(NPAGES));
	/* x86: the first DMA address is the first page's.  */
	CHECK(sg_dma_address(sgt.sgl) == page_to_phys(pages[0]));
	dma_sync_sgtable_for_cpu(&dev, &sgt, DMA_BIDIRECTIONAL);
	dma_sync_sgtable_for_device(&dev, &sgt, DMA_BIDIRECTIONAL);
	strlcpy(result, "ok", sizeof(result));
out:	if (mapped)
		dma_unmap_sgtable(&dev, &sgt, DMA_BIDIRECTIONAL, 0);
	if (have)
		sg_free_table(&sgt);
	free_pages_for_table();
	linux_dma_fini(&dev);
}

/* 5. Coherent and write-combining allocations.  */
static void
test_coherent(void)
{
	dma_addr_t a = 0, w = 0;
	char *p = NULL, *q = NULL;
	paddr_t pa;
	size_t i;

	CHECK(dev_setup() == 0);
	p = dma_alloc_coherent(&dev, 3 * PAGE_SIZE + 1, &a, GFP_KERNEL);
	CHECK(p != NULL);
	for (i = 0; i < 4 * PAGE_SIZE; i++)
		if (p[i] != 0)
		{
			vaddr_t dva = 0;
			paddr_t ppa = 0;

			(void)pmap_extract(pmap_kernel(), (vaddr_t)p, &ppa);
			(void)mm_md_direct_mapped_phys(a, &dva);
			FAIL("p[%zu] = %#x (p %p -> pa %#jx, dma %#jx, "
			    "direct %#x)", i, (unsigned char)p[i], p,
			    (uintmax_t)ppa, (uintmax_t)a,
			    dva ? ((unsigned char *)dva)[i] : 0xfff);
		}
	CHECK(pmap_extract(pmap_kernel(), (vaddr_t)p, &pa) && pa == a);
	CHECK(a + 4 * PAGE_SIZE - 1 <= DMA_BIT_MASK(32));	/* mask */
	memset(p, 0x5a, 4 * PAGE_SIZE);

	q = dma_alloc_wc(&dev, PAGE_SIZE, &w, GFP_KERNEL);
	CHECK(q != NULL);
#ifdef __HAVE_PMAP_CACHEATTR
	CHECK(pmap_page_cacheattr(PHYS_TO_VM_PAGE(w)) == PMAP_WRITE_COMBINE);
#endif
	q[0] = 1;
	dma_free_wc(&dev, PAGE_SIZE, q, w);
#ifdef __HAVE_PMAP_CACHEATTR
	CHECK(pmap_page_cacheattr(PHYS_TO_VM_PAGE(w)) == PMAP_WRITE_BACK);
#endif
	q = NULL;
	strlcpy(result, "ok", sizeof(result));
out:	if (p != NULL)
		dma_free_coherent(&dev, 3 * PAGE_SIZE + 1, p, a);
	if (q != NULL)
		dma_free_wc(&dev, PAGE_SIZE, q, w);
	linux_dma_fini(&dev);
}

static int
run_test(int n)
{

	strlcpy(result, "not run", sizeof(result));
	switch (n) {
	case 1:	test_masks();		break;
	case 2:	test_single();		break;
	case 3:	test_table();		break;
	case 4:	test_map_table();	break;
	case 5:	test_coherent();	break;
	default: return EINVAL;
	}
	return 0;
}

static kmutex_t run_lock;

static int
sysctl_run(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int n = 0, error;

	node.sysctl_data = &n;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	mutex_enter(&run_lock);
	error = run_test(n);
	mutex_exit(&run_lock);
	return error;
}

static struct sysctllog *clog;

MODULE(MODULE_CLASS_MISC, linux_dma_tester, "drmkms_linux");

static int
linux_dma_tester_modcmd(modcmd_t cmd, void *arg __unused)
{
	const struct sysctlnode *rnode;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
		strlcpy(result, "not run", sizeof(result));
		error = sysctl_createv(&clog, 0, NULL, &rnode,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "linux_dma_test",
		    SYSCTL_DESCR("Linux DMA API tests"),
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
			    CTLTYPE_INT, "run", SYSCTL_DESCR("Run test N"),
			    sysctl_run, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT, CTLTYPE_STRING, "result",
			    SYSCTL_DESCR("Outcome"),
			    NULL, 0, result, sizeof(result), CTL_CREATE,
			    CTL_EOL);
		if (error) {
			sysctl_teardown(&clog);
			mutex_destroy(&run_lock);
		}
		return error;
	case MODULE_CMD_FINI:
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
