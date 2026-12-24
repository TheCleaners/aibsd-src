/* $NetBSD: pmap_machdep.c,v 1.30 2026/11/27 08:40:44 skrll Exp $ */

/*
 * Copyright (c) 2014, 2019, 2021 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Matt Thomas (of 3am Software Foundry), Maxime Villard, and
 * Nick Hudson.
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

#include "opt_riscv_debug.h"
#include "opt_multiprocessor.h"

#define	__PMAP_PRIVATE

#include <sys/cdefs.h>
__RCSID("$NetBSD: pmap_machdep.c,v 1.30 2026/11/27 08:40:44 skrll Exp $");

#include <sys/param.h>
#include <sys/buf.h>
#include <sys/cpu.h>

#include <uvm/uvm.h>

#include <riscv/cpufunc.h>
#include <riscv/machdep.h>
#include <riscv/sbi.h>
#include <riscv/sysreg.h>

#ifdef VERBOSE_INIT_RISCV
#define	VPRINTF(...)	printf(__VA_ARGS__)
#else
#define	VPRINTF(...)	__nothing
#endif

vaddr_t pmap_direct_base __read_mostly;
vaddr_t pmap_direct_end __read_mostly;

#ifdef _LP64
static pt_entry_t pmap_pte_pbmt_mask __read_mostly;
static pt_entry_t pmap_pte_pma __read_mostly;
static pt_entry_t pmap_pte_nc __read_mostly;
static pt_entry_t pmap_pte_io __read_mostly;
#endif

void
pmap_zero_page(paddr_t pa)
{
#ifdef _LP64
#ifdef PMAP_DIRECT_MAP
	memset((void *)PMAP_DIRECT_MAP(pa), 0, PAGE_SIZE);
#else
#error "no direct map"
#endif
#else
	KASSERT(false);
#endif
}

void
pmap_copy_page(paddr_t src, paddr_t dst)
{
#ifdef _LP64
#ifdef PMAP_DIRECT_MAP
	memcpy((void *)PMAP_DIRECT_MAP(dst), (const void *)PMAP_DIRECT_MAP(src),
	    PAGE_SIZE);
#else
#error "no direct map"
#endif
#else
	KASSERT(false);
#endif
}

#ifdef _LP64
pt_entry_t
pte_enter_flags_to_pbmt(int flags)
{
	if (flags & PMAP_DEV)
		return pmap_pte_io;
	/* The cache field is an enumeration: WRITE_BACK is 0x300.  */
	switch (flags & PMAP_CACHE_MASK) {
	case PMAP_NOCACHE:
	case PMAP_NOCACHE_OVR:
	case PMAP_WRITE_COMBINE:
		/* NC is weakly ordered and idempotent: write-combining.  */
		return pmap_pte_nc;
	default:
		return pmap_pte_pma;
	}
}
#endif

struct vm_page *
pmap_md_alloc_poolpage(int flags)
{

	return uvm_pagealloc(NULL, 0, NULL, flags);
}

vaddr_t
pmap_md_map_poolpage(paddr_t pa, vsize_t len)
{
#ifdef _LP64
	return PMAP_DIRECT_MAP(pa);
#else
	panic("not supported");
#endif
}

void
pmap_md_unmap_poolpage(vaddr_t pa, vsize_t len)
{
	/* nothing to do */
}


bool
pmap_md_direct_mapped_vaddr_p(vaddr_t va)
{
#ifdef _LP64
	return RISCV_DIRECTMAP_P(va);
#else
	return false;
#endif
}

bool
pmap_md_io_vaddr_p(vaddr_t va)
{
	return false;
}

paddr_t
pmap_md_direct_mapped_vaddr_to_paddr(vaddr_t va)
{
#ifdef _LP64
#ifdef PMAP_DIRECT_MAP
	return PMAP_DIRECT_UNMAP(va);
#else
	KASSERT(false);
	return 0;
#endif
#else
	KASSERT(false);
	return 0;
#endif
}

vaddr_t
pmap_md_direct_map_paddr(paddr_t pa)
{
#ifdef _LP64
	return PMAP_DIRECT_MAP(pa);
#else
	panic("not supported");
#endif
}

void
pmap_md_init(void)
{
	pmap_tlb_info_evcnt_attach(&pmap_tlb0_info);
}

bool
pmap_md_ok_to_steal_p(const uvm_physseg_t bank, size_t npgs)
{
	return true;
}

#ifdef MULTIPROCESSOR
void
pmap_md_tlb_info_attach(struct pmap_tlb_info *ti, struct cpu_info *ci)
{
}
#endif


void
pmap_md_pdetab_init(struct pmap *pmap)
{
	KASSERT(pmap != NULL);

	const vaddr_t pdetabva = (vaddr_t)pmap->pm_pdetab;
	const paddr_t pdetabpa = pmap_md_direct_mapped_vaddr_to_paddr(pdetabva);
	pmap->pm_md.md_ppn = pdetabpa >> PAGE_SHIFT;

	/* XXXSB can we "pre-optimise" this by keeping a list of pdes to copy? */
	/* XXXSB for relatively normal size memory (8gb) we only need 10-20ish ptes? */
	/* XXXSB most (all?) of these ptes are  in two consecutive ranges. */
	for (size_t i = NPDEPG / 2; i < NPDEPG; ++i) {
		/*
		 * pmap_bootstrap has filled in all of the kernel's entries,
		 * so none are added later that this copy would lack.
		 */

		/* XXXSB is this any faster than blindly copying all "high" entries? */
		pd_entry_t pde = pmap_kernel()->pm_pdetab->pde_pde[i];

		/*  we might have leaf entries (direct map) as well as non-leaf */
		if (pde) {
			pmap->pm_pdetab->pde_pde[i] = pde;
		}
	}
}

void
pmap_md_pdetab_fini(struct pmap *pmap)
{

	if (pmap == pmap_kernel())
		return;
	for (size_t i = NPDEPG / 2; i < NPDEPG; ++i) {
		KASSERT(pte_invalid_pde() == 0);
		pmap->pm_pdetab->pde_pde[i] = 0;
	}
}

static void
pmap_md_grow(pmap_pdetab_t *ptb, vaddr_t va, vsize_t vshift,
    vsize_t *remaining)
{
	KASSERT((va & (NBSEG - 1)) == 0);
#ifdef _LP64
	const vaddr_t pdetab_mask = PMAP_PDETABSIZE - 1;
	const vsize_t vinc = 1UL << vshift;

	for (size_t i = (va >> vshift) & pdetab_mask;
	    i < PMAP_PDETABSIZE; i++, va += vinc) {
		pd_entry_t * const pde_p =
		    &ptb->pde_pde[(va >> vshift) & pdetab_mask];

		vaddr_t pdeva;
		if (pte_pde_valid_p(*pde_p)) {
			const paddr_t pa = pte_pde_to_paddr(*pde_p);
			pdeva = pmap_md_direct_map_paddr(pa);
		} else {
			/*
			 * uvm_pageboot_alloc() returns a direct mapped address
			 */
			pdeva = uvm_pageboot_alloc(PAGE_SIZE);
			paddr_t pdepa = RISCV_KVA_TO_PA(pdeva);
			*pde_p = pte_pde_pdetab(pdepa, true);
			memset((void *)pdeva, 0, PAGE_SIZE);
		}

		if (vshift > SEGSHIFT) {
			pmap_md_grow((pmap_pdetab_t *)pdeva, va,
			    vshift - SEGLENGTH, remaining);
		} else {
			if (*remaining > vinc)
				*remaining -= vinc;
			else
				*remaining = 0;
		}
		if (*remaining == 0)
			return;
	}
#endif
}

/*
 * Svpbmt memory types.  Without cache-block operations the pmap cannot
 * clean a page of RAM before mapping it non-cacheable, and the cached
 * and uncached views of the page would disagree (pmap_md_sync_uncached_ram):
 * non-cacheable and write-combining requests then keep the physical
 * memory attributes (PMA: cacheable for RAM, I/O for device memory), and
 * only device mappings take IO.
 */
void
pmap_pte_svpbmt(bool nc)
{
#ifdef _LP64
	pmap_pte_pbmt_mask = PTE_PBMT;
	pmap_pte_pma       = PTE_PBMT_PMA;
	pmap_pte_nc        = nc ? PTE_PBMT_NC : PTE_PBMT_PMA;
	pmap_pte_io        = PTE_PBMT_IO;
#endif
}

#ifdef _LP64
static struct evcnt pmap_uncached_syncs =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "pmap", "uncached RAM cleaned");
EVCNT_ATTACH_STATIC(pmap_uncached_syncs);
static struct evcnt pmap_uncached_nosyncs =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "pmap",
	"uncached RAM not cleaned (no cache ops)");
EVCNT_ATTACH_STATIC(pmap_uncached_nosyncs);
#endif

/*
 * Whether a valid entry maps RAM with a memory type other than the
 * cacheable one (see pmap_md_sync_uncached_ram in uvm/pmap/pmap.c).
 */
bool
pmap_md_pte_uncached_ram_p(pt_entry_t pte)
{
#ifdef _LP64
	if (!pte_valid_p(pte) || (pte & pmap_pte_pbmt_mask) == pmap_pte_pma)
		return false;
	return uvm_physseg_valid_p(
	    uvm_physseg_find(atop(pte_to_paddr(pte)), NULL));
#else
	return false;
#endif
}

/*
 * Clean and invalidate a page of RAM through the direct map.  Harts
 * without cache-block operations (Zicbom or the T-Head ones) get no
 * non-cacheable mappings of RAM (pmap_pte_svpbmt); what remains is a
 * device (I/O) mapping of RAM, which is counted, as nothing can be done.
 */
void
pmap_md_sync_uncached_ram(paddr_t pa)
{
#ifdef _LP64
	if (riscv_cacheops_p) {
		cpu_dcache_wbinv_range(PMAP_DIRECT_MAP(pa), PAGE_SIZE);
		pmap_uncached_syncs.ev_count++;
	} else
		pmap_uncached_nosyncs.ev_count++;
#endif
}

void
pmap_pte_xmae(void)
{
#ifdef _LP64
	pmap_pte_pbmt_mask = PTE_XMAE;
	pmap_pte_pma       = PTE_XMAE_PMA;
	pmap_pte_nc        = PTE_XMAE_NC;
	pmap_pte_io        = PTE_XMAE_IO;
#endif
}

void
pmap_bootstrap(vaddr_t vstart, vaddr_t vend)
{
	extern pmap_pdetab_t bootstrap_pde[PAGE_SIZE / sizeof(pd_entry_t)];

//	pmap_pdetab_t * const kptb = &pmap_kern_pdetab;
	pmap_t pm = pmap_kernel();

	VPRINTF("common ");
	pmap_bootstrap_common();

	VPRINTF("bs_pde %p ", bootstrap_pde);

//	kend = (kend + 0x200000 - 1) & -0x200000;

	/* Use the tables we already built in init_riscv() */
	pm->pm_pdetab = bootstrap_pde;

	/* Get the PPN for our page table root */
	pm->pm_md.md_ppn = atop(KERN_VTOPHYS((vaddr_t)bootstrap_pde));

	/* Setup basic info like pagesize=PAGE_SIZE */
//	uvm_md_init();

	/* init the lock */
	pmap_tlb_info_init(&pmap_tlb0_info);

	VPRINTF("ASID max %x ", pmap_tlb0_info.ti_asid_max);

#ifdef MULTIPROCESSOR
	VPRINTF("kcpusets ");

	kcpuset_create(&pm->pm_onproc, true);
	kcpuset_create(&pm->pm_active, true);
	KASSERT(pm->pm_onproc != NULL);
	KASSERT(pm->pm_active != NULL);

	struct cpu_info * const ci = curcpu();
	kcpuset_set(pm->pm_onproc, cpu_index(ci));
	kcpuset_set(pm->pm_active, cpu_index(ci));
#endif

	VPRINTF("nkmempages ");
	/*
	 * Compute the number of pages kmem_arena will have.  This will also
	 * be called by uvm_km_bootstrap later, but that doesn't matter
	 */
	kmeminit_nkmempages();

	/* Get size of buffer cache and set an upper limit */
	buf_setvalimit((VM_MAX_KERNEL_ADDRESS - VM_MIN_KERNEL_ADDRESS) / 8);
	vsize_t bufsz = buf_memcalc();
	buf_setvalimit(bufsz);

	vsize_t kvmsize = (VM_PHYS_SIZE + (ubc_nwins << ubc_winshift) +
	    bufsz + 16 * NCARGS + pager_map_size) +
	    /*(maxproc * UPAGES) + */nkmempages * NBPG;

#ifdef SYSVSHM
	kvmsize += shminfo.shmall;
#endif

	/* Calculate VA address space and roundup to NBSEG tables */
	kvmsize = roundup(kvmsize, NBSEG);

	/*
	 * Initialize `FYI' variables.	Note we're relying on
	 * the fact that BSEARCH sorts the vm_physmem[] array
	 * for us.  Must do this before uvm_pageboot_alloc()
	 * can be called.
	 */
	pmap_limits.avail_start = ptoa(uvm_physseg_get_start(uvm_physseg_get_first()));
	pmap_limits.avail_end = ptoa(uvm_physseg_get_end(uvm_physseg_get_last()));

	/*
	 * Update the naive settings in pmap_limits to the actual KVA range.
	 */
	pmap_limits.virtual_start = vstart;
	pmap_limits.virtual_end = vend;

	VPRINTF("limits: %" PRIxVADDR " - %" PRIxVADDR "\n", vstart, vend);

	const vaddr_t kvmstart = vstart;
	pmap_curmaxkvaddr = vstart + kvmsize;

	VPRINTF("kva   : %" PRIxVADDR " - %" PRIxVADDR "\n", kvmstart,
	    pmap_curmaxkvaddr);

	pmap_md_grow(pmap_kernel()->pm_pdetab, kvmstart, XSEGSHIFT, &kvmsize);

#ifdef _LP64
	/*
	 * Each pmap has a copy of the root entries of the kernel
	 * (pmap_md_pdetab_init).  Fill in all of them now, so that what
	 * pmap_growkernel adds is always below an entry that they share.
	 */
	for (vaddr_t va = VM_MIN_KERNEL_ADDRESS; va < VM_MAX_KERNEL_ADDRESS;
	    va += XSEGOFSET + 1) {
		pd_entry_t * const pde_p = &pmap_kernel()->pm_pdetab->
		    pde_pde[(va >> XSEGSHIFT) & (PMAP_PDETABSIZE - 1)];

		if (pte_pde_valid_p(*pde_p))
			continue;
		const vaddr_t pdeva = uvm_pageboot_alloc(PAGE_SIZE);
		memset((void *)pdeva, 0, PAGE_SIZE);
		*pde_p = pte_pde_pdetab(RISCV_KVA_TO_PA(pdeva), true);
	}
#endif

	/*
	 * Initialize the pools.
	 */
	pool_init(&pmap_pmap_pool, PMAP_SIZE, 0, 0, 0, "pmappl",
	    &pool_allocator_nointr, IPL_NONE);

	pool_init(&pmap_pv_pool, sizeof(struct pv_entry), 0, 0, 0, "pvpl",
#ifdef KASAN
	    NULL,
#else
	    &pmap_pv_page_allocator,
#endif
	    IPL_NONE);

	// riscv_dcache_align
	pmap_pvlist_lock_init(CACHE_LINE_SIZE);
}


vsize_t
pmap_kenter_range(vaddr_t va, paddr_t pa, vsize_t size,
    vm_prot_t prot, u_int flags)
{
	extern pd_entry_t l1_pte[PAGE_SIZE / sizeof(pd_entry_t)];

	vaddr_t sva = MEGAPAGE_TRUNC(va);
	paddr_t spa = MEGAPAGE_TRUNC(pa);
	const vaddr_t eva = MEGAPAGE_ROUND(va + size);
	const vaddr_t pdetab_mask = PMAP_PDETABSIZE - 1;
	const vsize_t vshift = SEGSHIFT;
	const pt_entry_t pbmt_flag = pte_enter_flags_to_pbmt(flags);

	while (sva < eva) {
		const size_t sidx = (sva >> vshift) & pdetab_mask;

		l1_pte[sidx] = PA_TO_PTE(spa) | PTE_KERN | PTE_HARDWIRED |
		    PTE_RW | pbmt_flag;
		spa += NBSEG;
		sva += NBSEG;
	}

	return 0;
}
