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
 * Memory in the DRM compat layer -- the Linux DMA API and scatterlists
 * on real bus_dma(9) tags, pages, vmap, ioremap -- tested in the kernel
 * by the linux_mm_tester module (which needs drmkms_linux).
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/module.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <string.h>

#include <atf-c.h>

#define	MODULE_PATH	"/usr/tests/modules/linux_mm_tester/linux_mm_tester.kmod"
#define	MODULE_NAME	"linux_mm_tester"

static void
run(int n)
{
	modctl_load_t params = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	char result[256];
	size_t len = sizeof(result);

	if (modctl(MODCTL_LOAD, &params) != 0 && errno != EEXIST)
		atf_tc_skip("loading '%s' module failed: %s", MODULE_NAME,
		    strerror(errno));
	ATF_REQUIRE_EQ_MSG(sysctlbyname("kern.linux_mm_test.run", NULL,
		NULL, &n, sizeof(n)), 0, "run: %s", strerror(errno));
	ATF_REQUIRE_EQ(sysctlbyname("kern.linux_mm_test.result", result,
		&len, NULL, 0), 0);
	if (strncmp(result, "skip: ", 6) == 0)
		atf_tc_skip("%s", result + 6);
	ATF_CHECK_STREQ_MSG(result, "ok", "%s", result);
}

#define	TC(name, n, descr)						      \
	ATF_TC(name);							      \
	ATF_TC_HEAD(name, tc)						      \
	{								      \
		atf_tc_set_md_var(tc, "descr", descr);			      \
		atf_tc_set_md_var(tc, "require.user", "root");		      \
	}								      \
	ATF_TC_BODY(name, tc)						      \
	{								      \
		run(n);							      \
	}

TC(masks, 1, "DMA masks: 32/64-bit tags, subregions, refusal of tiny "
    "masks, addressing_limited, segment size")
TC(single, 2, "dma_map_page within the mask maps 1:1; beyond a 32-bit "
    "mask it fails cleanly (no bounce); dma_map_resource")
TC(table, 3, "scatterlist tables from pages: contiguous runs merge up to "
    "the segment size, long tables chain, the page iterator returns them")
TC(map_table, 4, "dma_map_sgtable: segments cover the table, 1:1 "
    "addresses, sync, unmap")
TC(coherent, 5, "dma_alloc_coherent zeroed, in the mask, mapped; "
    "dma_alloc_wc pages write-combining, back to write-back when freed")
TC(pages, 6, "alloc_pages: zeroed, contiguous, naturally aligned, "
    "below 4GB with GFP_DMA32; get_zeroed_page; too large an order fails")
TC(page_fields, 7, "struct page's lru/private/mapping overlay vm_page "
    "fields; pages freed after use come back clean")
TC(vmap, 8, "vmap maps pages contiguously; a write-combining page is "
    "mapped write-combining whatever the protection says")
TC(ioremap, 9, "ioremap/ioremap_wc map device memory uncached/"
    "write-combining, refuse RAM; memremap(WB) of RAM is the direct map")
TC(shmem, 10, "shmem files: data kept across references, references "
    "nest, truncation frees whole pages and zeroes partial ones")
TC(shmem_swap, 11, "shmem pages go to swap under memory pressure and "
    "come back intact; reading a page frees its own swap copy and no "
    "other; truncation frees the swap of paged-out pages (needs swap; "
    "holds most free memory for a while)")
TC(shmem_dma32, 12, "a read with __GFP_DMA32 moves a page above 4GB "
    "below it, contents intact")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, masks);
	ATF_TP_ADD_TC(tp, single);
	ATF_TP_ADD_TC(tp, table);
	ATF_TP_ADD_TC(tp, map_table);
	ATF_TP_ADD_TC(tp, coherent);
	ATF_TP_ADD_TC(tp, pages);
	ATF_TP_ADD_TC(tp, page_fields);
	ATF_TP_ADD_TC(tp, vmap);
	ATF_TP_ADD_TC(tp, ioremap);
	ATF_TP_ADD_TC(tp, shmem);
	ATF_TP_ADD_TC(tp, shmem_swap);
	ATF_TP_ADD_TC(tp, shmem_dma32);
	return atf_no_error();
}
