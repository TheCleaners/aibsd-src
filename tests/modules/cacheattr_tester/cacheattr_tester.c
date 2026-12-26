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
 * Kernel side of t_cacheattr: exercises the x86 per-page cache
 * attributes (pmap_cacheattr.c) and the RAM-only direct map.  Writing a
 * test number to kern.cacheattr_test.run runs that test; its outcome,
 * "ok" or what went wrong, is in kern.cacheattr_test.result.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/evcnt.h>
#include <sys/kcore.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <uvm/uvm.h>

#include <machine/pmap.h>
#include <machine/pmap_private.h>
#include <machine/pte.h>

#include <dev/mm.h>

#include "../h_tester_run.h"

extern volatile bool pmap_cacheattr_force_rendezvous;
extern phys_ram_seg_t mem_clusters[];
extern int mem_cluster_cnt;

static char result[256];

/*
 * The direct map's base, found at run time: modules are built without
 * the kernel's options, so PMAP_DIRECT_MAP is not available here (and
 * KASAN/KMSAN kernels have no direct map at all).
 */
static vaddr_t dmap_base;
#undef	PMAP_DIRECT_MAP
#define	PMAP_DIRECT_MAP(pa)	(dmap_base + (pa))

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

#define	CACHEBITS	((pt_entry_t)(PTE_PWT | PTE_PCD | PTE_PAT))

/* Cache bits of the direct-map mapping of pa, or -1 if not mapped.  */
static int64_t
dmap_bits(paddr_t pa)
{
	const vaddr_t va = PMAP_DIRECT_MAP(pa);
	const pd_entry_t pde = L2_BASE[pl2_i(va)];
	pt_entry_t pte;

	if ((pde & PTE_P) == 0)
		return -1;
	if (pde & PTE_PS)
		return pde & (PTE_PWT | PTE_PCD);
	/* Through the page table's direct-map alias, as pmap_cacheattr.c.  */
	pte = ((pt_entry_t *)PMAP_DIRECT_MAP(pde & PTE_FRAME))
	    [(va & (NBPD_L2 - 1)) >> L1_SHIFT];
	if ((pte & PTE_P) == 0)
		return -1;
	return pte & CACHEBITS;
}

static bool
dmap_is_split(paddr_t pa)
{

	return (L2_BASE[pl2_i(PMAP_DIRECT_MAP(pa))] & PTE_PS) == 0;
}

static uint64_t
ev_count(const char *name)
{
	struct evcnt *ev;

	TAILQ_FOREACH(ev, &allevents, ev_list) {
		if (strcmp(ev->ev_group, "pmap cacheattr") == 0 &&
		    strcmp(ev->ev_name, name) == 0)
			return ev->ev_count;
	}
	return (uint64_t)-1;
}

static void
fill(paddr_t pa, uint32_t seed)
{
	uint32_t *p = (uint32_t *)PMAP_DIRECT_MAP(pa);
	size_t i;

	for (i = 0; i < PAGE_SIZE / sizeof(*p); i++)
		p[i] = seed ^ (uint32_t)i;
}

static bool
check(paddr_t pa, uint32_t seed)
{
	const volatile uint32_t *p = (uint32_t *)PMAP_DIRECT_MAP(pa);
	size_t i;

	for (i = 0; i < PAGE_SIZE / sizeof(*p); i++)
		if (p[i] != (seed ^ (uint32_t)i))
			return false;
	return true;
}

/* A 2MB-aligned run of RAM, as a page list; NULL if none to be had.  */
static struct vm_page **
alloc_region(size_t npages, struct pglist *pl)
{
	struct vm_page **pgs, *pg;
	size_t i = 0;

	TAILQ_INIT(pl);
	if (uvm_pglistalloc(ptoa(npages), 0, ~(paddr_t)0, NBPD_L2, 0, pl,
		1, 1) != 0)
		return NULL;
	pgs = kmem_alloc(npages * sizeof(*pgs), KM_SLEEP);
	TAILQ_FOREACH(pg, pl, pageq.queue)
		pgs[i++] = pg;
	KASSERT(i == npages);
	return pgs;
}

static void
free_region(struct vm_page **pgs, size_t npages, struct pglist *pl)
{

	kmem_free(pgs, npages * sizeof(*pgs));
	uvm_pglistfree(pl);
}

/* 1. One page in a 2MB direct-map page: split, WC, neighbours WB.  */
static void
test_split(void)
{
	struct vm_page *pg;
	paddr_t pa, nb;

	pg = uvm_pagealloc(NULL, 0, NULL, UVM_PGA_ZERO);
	if (pg == NULL)
		FAIL("no page");
	pa = VM_PAGE_TO_PHYS(pg);
	nb = pa ^ PAGE_SIZE;		/* same 2MB page */
	fill(pa, 0x5a5a0001);

	CHECK(dmap_bits(pa) == 0);
	CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_COMBINE) == 0);
	CHECK(dmap_is_split(pa));
	CHECK(dmap_bits(pa) == (int64_t)pmap_pat_flags(PMAP_WRITE_COMBINE));
	CHECK(dmap_bits(nb) == 0 || dmap_bits(nb) == -1);
	CHECK(pmap_page_cacheattr(pg) == PMAP_WRITE_COMBINE);
	CHECK(check(pa, 0x5a5a0001));
	CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_BACK) == 0);
	CHECK(dmap_bits(pa) == 0);
	CHECK(pmap_page_cacheattr(pg) == PMAP_WRITE_BACK);
	CHECK(check(pa, 0x5a5a0001));
	strlcpy(result, "ok", sizeof(result));
out:	if (pg != NULL)
		uvm_pagefree(pg);
}

/* 2. UC and UC-, and a range across a 2MB boundary.  */
static void
test_modes(void)
{
	static const u_int modes[] = {
		PMAP_NOCACHE, PMAP_NOCACHE_OVR, PMAP_WRITE_COMBINE,
	};
	const size_t npages = 2 * (NBPD_L2 / PAGE_SIZE);
	struct pglist pl;
	struct vm_page **pgs, *two[2];
	size_t m;

	pgs = alloc_region(npages, &pl);
	if (pgs == NULL)
		FAIL("no 4MB region");
	two[0] = pgs[NBPD_L2 / PAGE_SIZE - 1];	/* last of the first 2MB */
	two[1] = pgs[NBPD_L2 / PAGE_SIZE];	/* first of the second */

	for (m = 0; m < __arraycount(modes); m++) {
		CHECK(pmap_page_set_cacheattr(two, 2, modes[m]) == 0);
		CHECK(dmap_bits(VM_PAGE_TO_PHYS(two[0])) ==
		    (int64_t)pmap_pat_flags(modes[m]));
		CHECK(dmap_bits(VM_PAGE_TO_PHYS(two[1])) ==
		    (int64_t)pmap_pat_flags(modes[m]));
		CHECK(pmap_page_cacheattr(two[1]) == modes[m]);
		CHECK(pmap_page_set_cacheattr(two, 2, PMAP_WRITE_BACK) == 0);
		CHECK(dmap_bits(VM_PAGE_TO_PHYS(two[0])) == 0);
		CHECK(dmap_bits(VM_PAGE_TO_PHYS(two[1])) == 0);
	}
	/* No cache flag, or an undefined one (other bits are ignored).  */
	CHECK(pmap_page_set_cacheattr(two, 2, 0) == EINVAL);
	CHECK(pmap_page_set_cacheattr(two, 2, 0x500) == EINVAL);
	CHECK(pmap_page_set_cacheattr(two, 2,
	    PMAP_WRITE_BACK | VM_PROT_READ | PMAP_CANFAIL) == 0);
	strlcpy(result, "ok", sizeof(result));
out:	if (pgs != NULL)
		free_region(pgs, npages, &pl);
}

/* 3. Data written through write-back is there after going uncached.  */
static void
test_coherence(void)
{
	struct vm_page *pg;
	paddr_t pa;
	int i;

	pg = uvm_pagealloc(NULL, 0, NULL, 0);
	if (pg == NULL)
		FAIL("no page");
	pa = VM_PAGE_TO_PHYS(pg);
	for (i = 0; i < 16; i++) {
		fill(pa, 0x1000 + i);		/* sits in the cache */
		CHECK(pmap_page_set_cacheattr(&pg, 1,
		    (i & 1) ? PMAP_WRITE_COMBINE : PMAP_NOCACHE) == 0);
		CHECK(check(pa, 0x1000 + i));	/* read from memory */
		CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_BACK) == 0);
		CHECK(check(pa, 0x1000 + i));
	}
	strlcpy(result, "ok", sizeof(result));
out:	if (pg != NULL)
		uvm_pagefree(pg);
}

/*
 * 4. Later mappings get the page's mode; conflicts and mapped pages are
 * refused; kernel virtual mappings change along.
 */
static void
test_mappings(void)
{
	struct vm_page *pg;
	vaddr_t kva = 0;
	paddr_t pa;

	pg = uvm_pagealloc(NULL, 0, NULL, UVM_PGA_ZERO);
	kva = uvm_km_alloc(kernel_map, PAGE_SIZE, 0,
	    UVM_KMF_VAONLY | UVM_KMF_WAITVA);
	if (pg == NULL)
		FAIL("no page");
	pa = VM_PAGE_TO_PHYS(pg);

	/* pmap_enter with write-back flags maps it write-combining.  */
	CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_COMBINE) == 0);
	/* (pmap_enter is a weak alias, which modules cannot link to.)  */
	CHECK(pmap_enter_ma(pmap_kernel(), kva, pa, pa,
	    VM_PROT_READ | VM_PROT_WRITE,
	    VM_PROT_READ | VM_PROT_WRITE | PMAP_WRITE_BACK | PMAP_CANFAIL, 0)
	    == 0);
	pmap_update(pmap_kernel());
	CHECK((*kvtopte(kva) & CACHEBITS) ==
	    pmap_pat_flags(PMAP_WRITE_COMBINE));

	/* Refused: another mode.  */
	CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_NOCACHE) == EBUSY);
	CHECK(pmap_page_cacheattr(pg) == PMAP_WRITE_COMBINE);

	/*
	 * A mapping pmap_enter made in the kernel's pmap, as
	 * bus_dmamem_map makes them, is changed with the page: by the
	 * page, and by its address.
	 */
	CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_BACK) == 0);
	CHECK((*kvtopte(kva) & CACHEBITS) == 0);
	CHECK(dmap_bits(pa) == 0);
	CHECK(pmap_kva_set_cacheattr(kva, PAGE_SIZE, PMAP_NOCACHE) == 0);
	CHECK((*kvtopte(kva) & CACHEBITS) == pmap_pat_flags(PMAP_NOCACHE));
	CHECK(dmap_bits(pa) == (int64_t)pmap_pat_flags(PMAP_NOCACHE));
	CHECK(pmap_page_cacheattr(pg) == PMAP_NOCACHE);
	CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_BACK) == 0);
	CHECK((*kvtopte(kva) & CACHEBITS) == 0);

	pmap_remove(pmap_kernel(), kva, kva + PAGE_SIZE);
	pmap_update(pmap_kernel());
	CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_BACK) == 0);

	/* A kenter'ed mapping is changed with the page.  */
	pmap_kenter_pa(kva, pa, VM_PROT_READ | VM_PROT_WRITE, 0);
	pmap_update(pmap_kernel());
	CHECK(pmap_kva_set_cacheattr(kva, PAGE_SIZE, PMAP_NOCACHE) == 0);
	CHECK((*kvtopte(kva) & CACHEBITS) == pmap_pat_flags(PMAP_NOCACHE));
	CHECK(dmap_bits(pa) == (int64_t)pmap_pat_flags(PMAP_NOCACHE));
	CHECK(pmap_page_cacheattr(pg) == PMAP_NOCACHE);
	CHECK(pmap_kva_set_cacheattr(kva, PAGE_SIZE, PMAP_WRITE_BACK) == 0);
	CHECK((*kvtopte(kva) & CACHEBITS) == 0);
	CHECK(dmap_bits(pa) == 0);
	pmap_kremove(kva, PAGE_SIZE);
	pmap_update(pmap_kernel());

	/* Through the direct map address as well.  */
	CHECK(pmap_kva_set_cacheattr(PMAP_DIRECT_MAP(pa), PAGE_SIZE,
	    PMAP_WRITE_COMBINE) == 0);
	CHECK(pmap_page_cacheattr(pg) == PMAP_WRITE_COMBINE);
	CHECK(pmap_kva_set_cacheattr(PMAP_DIRECT_MAP(pa), PAGE_SIZE,
	    PMAP_WRITE_BACK) == 0);
	strlcpy(result, "ok", sizeof(result));
out:	if (kva != 0)
		uvm_km_free(kernel_map, kva, PAGE_SIZE, UVM_KMF_VAONLY);
	if (pg != NULL) {
		(void)pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_BACK);
		uvm_pagefree(pg);
	}
}

/* 5. A page freed in another mode comes back write-back, counted.  */
static void
test_free(void)
{
	struct vm_page *pg;
	paddr_t pa;
	uint64_t before;

	pg = uvm_pagealloc(NULL, 0, NULL, 0);
	if (pg == NULL)
		FAIL("no page");
	pa = VM_PAGE_TO_PHYS(pg);

	/* Restored by the owner: the safety net is not used.  */
	before = ev_count("restored at free");
	CHECK(before != (uint64_t)-1);
	CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_COMBINE) == 0);
	CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_BACK) == 0);
	uvm_pagefree(pg);
	CHECK(ev_count("restored at free") == before);

	/* Freed write-combining: the hook restores it.  */
	pg = uvm_pagealloc(NULL, 0, NULL, 0);
	if (pg == NULL)
		FAIL("no page");
	pa = VM_PAGE_TO_PHYS(pg);
	CHECK(pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_COMBINE) == 0);
	uvm_pagefree(pg);
	pg = NULL;
	CHECK(ev_count("restored at free") == before + 1);
	CHECK(dmap_bits(pa) == 0);
	CHECK(pmap_page_cacheattr(PHYS_TO_VM_PAGE(pa)) == PMAP_WRITE_BACK);
	strlcpy(result, "ok", sizeof(result));
out:	if (pg != NULL)
		uvm_pagefree(pg);
}

/*
 * 6. Stress: on every CPU, threads flip the modes of their own pages of
 * one 2MB region and check data in others, all through the direct map.
 */
struct stress {
	struct vm_page	**pgs;
	size_t		npages;
	u_int		nthreads;
	u_int		iters;
	volatile u_int	failed;
	char		why[96];
};

static volatile u_int stress_ids;

static void
stress_thread(void *cookie)
{
	struct stress *st = cookie;
	const u_int me = atomic_inc_uint_nv(&stress_ids) - 1;
	u_int it;
	size_t j;

	for (j = me; j < st->npages; j += st->nthreads)
		fill(VM_PAGE_TO_PHYS(st->pgs[j]), me * 0x10000 + (u_int)j);
	for (it = 0; it < st->iters && st->failed == 0; it++) {
		for (j = me; j < st->npages; j += st->nthreads) {
			const paddr_t pa = VM_PAGE_TO_PHYS(st->pgs[j]);
			const uint32_t seed = me * 0x10000 + (u_int)j;

			if ((j / st->nthreads) % 2 == 0) {
				/* flipped pages */
				if (pmap_page_set_cacheattr(&st->pgs[j], 1,
					(it & 1) ? PMAP_NOCACHE :
					PMAP_WRITE_COMBINE) != 0 ||
				    !check(pa, seed) ||
				    pmap_page_set_cacheattr(&st->pgs[j], 1,
					PMAP_WRITE_BACK) != 0) {
					if (atomic_swap_uint(&st->failed, 1)
					    == 0)
						snprintf(st->why,
						    sizeof(st->why),
						    "flip page %zu it %u", j,
						    it);
				}
			} else {
				/* data pages, rewritten each time */
				if (!check(pa, seed + it)) {
					if (atomic_swap_uint(&st->failed, 1)
					    == 0)
						snprintf(st->why,
						    sizeof(st->why),
						    "data page %zu it %u", j,
						    it);
				}
				fill(pa, seed + it + 1);
			}
		}
	}
	kthread_exit(0);
}

static void
test_stress(bool rendezvous)
{
	const size_t npages = NBPD_L2 / PAGE_SIZE;
	struct pglist pl;
	struct stress st;
	struct lwp **l = NULL;
	u_int i, nthreads = MAX(ncpu, 4);

	memset(&st, 0, sizeof(st));
	st.pgs = alloc_region(npages, &pl);
	if (st.pgs == NULL)
		FAIL("no 2MB region");
	st.npages = npages;
	st.nthreads = nthreads;
	st.iters = 64;
	/* Data pages: the first check expects seed + 0.  */
	for (i = 0; i < npages; i++)
		fill(VM_PAGE_TO_PHYS(st.pgs[i]),
		    (i % nthreads) * 0x10000 + i);

	pmap_cacheattr_force_rendezvous = rendezvous;
	stress_ids = 0;
	l = kmem_zalloc(nthreads * sizeof(*l), KM_SLEEP);
	for (i = 0; i < nthreads; i++) {
		if (kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
			cpu_lookup(i % ncpu), stress_thread, &st, &l[i],
			"castress%u", i) != 0)
			FAIL("kthread_create");
	}
	for (i = 0; i < nthreads; i++) {
		kthread_join(l[i]);
		l[i] = NULL;
	}
	pmap_cacheattr_force_rendezvous = false;
	if (st.failed)
		FAIL("%s", st.why);
	for (i = 0; i < npages; i++)
		CHECK(pmap_page_cacheattr(st.pgs[i]) == PMAP_WRITE_BACK);
	if (rendezvous)
		CHECK(dmap_is_split(VM_PAGE_TO_PHYS(st.pgs[0])));
	strlcpy(result, "ok", sizeof(result));
out:	pmap_cacheattr_force_rendezvous = false;
	if (l != NULL) {
		for (i = 0; i < nthreads; i++)
			if (l[i] != NULL)
				kthread_join(l[i]);
		kmem_free(l, nthreads * sizeof(*l));
	}
	if (st.pgs != NULL)
		free_region(st.pgs, npages, &pl);
}

/* 7. The erratum-383 path splits a fresh 2MB page through a rendezvous. */
static void
test_rendezvous(void)
{
	enum { MAXSPLIT = 32 };
	const size_t npages = NBPD_L2 / PAGE_SIZE;
	struct pglist pl;
	struct vm_page **pgs = NULL;
	uint64_t before = ev_count("rendezvous");
	paddr_t pa;
	struct {
		struct vm_page **pgs;
		struct pglist pl;
	} *split;
	u_int nsplit = 0;

	split = kmem_zalloc(MAXSPLIT * sizeof(*split), KM_SLEEP);

	/*
	 * A region stays split once it was, and one that was just freed is
	 * likely to come again: keep those while looking for a new one.
	 */
	for (;;) {
		pgs = alloc_region(npages, &pl);
		if (pgs == NULL)
			FAIL("no 2MB region that is not split, %u are", nsplit);
		pa = VM_PAGE_TO_PHYS(pgs[7]);
		if (!dmap_is_split(pa))
			break;
		if (nsplit == MAXSPLIT)
			FAIL("%u regions in a row are split", nsplit + 1);
		split[nsplit].pgs = pgs;
		TAILQ_INIT(&split[nsplit].pl);
		TAILQ_CONCAT(&split[nsplit].pl, &pl, pageq.queue);
		nsplit++;
	}
	fill(pa, 0x383);
	pmap_cacheattr_force_rendezvous = true;
	CHECK(pmap_page_set_cacheattr(&pgs[7], 1, PMAP_WRITE_COMBINE) == 0);
	pmap_cacheattr_force_rendezvous = false;
	CHECK(ev_count("rendezvous") == before + 1);
	CHECK(dmap_is_split(pa));
	CHECK(dmap_bits(pa) == (int64_t)pmap_pat_flags(PMAP_WRITE_COMBINE));
	CHECK(check(pa, 0x383));
	CHECK(pmap_page_set_cacheattr(&pgs[7], 1, PMAP_WRITE_BACK) == 0);
	strlcpy(result, "ok", sizeof(result));
out:	pmap_cacheattr_force_rendezvous = false;
	if (pgs != NULL)
		free_region(pgs, npages, &pl);
	while (nsplit-- > 0)
		free_region(split[nsplit].pgs, npages, &split[nsplit].pl);
	kmem_free(split, MAXSPLIT * sizeof(*split));
}

/* 8. Only RAM is direct-mapped.  */
static void
test_holes(void)
{
	paddr_t last = 0, gap = 0, ram;
	vaddr_t va;
	bool found = false;
	int i, j;

	for (i = 0; i < mem_cluster_cnt; i++)
		last = MAX(last, mem_clusters[i].start + mem_clusters[i].size);
	ram = mem_clusters[0].start + mem_clusters[0].size - PAGE_SIZE;

	/* The first page below the end of RAM that is in no cluster.  */
	for (gap = 0; gap < last && !found; gap += PAGE_SIZE) {
		for (j = 0; j < mem_cluster_cnt; j++) {
			const phys_ram_seg_t *mc = &mem_clusters[j];

			if (mc->start <= gap && gap - mc->start < mc->size)
				break;
		}
		if (j == mem_cluster_cnt)
			found = true;
	}
	if (!found)
		FAIL("no hole below the end of RAM");
	gap -= PAGE_SIZE;

	CHECK(dmap_bits(ram) >= 0);
	CHECK(dmap_bits(gap) == -1);
	CHECK(!mm_md_direct_mapped_phys(gap, &va));
	CHECK(mm_md_direct_mapped_phys(ram, &va) &&
	    va == PMAP_DIRECT_MAP(ram));
	/* The PCI window below 4GB, when RAM goes beyond it.  */
	if (last > 0x100000000ULL) {
		CHECK(dmap_bits(0xfee00000) == -1);	/* local APIC */
		CHECK(!mm_md_direct_mapped_phys(0xfee00000, &va));
	}
	snprintf(result, sizeof(result), "ok");
out:	return;
}

static int
run_test(int n)
{

	struct vm_page *pg;
	vaddr_t va;

	strlcpy(result, "not run", sizeof(result));
	if ((pg = uvm_pagealloc(NULL, 0, NULL, 0)) == NULL)
		return ENOMEM;
	if (!mm_md_direct_mapped_phys(VM_PAGE_TO_PHYS(pg), &va)) {
		uvm_pagefree(pg);
		strlcpy(result, "skip: no direct map", sizeof(result));
		return 0;
	}
	dmap_base = va - VM_PAGE_TO_PHYS(pg);
	uvm_pagefree(pg);

	switch (n) {
	case 1:	test_split();		break;
	case 2:	test_modes();		break;
	case 3:	test_coherence();	break;
	case 4:	test_mappings();	break;
	case 5:	test_free();		break;
	case 6:	test_stress(false);	break;
	case 7:	test_rendezvous();	break;
	case 8:	test_stress(true);	break;
	case 9:	test_holes();		break;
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
	if (!tester_begin())
		return ENXIO;
	mutex_enter(&run_lock);
	error = run_test(n);
	mutex_exit(&run_lock);
	tester_end();
	return error;
}

static struct sysctllog *clog;

static int
cacheattr_tester_init(void)
{
	const struct sysctlnode *rnode;
	int error;

	mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
	strlcpy(result, "not run", sizeof(result));
	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "cacheattr_test",
	    SYSCTL_DESCR("x86 cache attribute tests"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&clog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT, "run",
		    SYSCTL_DESCR("Run test number"),
		    sysctl_run, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	if (error == 0)
		error = sysctl_createv(&clog, 0, &rnode, NULL,
		    CTLFLAG_PERMANENT, CTLTYPE_STRING, "result",
		    SYSCTL_DESCR("Outcome of the last test"),
		    NULL, 0, result, sizeof(result), CTL_CREATE, CTL_EOL);
	if (error) {
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
	}
	return error;
}

MODULE(MODULE_CLASS_MISC, cacheattr_tester, NULL);

static int
cacheattr_tester_modcmd(modcmd_t cmd, void *arg __unused)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return cacheattr_tester_init();
	case MODULE_CMD_FINI:
		tester_close();
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
