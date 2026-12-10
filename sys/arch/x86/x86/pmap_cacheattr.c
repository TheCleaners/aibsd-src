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
 * Per-page cache attributes.
 *
 * A page can be given a cache mode -- write-back (the default),
 * write-combining, uncached-minus or uncached -- that every mapping of
 * it then uses: its alias in the amd64 direct map is changed now, and
 * pmap_enter applies the recorded mode to any later mapping.  x86 CPUs
 * leave the result undefined when one physical page is mapped with two
 * different memory types, and graphics drivers map buffers
 * write-combining to user space and to the device.
 *
 * The direct map is built from 2MB pages; changing one 4KB page first
 * splits ("demotes") its 2MB page into a page table of 512 entries with
 * the same translations and attributes, then changes the one entry,
 * shoots down every CPU's TLB, and, when leaving write-back, flushes
 * the page from the caches.  Demoted page tables are never merged back.
 *
 * Changing the page size of a mapping can raise a spurious machine check
 * on AMD Family 10h CPUs (erratum 383) if a TLB briefly holds both
 * sizes; there, the split is stored while all CPUs are parked and they
 * all flush together.
 *
 * Design after FreeBSD's amd64 pmap (pmap_change_props_locked,
 * pmap_demote_pde, pmap_update_pde, pmap_invalidate_cache_range).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include "opt_xen.h"

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/evcnt.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/once.h>
#include <sys/systm.h>
#include <sys/xcall.h>

#include <uvm/uvm.h>

#include <machine/cpufunc.h>
#include <machine/pmap.h>
#include <machine/pmap_private.h>
#include <machine/specialreg.h>

#include <x86/cputypes.h>
#include <x86/cpuvar.h>

#define	VM_PAGE_TO_PP(pg)	(&(pg)->mdpage.mp_pp)

static const u_int cacheattr_mode[] = {
	[PP_ATTRS_CACHE_WB] = PMAP_WRITE_BACK,
	[PP_ATTRS_CACHE_WC] = PMAP_WRITE_COMBINE,
	[PP_ATTRS_CACHE_UCMINUS] = PMAP_NOCACHE_OVR,
	[PP_ATTRS_CACHE_UC] = PMAP_NOCACHE,
};

static int
cacheattr_code(u_int mode)
{

	switch (mode & PMAP_CACHE_MASK) {
	case PMAP_WRITE_BACK:		return PP_ATTRS_CACHE_WB;
	case PMAP_WRITE_COMBINE:	return PP_ATTRS_CACHE_WC;
	case PMAP_NOCACHE_OVR:		return PP_ATTRS_CACHE_UCMINUS;
	case PMAP_NOCACHE:		return PP_ATTRS_CACHE_UC;
	default:			return -1;
	}
}

static int
page_code(struct vm_page *pg)
{
	const struct pmap_page *pp = VM_PAGE_TO_PP(pg);

	return (atomic_load_relaxed(&pp->pp_attrs) & PP_ATTRS_CACHE_MASK) >>
	    PP_ATTRS_CACHE_SHIFT;
}

u_int
pmap_page_cacheattr(struct vm_page *pg)
{

	return cacheattr_mode[page_code(pg)];
}

#ifdef XENPV

/* The hypervisor owns the page tables and the PAT: write-back only.  */

int
pmap_page_set_cacheattr(struct vm_page **pgs, size_t n, u_int mode)
{

	return cacheattr_code(mode) == PP_ATTRS_CACHE_WB ? 0 : EOPNOTSUPP;
}

int
pmap_kva_set_cacheattr(vaddr_t va, vsize_t len, u_int mode)
{

	return cacheattr_code(mode) == PP_ATTRS_CACHE_WB ? 0 : EOPNOTSUPP;
}

void
pmap_page_free_cacheattr(struct vm_page *pg)
{
}

#else	/* !XENPV */

static kmutex_t cacheattr_lock;		/* serializes changes */
static ONCE_DECL(cacheattr_once);
static bool cacheattr_use_rendezvous;	/* erratum 383 */

/* For tests: take the erratum-383 path on any CPU.  */
volatile bool pmap_cacheattr_force_rendezvous;

static struct evcnt cacheattr_ev_change =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "pmap cacheattr", "change");
static struct evcnt cacheattr_ev_demote =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "pmap cacheattr", "demote");
static struct evcnt cacheattr_ev_rendezvous =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "pmap cacheattr", "rendezvous");
static struct evcnt cacheattr_ev_freed =
    EVCNT_INITIALIZER(EVCNT_TYPE_MISC, NULL, "pmap cacheattr",
	"restored at free");
EVCNT_ATTACH_STATIC(cacheattr_ev_change);
EVCNT_ATTACH_STATIC(cacheattr_ev_demote);
EVCNT_ATTACH_STATIC(cacheattr_ev_rendezvous);
EVCNT_ATTACH_STATIC(cacheattr_ev_freed);

static int
cacheattr_init(void)
{
	struct cpu_info *ci = curcpu();

	mutex_init(&cacheattr_lock, MUTEX_DEFAULT, IPL_NONE);

	/* AMD Family 10h: erratum 383.  */
	if (cpu_vendor == CPUVENDOR_AMD &&
	    CPUID_TO_FAMILY(ci->ci_signature) == 0x10)
		cacheattr_use_rendezvous = true;

	/*
	 * A hypervisor may hide the family.  Like FreeBSD, assume the
	 * worst for a guest whose CPU lacks self-snoop and every feature
	 * newer than Family 10h.
	 */
	if (vm_guest != VM_GUEST_NO &&
	    (cpu_feature[0] & CPUID_SS) == 0 &&
	    (cpu_feature[1] & (CPUID2_SSSE3 | CPUID2_SSE41 | CPUID2_AVX |
		CPUID2_XSAVE)) == 0)
		cacheattr_use_rendezvous = true;

	return 0;
}

static void
page_set_code(struct vm_page *pg, int code)
{
	struct pmap_page *pp = VM_PAGE_TO_PP(pg);

	mutex_spin_enter(&pp->pp_lock);
	pp->pp_attrs = (pp->pp_attrs & ~PP_ATTRS_CACHE_MASK) |
	    (code << PP_ATTRS_CACHE_SHIFT);
	mutex_spin_exit(&pp->pp_lock);
}

/*
 * The page's managed mappings (those pmap_enter made; not the direct
 * map, not pmap_kenter_pa's).  One in the kernel's pmap is its owner's
 * and is changed with the page: its address goes into kvas[], at most
 * CACHEATTR_NKVA of them.  One in a user pmap, or more kernel ones
 * than that, cannot be changed from here: the page is busy.
 *
 * Returns the number of kernel mappings, or -1 if the page is busy.
 */
#define	CACHEATTR_NKVA	4

static int
page_mappings(struct vm_page *pg, vaddr_t kvas[CACHEATTR_NKVA])
{
	struct pmap_page *pp = VM_PAGE_TO_PP(pg);
	struct pv_entry *pve;
	int n = 0;

	mutex_spin_enter(&pp->pp_lock);
	if (pp->pp_pte.pte_ptp != NULL) {
		n = -1;
	} else if (pp->pp_pte.pte_va != 0) {
		kvas[n++] = pp->pp_pte.pte_va;
	}
	if (n >= 0) {
		LIST_FOREACH(pve, &pp->pp_pvlist, pve_list) {
			if (pve->pve_pte.pte_ptp != NULL ||
			    n == CACHEATTR_NKVA) {
				n = -1;
				break;
			}
			kvas[n++] = pve->pve_pte.pte_va;
		}
	}
	mutex_spin_exit(&pp->pp_lock);
	return n;
}

/*
 * Set the memory type of the kernel mapping at va (a 4KB entry), with a
 * TLB shootdown queued; the caller runs pmap_update.  Returns true if
 * the entry changed.
 */
static bool
cacheattr_set_pte(vaddr_t va, u_int mode)
{
	const pd_entry_t pde = L2_BASE[pl2_i(va)];
	pt_entry_t *pte, opte, npte;

	KASSERTMSG((pde & (PTE_P | PTE_PS)) == PTE_P,
	    "va %#" PRIxVADDR " pde %#" PRIx64, va, (uint64_t)pde);
#ifdef __HAVE_DIRECT_MAP
	/*
	 * Reach the entry through the direct map of its page table, not
	 * through the recursive mapping: that alias of a page table never
	 * changes page size, so no TLB can hold a stale translation of it.
	 */
	if (PMAP_DIRECT_BASE <= va && va < PMAP_DIRECT_END)
		pte = (pt_entry_t *)PMAP_DIRECT_MAP(pde & PTE_FRAME) +
		    ((va & (NBPD_L2 - 1)) >> L1_SHIFT);
	else
#endif
		pte = PTE_BASE + pl1_i(va);
	do {
		opte = *pte;
		KASSERTMSG(opte & PTE_P, "va %#" PRIxVADDR " not mapped"
		    " (pte %#" PRIx64 ")", va, (uint64_t)opte);
		npte = (opte & ~(pt_entry_t)(PTE_PWT | PTE_PCD | PTE_PAT)) |
		    pmap_pat_flags(mode);
		if (npte == opte)
			return false;
	} while (pmap_pte_cas(pte, opte, npte) != opte);

	kpreempt_disable();
	pmap_tlb_shootdown(pmap_kernel(), va, opte, TLBSHOOT_KENTER);
	kpreempt_enable();
	return true;
}

/*
 * Flush the page at va from all caches, through any mapping of it.
 * Self-snooping CPUs keep their caches consistent across memory-type
 * changes, so nothing is needed there.
 */
static void
cacheattr_wbinvd_xc(void *a1, void *a2)
{

	wbinvd();
}

static void
cacheattr_flush(const vaddr_t *vas, size_t n)
{
	u_int lsize;
	size_t i;
	vaddr_t p;

	if (cpu_feature[0] & CPUID_SS)
		return;
	if ((cpu_feature[0] & CPUID_CLFSH) == 0) {
		xc_wait(xc_broadcast(0, cacheattr_wbinvd_xc, NULL, NULL));
		return;
	}
	lsize = curcpu()->ci_cflush_lsize;
	if (lsize == 0)
		lsize = 64;

	/* Order earlier stores before the flushes, and the flushes before
	 * whatever follows.  */
	x86_mfence();
	for (i = 0; i < n; i++) {
		for (p = vas[i]; p < vas[i] + PAGE_SIZE; p += lsize) {
			if (cpu_feature[5] & CPUID_SEF_CLFLUSHOPT)
				__asm volatile(".byte 0x66; clflush %0"
				    :: "m" (*(volatile char *)p) : "memory");
			else
				__asm volatile("clflush %0"
				    :: "m" (*(volatile char *)p) : "memory");
		}
	}
	x86_mfence();
}

#ifdef __HAVE_DIRECT_MAP

/*
 * The erratum-383 path: all CPUs park at splhigh; the last to arrive
 * stores the new directory entry; then every CPU flushes its whole TLB
 * (which includes the recursive mapping's alias of the new page table,
 * see cacheattr_demote) before any of them touches memory through the
 * old mapping again.
 */
struct cacheattr_rv {
	volatile u_int	arrived;
	volatile u_int	stored;
	u_int		ncpus;
	pd_entry_t	*pde;
	pd_entry_t	npde;
};

static void
cacheattr_rendezvous_xc(void *a1, void *a2)
{
	struct cacheattr_rv *rv = a1;
	u_int spins = 0;
	int s;

	s = splhigh();
	if (atomic_inc_uint_nv(&rv->arrived) == rv->ncpus) {
		pmap_pte_set(rv->pde, rv->npde);
		atomic_store_release(&rv->stored, 1);
	} else {
		while (atomic_load_acquire(&rv->stored) == 0) {
			x86_pause();
			if (++spins == 0)
				panic("%s: rendezvous never completed",
				    __func__);
		}
	}
	tlbflushg();
	splx(s);
}

/*
 * Make sure the direct map entry for va is a 4KB entry, splitting its
 * 2MB page if needed.
 */
static int
cacheattr_demote(vaddr_t va)
{
	pd_entry_t *pde = L2_BASE + pl2_i(va);
	const pd_entry_t opde = *pde;
	pd_entry_t npde;
	pt_entry_t *ptes, bits;
	paddr_t base;
	struct vm_page *ptp;
	size_t i;

	KASSERT(mutex_owned(&cacheattr_lock));
	if ((opde & PTE_P) == 0)
		return EINVAL;		/* not RAM */
	if ((opde & PTE_PS) == 0)
		return 0;		/* already split */

	for (;;) {
		const uint64_t ticket = uvm_wait_prepare();

		ptp = uvm_pagealloc(NULL, 0, NULL, UVM_PGA_ZERO);
		if (ptp != NULL)
			break;
		uvm_wait("cacheptp", ticket);
	}

	/* The same translations and attributes, as 4KB entries.  */
	base = opde & PTE_LGFRAME;
	bits = opde & ~(pt_entry_t)(PTE_LGFRAME | PTE_PS | PTE_LGPAT);
	ptes = (pt_entry_t *)PMAP_DIRECT_MAP(VM_PAGE_TO_PHYS(ptp));
	for (i = 0; i < NBPD_L2 / PAGE_SIZE; i++)
		ptes[i] = (base + i * PAGE_SIZE) | bits;
	npde = VM_PAGE_TO_PHYS(ptp) | PTE_P | PTE_W | PTE_A |
	    (opde & pmap_pg_nx);
	__insn_barrier();	/* entries before the directory */

	if (cacheattr_use_rendezvous || pmap_cacheattr_force_rendezvous) {
		struct cacheattr_rv rv = {
			.ncpus = ncpu,
			.pde = pde,
			.npde = npde,
		};

		xc_wait(xc_broadcast(XC_HIGHPRI, cacheattr_rendezvous_xc,
		    &rv, NULL));
		KASSERT(rv.arrived == ncpu);
		cacheattr_ev_rendezvous.ev_count++;
	} else {
		pmap_pte_set(pde, npde);
		kpreempt_disable();
		pmap_tlb_shootdown(pmap_kernel(), va, opde, TLBSHOOT_KENTER);
		/*
		 * Also the recursive mapping's view of this directory entry
		 * (PTE_BASE + pl1_i(va), one page): while the entry was a
		 * 2MB page, that address translated -- global -- to the
		 * first data page of the region, and a TLB may still hold
		 * that; through it, page-table reads and writes would go
		 * to the data page.  (FreeBSD's pmap_demote_pde does the
		 * same.)
		 */
		pmap_tlb_shootdown(pmap_kernel(),
		    (vaddr_t)(PTE_BASE + pl1_i(va & ~(vaddr_t)(NBPD_L2 - 1))),
		    PTE_P | PTE_G, TLBSHOOT_KENTER);
		kpreempt_enable();
		pmap_update(pmap_kernel());
	}
	cacheattr_ev_demote.ev_count++;
	return 0;
}

#endif	/* __HAVE_DIRECT_MAP */

/*
 * Change the pages' mode; with the lock held.  kvas, if not NULL, are
 * further kernel mappings of the pages (one per page) to change as well.
 */
static int
cacheattr_set_locked(struct vm_page **pgs, const vaddr_t *kvas, size_t n,
    u_int mode)
{
	const int code = cacheattr_code(mode);
	vaddr_t *flushvas = NULL;
	vaddr_t own[CACHEATTR_NKVA];
	bool changed = false;
	size_t i, nflush = 0;
	int error, j, nown;

	KASSERT(mutex_owned(&cacheattr_lock));
	KASSERT(code >= 0);

	/*
	 * Refuse, before changing anything: another non-default mode (go
	 * back to write-back first, as with Linux's memory types), or
	 * mappings in a user pmap, which would keep the old mode.
	 */
	for (i = 0; i < n; i++) {
		const int cur = page_code(pgs[i]);

		if (cur == code)
			continue;
		if (cur != PP_ATTRS_CACHE_WB && code != PP_ATTRS_CACHE_WB)
			return EBUSY;
		if (page_mappings(pgs[i], own) < 0)
			return EBUSY;
	}

	if (code != PP_ATTRS_CACHE_WB)
		flushvas = kmem_alloc(n * sizeof(*flushvas), KM_SLEEP);

#ifdef __HAVE_DIRECT_MAP
	for (i = 0; i < n; i++) {
		if (page_code(pgs[i]) == code)
			continue;
		error = cacheattr_demote(
		    PMAP_DIRECT_MAP(VM_PAGE_TO_PHYS(pgs[i])));
		if (error)
			goto out;
	}
#endif

	for (i = 0; i < n; i++) {
		if (kvas != NULL)
			changed |= cacheattr_set_pte(kvas[i], mode);
		if (page_code(pgs[i]) == code)
			continue;
		/*
		 * The owner's managed kernel mappings (bus_dmamem_map
		 * makes such).  The owner keeps others from mapping the
		 * page meanwhile, so the list is as it was above.
		 */
		nown = page_mappings(pgs[i], own);
		KASSERT(nown >= 0);
		for (j = 0; j < nown; j++)
			changed |= cacheattr_set_pte(own[j], mode);
#ifdef __HAVE_DIRECT_MAP
		changed |= cacheattr_set_pte(
		    PMAP_DIRECT_MAP(VM_PAGE_TO_PHYS(pgs[i])), mode);
		if (flushvas != NULL)
			flushvas[nflush++] =
			    PMAP_DIRECT_MAP(VM_PAGE_TO_PHYS(pgs[i]));
#else
		if (flushvas != NULL && kvas != NULL)
			flushvas[nflush++] = kvas[i];
#endif
		page_set_code(pgs[i], code);
		cacheattr_ev_change.ev_count++;
	}
	if (changed)
		pmap_update(pmap_kernel());

	/*
	 * Leaving write-back: no stale lines may remain.  Done after the
	 * TLB shootdown, so that no CPU can bring lines back in through a
	 * write-back mapping meanwhile.
	 */
	if (nflush != 0)
		cacheattr_flush(flushvas, nflush);
	error = 0;

#ifdef __HAVE_DIRECT_MAP
out:
#endif
	if (flushvas != NULL)
		kmem_free(flushvas, n * sizeof(*flushvas));
	return error;
}

/*
 * pmap_page_set_cacheattr(pgs, n, mode)
 *
 *	Set the cache mode of n managed pages: PMAP_WRITE_BACK,
 *	PMAP_WRITE_COMBINE, PMAP_NOCACHE or PMAP_NOCACHE_OVR.  A page in
 *	a mode other than write-back can only go back to write-back.
 *
 *	The pages must not be mapped in a user pmap, and nobody may map
 *	them while this runs: no pmap_enter of one of them may overlap
 *	the call (tests/models/x86/MemType.tla).  Mappings the caller
 *	has in the kernel's pmap are changed with the pages, as is the
 *	direct map; with a non-default mode, flush or stop using other
 *	pmap_kenter_pa mappings first (or use pmap_kva_set_cacheattr).
 *
 *	Returns 0, EINVAL (bad mode), EBUSY (conflicting mode or page
 *	mapped by a user pmap).  May sleep.  On error nothing has
 *	changed, except that 2MB direct-map pages may have been split.
 */
int
pmap_page_set_cacheattr(struct vm_page **pgs, size_t n, u_int mode)
{
	int error;

	if (cacheattr_code(mode) < 0)
		return EINVAL;
	ASSERT_SLEEPABLE();
	RUN_ONCE(&cacheattr_once, cacheattr_init);

	mutex_enter(&cacheattr_lock);
	error = cacheattr_set_locked(pgs, NULL, n, mode);
	mutex_exit(&cacheattr_lock);
	return error;
}

/*
 * pmap_kva_set_cacheattr(va, len, mode)
 *
 *	Set the cache mode of the managed pages mapped at [va, va + len)
 *	in kernel virtual memory (e.g. by pmap_kenter_pa), changing that
 *	mapping and the pages' direct-map aliases.
 */
int
pmap_kva_set_cacheattr(vaddr_t va, vsize_t len, u_int mode)
{
	const vaddr_t sva = trunc_page(va), eva = round_page(va + len);
	const size_t n = atop(eva - sva);
	struct vm_page **pgs;
	vaddr_t *kvas;
	size_t i;
	int error;

	if (cacheattr_code(mode) < 0)
		return EINVAL;
	if (n == 0)
		return 0;
	ASSERT_SLEEPABLE();
	RUN_ONCE(&cacheattr_once, cacheattr_init);

	pgs = kmem_alloc(n * sizeof(*pgs), KM_SLEEP);
	kvas = kmem_alloc(n * sizeof(*kvas), KM_SLEEP);
	for (i = 0; i < n; i++) {
		paddr_t pa;

		kvas[i] = sva + ptoa(i);
		if (!pmap_extract(pmap_kernel(), kvas[i], &pa) ||
		    (pgs[i] = PHYS_TO_VM_PAGE(pa)) == NULL) {
			error = EINVAL;
			goto out;
		}
	}

	mutex_enter(&cacheattr_lock);
#ifdef __HAVE_DIRECT_MAP
	if (PMAP_DIRECT_BASE <= sva && eva <= PMAP_DIRECT_END) {
		/* The direct map is the pages' own alias.  */
		error = cacheattr_set_locked(pgs, NULL, n, mode);
	} else
#endif
		error = cacheattr_set_locked(pgs, kvas, n, mode);
	mutex_exit(&cacheattr_lock);

out:	kmem_free(kvas, n * sizeof(*kvas));
	kmem_free(pgs, n * sizeof(*pgs));
	return error;
}

/*
 * pmap_page_free_cacheattr(pg)
 *
 *	PMAP_PAGE_FREE hook, called by uvm_pagefree: a page must be
 *	write-back again before it is reused.  Owners restore it
 *	themselves; this is the safety net, counted.
 */
void
pmap_page_free_cacheattr(struct vm_page *pg)
{
	int error;

	if (__predict_true(page_code(pg) == PP_ATTRS_CACHE_WB))
		return;

	KASSERT(!cpu_intr_p());
	cacheattr_ev_freed.ev_count++;
	error = pmap_page_set_cacheattr(&pg, 1, PMAP_WRITE_BACK);
	if (error)
		panic("%s: page %p: error %d", __func__, pg, error);
}

#endif	/* !XENPV */
