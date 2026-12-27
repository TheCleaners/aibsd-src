/*	$NetBSD: subr_cpu.c,v 1.23 2025/06/23 22:50:23 ad Exp $	*/

/*-
 * Copyright (c) 2007, 2008, 2009, 2010, 2012, 2019, 2020
 *     The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Andrew Doran.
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

/*-
 * Copyright (c)2007 YAMAMOTO Takashi,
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * CPU related routines shared with rump.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: subr_cpu.c,v 1.23 2025/06/23 22:50:23 ad Exp $");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/bitops.h>
#include <sys/systm.h>
#include <sys/sched.h>
#include <sys/conf.h>
#include <sys/cpu.h>
#include <sys/proc.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/pool.h>
#include <sys/xcall.h>

static void	cpu_topology_fake1(struct cpu_info *);
static void	cpu_topology_llc(bool);

kmutex_t	cpu_lock		__cacheline_aligned;
int		ncpu			__read_mostly;
int		ncpuonline		__read_mostly;
bool		mp_online		__read_mostly;
static bool	cpu_topology_present	__read_mostly;
static bool	cpu_topology_haveslow	__read_mostly;
int64_t		cpu_counts[CPU_COUNT_MAX];

/* The groups of CPUs that share their last level cache. */
struct cpu_llc	*cpu_llcs		__read_mostly;
u_int		cpu_nllc		__read_mostly;

/* An array of CPUs.  There are ncpu entries. */
struct cpu_info **cpu_infos		__read_mostly;

/* Note: set on mi_cpu_attach() and idle_loop(). */
kcpuset_t *	kcpuset_attached	__read_mostly	= NULL;
kcpuset_t *	kcpuset_running		__read_mostly	= NULL;

static char cpu_model[128];

/*
 * mi_cpu_init: early initialisation of MI CPU related structures.
 *
 * Note: may not block and memory allocator is not yet available.
 */
void
mi_cpu_init(void)
{
	struct cpu_info *ci;

	mutex_init(&cpu_lock, MUTEX_DEFAULT, IPL_NONE);

	kcpuset_create(&kcpuset_attached, true);
	kcpuset_create(&kcpuset_running, true);
	kcpuset_set(kcpuset_running, 0);

	ci = curcpu();
	cpu_topology_fake1(ci);
}

int
cpu_setmodel(const char *fmt, ...)
{
	int len;
	va_list ap;

	va_start(ap, fmt);
	len = vsnprintf(cpu_model, sizeof(cpu_model), fmt, ap);
	va_end(ap);
	return len;
}

const char *
cpu_getmodel(void)
{
	return cpu_model;
}

bool
cpu_softintr_p(void)
{

	return (curlwp->l_pflag & LP_INTR) != 0;
}

bool
curcpu_stable(void)
{
	struct lwp *const l = curlwp;
	const int pflag = l->l_pflag;
	const int nopreempt = l->l_nopreempt;

	/*
	 * - Softints (LP_INTR) never migrate between CPUs.
	 * - Bound lwps (LP_BOUND), either kthreads created bound to
	 *   a CPU or any lwps bound with curlwp_bind, never migrate.
	 * - If kpreemption is disabled, the lwp can't migrate.
	 * - If we're in interrupt context, preemption is blocked.
	 *
	 * We combine the LP_INTR, LP_BOUND, and l_nopreempt test into
	 * a single predicted-true branch so this is cheap to assert in
	 * most contexts where it will be used, then fall back to
	 * calling the full kpreempt_disabled() and cpu_intr_p() as
	 * subroutines.
	 *
	 * XXX Is cpu_intr_p redundant with kpreempt_disabled?
	 */
	return __predict_true(((pflag & (LP_INTR|LP_BOUND)) | nopreempt)
		!= 0) ||
	    kpreempt_disabled() ||
	    cpu_intr_p();
}

/*
 * Collect CPU topology information as each CPU is attached.  This can be
 * called early during boot, so we need to be careful what we do.
 */
void
cpu_topology_set(struct cpu_info *ci, u_int package_id, u_int core_id,
    u_int smt_id, u_int numa_id)
{
	enum cpu_rel rel;

	cpu_topology_present = true;
	ci->ci_package_id = package_id;
	ci->ci_core_id = core_id;
	ci->ci_smt_id = smt_id;
	ci->ci_numa_id = numa_id;
	for (rel = 0; rel < __arraycount(ci->ci_sibling); rel++) {
		ci->ci_sibling[rel] = ci;
		ci->ci_nsibling[rel] = 1;
	}
}

/*
 * Collect CPU relative speed
 */
void
cpu_topology_setspeed(struct cpu_info *ci, bool slow)
{

	cpu_topology_haveslow |= slow;
	ci->ci_is_slow = slow;
}

/*
 * Tell which last level cache the CPU uses: CPUs of one package with the
 * same ID share it.  The size is in kilobytes, 0 if not known.
 */
void
cpu_topology_setcache(struct cpu_info *ci, u_int llc_id, u_int kb)
{

	ci->ci_llc_id = llc_id;
	ci->ci_llc_kb = kb;
}

/*
 * The same for the cache of the level before that.  The ID is not 0.
 */
void
cpu_topology_setmid(struct cpu_info *ci, u_int mid_id, u_int kb)
{

	KASSERT(mid_id != 0);
	ci->ci_mid_id = mid_id;
	ci->ci_mid_kb = kb;
}

/*
 * Link a CPU into the given circular list.
 */
static void
cpu_topology_link(struct cpu_info *ci, struct cpu_info *ci2, enum cpu_rel rel)
{
	struct cpu_info *ci3;

	/* Walk to the end of the existing circular list and append. */
	for (ci3 = ci2;; ci3 = ci3->ci_sibling[rel]) {
		ci3->ci_nsibling[rel]++;
		if (ci3->ci_sibling[rel] == ci2) {
			break;
		}
	}
	ci->ci_sibling[rel] = ci2;
	ci3->ci_sibling[rel] = ci;
	ci->ci_nsibling[rel] = ci3->ci_nsibling[rel];
}

/*
 * Print out the topology lists.
 */
static void
cpu_topology_dump(void)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci, *ci2;
	const char *names[] = { "core", "pkg", "1st" };
	enum cpu_rel rel;
	int i;

	CTASSERT(__arraycount(names) >= __arraycount(ci->ci_sibling));
	if (ncpu == 1) {
		return;
	}

	for (CPU_INFO_FOREACH(cii, ci)) {
		if (cpu_topology_haveslow)
			aprint_debug("%s ", ci->ci_is_slow ? "slow" : "fast");
		for (rel = 0; rel < __arraycount(ci->ci_sibling); rel++) {
			aprint_debug("%s has %d %s siblings:", cpu_name(ci),
			    ci->ci_nsibling[rel], names[rel]);
			ci2 = ci->ci_sibling[rel];
			i = 0;
			do {
				aprint_debug(" %s", cpu_name(ci2));
				ci2 = ci2->ci_sibling[rel];
			} while (++i < 64 && ci2 != ci->ci_sibling[rel]);
			if (i == 64) {
				aprint_debug(" GAVE UP");
			}
			aprint_debug("\n");
		}
		aprint_debug("%s first in package: %s\n", cpu_name(ci),
		    cpu_name(ci->ci_package1st));
		aprint_debug("%s last level cache: %u, %u KB, %u CPUs\n",
		    cpu_name(ci), ci->ci_llc->llc_index, ci->ci_llc->llc_kb,
		    ci->ci_llc->llc_ncpu);
		if (ci->ci_llc->llc_mid != NULL)
			aprint_debug("%s smaller shared cache: %u KB, "
			    "%u CPUs\n", cpu_name(ci), ci->ci_mid_kb,
			    popcount32(ci->ci_llc->llc_mid[ci->ci_llc_slot]));
	}
}

/*
 * Fake up topology info if we have none, or if what we got was bogus.
 * Used early in boot, and by cpu_topology_fake().
 */
static void
cpu_topology_fake1(struct cpu_info *ci)
{
	enum cpu_rel rel;

	for (rel = 0; rel < __arraycount(ci->ci_sibling); rel++) {
		ci->ci_sibling[rel] = ci;
		ci->ci_nsibling[rel] = 1;
	}
	if (!cpu_topology_present) {
		ci->ci_package_id = cpu_index(ci);
	}
	atomic_or_uint(&ci->ci_schedstate.spc_flags,
	    (SPCF_CORE1ST | SPCF_PACKAGE1ST | SPCF_1STCLASS));
	ci->ci_package1st = ci;
	if (!cpu_topology_haveslow) {
		ci->ci_is_slow = false;
	}
}

/*
 * Fake up topology info if we have none, or if what we got was bogus.
 * Don't override ci_package_id, etc, if cpu_topology_present is set.
 * MD code also uses these.
 */
static void
cpu_topology_fake(void)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;

	for (CPU_INFO_FOREACH(cii, ci)) {
		cpu_topology_fake1(ci);
		/* Undo (early boot) flag set so everything links OK. */
		atomic_and_uint(&ci->ci_schedstate.spc_flags,
		    ~(SPCF_CORE1ST | SPCF_PACKAGE1ST | SPCF_1STCLASS));
	}
}

/*
 * Fix up basic CPU topology info.  Right now that means attach each CPU to
 * circular lists of its siblings in the same core, and in the same package.
 */
void
cpu_topology_init(void)
{
	CPU_INFO_ITERATOR cii, cii2;
	struct cpu_info *ci, *ci2, *ci3;
	u_int minsmt, mincore;
	bool faked = false;

	if (!cpu_topology_present) {
		cpu_topology_fake();
		faked = true;
		goto linkit;
	}

	/* Find siblings in same core and package. */
	for (CPU_INFO_FOREACH(cii, ci)) {
		atomic_and_uint(&ci->ci_schedstate.spc_flags,
		    ~(SPCF_CORE1ST | SPCF_PACKAGE1ST | SPCF_1STCLASS));
		for (CPU_INFO_FOREACH(cii2, ci2)) {
			/* Avoid bad things happening. */
			if (ci2->ci_package_id == ci->ci_package_id &&
			    ci2->ci_core_id == ci->ci_core_id &&
			    ci2->ci_smt_id == ci->ci_smt_id &&
			    ci2 != ci) {
#ifdef DEBUG
				printf("cpu%u %p pkg %u core %u smt %u same as "
				       "cpu%u %p pkg %u core %u smt %u\n",
				       cpu_index(ci), ci, ci->ci_package_id,
				       ci->ci_core_id, ci->ci_smt_id,
				       cpu_index(ci2), ci2, ci2->ci_package_id,
				       ci2->ci_core_id, ci2->ci_smt_id);
#endif
			    	printf("cpu_topology_init: info bogus, "
			    	    "faking it\n");
			    	cpu_topology_fake();
				faked = true;
			    	goto linkit;
			}
			if (ci2 == ci ||
			    ci2->ci_package_id != ci->ci_package_id) {
				continue;
			}
			/* Find CPUs in the same core. */
			if (ci->ci_nsibling[CPUREL_CORE] == 1 &&
			    ci->ci_core_id == ci2->ci_core_id) {
			    	cpu_topology_link(ci, ci2, CPUREL_CORE);
			}
			/* Find CPUs in the same package. */
			if (ci->ci_nsibling[CPUREL_PACKAGE] == 1) {
			    	cpu_topology_link(ci, ci2, CPUREL_PACKAGE);
			}
			if (ci->ci_nsibling[CPUREL_CORE] > 1 &&
			    ci->ci_nsibling[CPUREL_PACKAGE] > 1) {
				break;
			}
		}
	}

 linkit:
	/* Identify lowest numbered SMT in each core. */
	for (CPU_INFO_FOREACH(cii, ci)) {
		ci2 = ci3 = ci;
		minsmt = ci->ci_smt_id;
		do {
			if (ci2->ci_smt_id < minsmt) {
				ci3 = ci2;
				minsmt = ci2->ci_smt_id;
			}
			ci2 = ci2->ci_sibling[CPUREL_CORE];
		} while (ci2 != ci);
		atomic_or_uint(&ci3->ci_schedstate.spc_flags, SPCF_CORE1ST);
	}

	/* Identify lowest numbered SMT in each package. */
	ci3 = NULL;
	for (CPU_INFO_FOREACH(cii, ci)) {
		if ((ci->ci_schedstate.spc_flags & SPCF_CORE1ST) == 0) {
			continue;
		}
		ci2 = ci3 = ci;
		mincore = ci->ci_core_id;
		do {
			if ((ci2->ci_schedstate.spc_flags &
			    SPCF_CORE1ST) != 0 &&
			    ci2->ci_core_id < mincore) {
				ci3 = ci2;
				mincore = ci2->ci_core_id;
			}
			ci2 = ci2->ci_sibling[CPUREL_PACKAGE];
		} while (ci2 != ci);

		if ((ci3->ci_schedstate.spc_flags & SPCF_PACKAGE1ST) != 0) {
			/* Already identified - nothing more to do. */
			continue;
		}
		atomic_or_uint(&ci3->ci_schedstate.spc_flags, SPCF_PACKAGE1ST);

		/* Walk through all CPUs in package and point to first. */
		ci2 = ci3;
		do {
			ci2->ci_package1st = ci3;
			ci2->ci_sibling[CPUREL_PACKAGE1ST] = ci3;
			ci2 = ci2->ci_sibling[CPUREL_PACKAGE];
		} while (ci2 != ci3);

		/* Now look for somebody else to link to. */
		for (CPU_INFO_FOREACH(cii2, ci2)) {
			if ((ci2->ci_schedstate.spc_flags & SPCF_PACKAGE1ST)
			    != 0 && ci2 != ci3) {
			    	cpu_topology_link(ci3, ci2, CPUREL_PACKAGE1ST);
			    	break;
			}
		}
	}

	/* Walk through all packages, starting with value of ci3 from above. */
	KASSERT(ci3 != NULL);
	ci = ci3;
	do {
		/* Walk through CPUs in the package and copy in PACKAGE1ST. */
		ci2 = ci;
		do {
			ci2->ci_sibling[CPUREL_PACKAGE1ST] =
			    ci->ci_sibling[CPUREL_PACKAGE1ST];
			ci2->ci_nsibling[CPUREL_PACKAGE1ST] =
			    ci->ci_nsibling[CPUREL_PACKAGE1ST];
			ci2 = ci2->ci_sibling[CPUREL_PACKAGE];
		} while (ci2 != ci);
		ci = ci->ci_sibling[CPUREL_PACKAGE1ST];
	} while (ci != ci3);

	if (cpu_topology_haveslow) {
		/*
		 * For asymmetric systems where some CPUs are slower than
		 * others, mark first class CPUs for the scheduler.  This
		 * conflicts with SMT right now so whinge if observed.
		 */
		if (curcpu()->ci_nsibling[CPUREL_CORE] > 1) {
			printf("cpu_topology_init: asymmetric & SMT??\n");
		}
		for (CPU_INFO_FOREACH(cii, ci)) {
			if (!ci->ci_is_slow) {
				atomic_or_uint(&ci->ci_schedstate.spc_flags, SPCF_1STCLASS);
			}
		}
	} else {
		/*
		 * For any other configuration mark the 1st CPU in each
		 * core as a first class CPU.
		 */
		for (CPU_INFO_FOREACH(cii, ci)) {
			if ((ci->ci_schedstate.spc_flags & SPCF_CORE1ST) != 0) {
				atomic_or_uint(&ci->ci_schedstate.spc_flags, SPCF_1STCLASS);
			}
		}
	}

	cpu_topology_llc(faked);
	pool_cache_topology(cpu_nllc);
	cpu_topology_dump();
}

/*
 * Give the CPUs of a core slots in one word of the group's bitmaps.
 */
static void
cpu_topology_llc_core(struct cpu_llc *llc, struct cpu_info *first)
{
	struct cpu_info *ci;
	uint32_t bits;
	u_int n;

	n = 0;
	ci = first;
	do {
		n++;
		ci = ci->ci_sibling[CPUREL_CORE];
	} while (ci != first);

	/* More than a word holds: such a core is not kept together. */
	if (n <= CPU_LLC_BITS && CPU_LLC_WORD(llc->llc_nslot) !=
	    CPU_LLC_WORD(llc->llc_nslot + n - 1))
		llc->llc_nslot = roundup2(llc->llc_nslot, CPU_LLC_BITS);

	bits = 0;
	do {
		KASSERT(ci->ci_llc == NULL);
		ci->ci_llc = llc;
		ci->ci_llc_slot = llc->llc_nslot++;
		llc->llc_cpu[ci->ci_llc_slot] = ci;
		llc->llc_ncpu++;
		bits |= CPU_LLC_BIT(ci->ci_llc_slot);
		ci = ci->ci_sibling[CPUREL_CORE];
	} while (ci != first);
	do {
		llc->llc_core[ci->ci_llc_slot] = n <= CPU_LLC_BITS ? bits :
		    CPU_LLC_BIT(ci->ci_llc_slot);
		ci = ci->ci_sibling[CPUREL_CORE];
	} while (ci != first);
}

/*
 * Find the cores that are alike: equally fast, and alone or not alone with a
 * cache of the same size.  On some processors a few fast cores have one each,
 * while the others share one.  These can't be compared by how many use it.
 */
static void
cpu_topology_like(struct cpu_llc *llc, const u_int *rank)
{
	const struct cpu_info *ci, *ci2;
	u_int i, j;

	for (i = 0; i < llc->llc_nslot; i++) {
		if ((ci = llc->llc_cpu[i]) == NULL)
			continue;
		for (j = 0; j < i; j++) {
			if ((ci2 = llc->llc_cpu[j]) != NULL &&
			    ci->ci_mid_kb == ci2->ci_mid_kb &&
			    ci->ci_is_slow == ci2->ci_is_slow &&
			    ci->ci_nsibling[CPUREL_CORE] ==
			    ci2->ci_nsibling[CPUREL_CORE] &&
			    (llc->llc_mid[i] == llc->llc_core[i]) ==
			    (llc->llc_mid[j] == llc->llc_core[j]) &&
			    (rank == NULL ||
			    rank[cpu_index(ci)] == rank[cpu_index(ci2)]))
				break;
		}
		atomic_store_relaxed(&llc->llc_like[i], j);
	}
}

/*
 * Within a cache group, find the CPUs that share a smaller cache as well, so
 * that programs can be kept from sharing one while another is unused.
 */
static void
cpu_topology_mid(struct cpu_llc *llc, u_int nalloc)
{
	const struct cpu_info *ci, *ci2;
	uint32_t *mid;
	u_int i, j;
	bool shared = false;

	mid = kmem_zalloc(nalloc * sizeof(mid[0]), KM_SLEEP);
	for (i = 0; i < llc->llc_nslot; i++) {
		if ((ci = llc->llc_cpu[i]) == NULL)
			continue;
		mid[i] = llc->llc_core[i];
		if (ci->ci_mid_id == 0)
			continue;
		/* Those in another word are taken for another cache. */
		for (j = rounddown2(i, CPU_LLC_BITS); j < llc->llc_nslot &&
		    CPU_LLC_WORD(j) == CPU_LLC_WORD(i); j++) {
			if ((ci2 = llc->llc_cpu[j]) != NULL &&
			    ci2->ci_mid_id == ci->ci_mid_id)
				mid[i] |= CPU_LLC_BIT(j) | llc->llc_core[j];
		}
		if (mid[i] != llc->llc_core[i] &&
		    popcount32(mid[i]) != llc->llc_ncpu)
			shared = true;
	}
	if (!shared) {
		kmem_free(mid, nalloc * sizeof(mid[0]));
		return;
	}
	llc->llc_like = kmem_zalloc(nalloc * sizeof(llc->llc_like[0]),
	    KM_SLEEP);
	llc->llc_mid = mid;
	cpu_topology_like(llc, NULL);
}

/*
 * Group the CPUs by last level cache.  If "one" there is no telling which
 * CPUs are close to each other, so all are in one group.
 */
static void
cpu_topology_llc(bool one)
{
	CPU_INFO_ITERATOR cii, cii2;
	struct cpu_info *ci, *ci2;
	struct cpu_llc *llc, *prev;
	u_int n;

	/*
	 * Slots to allow for: a core that starts a new word did not fit in
	 * the one before, so any two words in a row have more CPUs than one
	 * word has bits.
	 */
	n = (2 * howmany(ncpu, CPU_LLC_BITS) + 1) * CPU_LLC_BITS;

	for (CPU_INFO_FOREACH(cii, ci)) {
		if (ci->ci_llc != NULL)
			continue;

		llc = kmem_zalloc(sizeof(*llc), KM_SLEEP);
		llc->llc_cpu = kmem_zalloc(n * sizeof(llc->llc_cpu[0]),
		    KM_SLEEP);
		llc->llc_core = kmem_zalloc(n * sizeof(llc->llc_core[0]),
		    KM_SLEEP);
		/* Written all the time: in cache lines of its own. */
		llc->llc_idle = (void *)roundup2((uintptr_t)kmem_zalloc(
		    roundup2(n / NBBY, coherency_unit) + coherency_unit,
		    KM_SLEEP), coherency_unit);
		llc->llc_index = cpu_nllc++;
		llc->llc_kb = one ? 0 : ci->ci_llc_kb;

		/* After the last of the same package, or of all. */
		if (cpu_llcs == NULL) {
			cpu_llcs = llc->llc_next = llc;
		} else {
			struct cpu_llc *p = cpu_llcs, *same = NULL;

			do {
				prev = p;
				if (p->llc_cpu[0]->ci_package_id ==
				    ci->ci_package_id)
					same = p;
				p = p->llc_next;
			} while (p != cpu_llcs);
			if (same != NULL)
				prev = same;
			llc->llc_next = prev->llc_next;
			prev->llc_next = llc;
		}

		for (CPU_INFO_FOREACH(cii2, ci2)) {
			if (ci2->ci_llc != NULL || (!one &&
			    (ci2->ci_package_id != ci->ci_package_id ||
			    ci2->ci_llc_id != ci->ci_llc_id)))
				continue;
			cpu_topology_llc_core(llc, ci2);
			KASSERT(llc->llc_nslot <= n);
		}
		if (!one)
			cpu_topology_mid(llc, n);
	}

	/* If one size isn't known they can't be compared. */
	for (llc = cpu_llcs; llc->llc_kb != 0; ) {
		if ((llc = llc->llc_next) == cpu_llcs)
			return;
	}
	do {
		llc->llc_kb = 0;
	} while ((llc = llc->llc_next) != cpu_llcs);
}

/*
 * The rank of the core whose first slot this is: that of its best CPU.
 */
static u_int
cpu_topology_corerank(const struct cpu_llc *llc, u_int slot, const u_int *rank)
{
	uint32_t left;
	u_int best = 0;

	for (left = llc->llc_core[slot]; left != 0; left &= left - 1) {
		best = MAX(best, rank[cpu_index(llc->llc_cpu[
		    rounddown2(slot, CPU_LLC_BITS) + ffs32(left) - 1])]);
	}
	return best;
}

/*
 * Put the cores of a cache group in order, the best first and those that
 * are alike by slot.  Returns NULL if all are alike.
 */
static struct cpu_llc_order *
cpu_topology_order(const struct cpu_llc *llc, const u_int *rank)
{
	struct cpu_llc_order *lo;
	u_int i, r, slot;

	lo = kmem_zalloc(offsetof(struct cpu_llc_order,
	    lo_slot[llc->llc_ncpu]), KM_SLEEP);
	for (slot = 0; slot < llc->llc_nslot; slot++) {
		if (llc->llc_cpu[slot] == NULL ||
		    ffs32(llc->llc_core[slot]) - 1 != slot % CPU_LLC_BITS)
			continue;
		r = cpu_topology_corerank(llc, slot, rank);
		for (i = lo->lo_ncore++; i > 0 &&
		    cpu_topology_corerank(llc, lo->lo_slot[i - 1], rank) < r;
		    i--)
			lo->lo_slot[i] = lo->lo_slot[i - 1];
		lo->lo_slot[i] = slot;
	}
	if (cpu_topology_corerank(llc, lo->lo_slot[0], rank) ==
	    cpu_topology_corerank(llc, lo->lo_slot[lo->lo_ncore - 1], rank)) {
		kmem_free(lo, offsetof(struct cpu_llc_order,
		    lo_slot[llc->llc_ncpu]));
		return NULL;
	}
	return lo;
}

/*
 * Tell which CPUs are faster than others: "rank" has a number for each by
 * cpu_index(), the higher the faster.  It counts within a cache group, and
 * for which groups have the fastest cores.
 *
 * The drivers that know it attach after cpu_topology_init(), when the
 * scheduler uses the groups on all CPUs.  So nothing that is there changes:
 * the new order is made aside, put in place with one store, and the old one
 * freed when nobody can be looking at it.  May be called again.
 */
void
cpu_topology_setrank(const u_int *rank)
{
	struct cpu_llc_order **order, *old;
	struct cpu_llc *llc;
	u_int i, r, best = 0, least = UINT_MAX, *top;

	KASSERT(cpu_llcs != NULL);

	order = kmem_zalloc(cpu_nllc * sizeof(order[0]), KM_SLEEP);
	top = kmem_zalloc(cpu_nllc * sizeof(top[0]), KM_SLEEP);
	llc = cpu_llcs;
	do {
		order[llc->llc_index] = cpu_topology_order(llc, rank);
		r = 0;
		for (i = 0; i < llc->llc_nslot; i++) {
			if (llc->llc_cpu[i] != NULL)
				r = MAX(r, rank[cpu_index(llc->llc_cpu[i])]);
		}
		top[llc->llc_index] = r;
		best = MAX(best, r);
		least = MIN(least, r);
	} while ((llc = llc->llc_next) != cpu_llcs);

	mutex_enter(&cpu_lock);
	do {
		old = llc->llc_order;
		atomic_store_release(&llc->llc_order, order[llc->llc_index]);
		order[llc->llc_index] = old;
		atomic_store_relaxed(&llc->llc_speed, top[llc->llc_index]);
		atomic_store_relaxed(&llc->llc_fast, best != least &&
		    top[llc->llc_index] == best);
		if (llc->llc_mid != NULL)
			cpu_topology_like(llc, rank);
	} while ((llc = llc->llc_next) != cpu_llcs);
	mutex_exit(&cpu_lock);

	/* The scheduler looks with preemption disabled. */
	xc_barrier(0);

	do {
		if ((old = order[llc->llc_index]) != NULL)
			kmem_free(old, offsetof(struct cpu_llc_order,
			    lo_slot[llc->llc_ncpu]));
	} while ((llc = llc->llc_next) != cpu_llcs);
	kmem_free(order, cpu_nllc * sizeof(order[0]));
	kmem_free(top, cpu_nllc * sizeof(top[0]));
}

/*
 * Adjust one count, for a counter that's NOT updated from interrupt
 * context.  Hardly worth making an inline due to preemption stuff.
 */
void
cpu_count(enum cpu_count idx, int64_t delta)
{
	lwp_t *l = curlwp;
	KPREEMPT_DISABLE(l);
	l->l_cpu->ci_counts[idx] += delta;
	KPREEMPT_ENABLE(l);
}

/*
 * Other CPUs' counters are read without a lock while their owners add to
 * them.  The sum is a snapshot; where 64-bit loads are single accesses,
 * say so.
 */
#ifdef __HAVE_ATOMIC64_LOADSTORE
#define	CPU_COUNT_READ(p)	atomic_load_relaxed(p)
#else
#define	CPU_COUNT_READ(p)	(*(p))
#endif

/*
 * Fetch fresh sum total for all counts.  Expensive - don't call often.
 *
 * If poll is true, the caller is okay with less recent values (but
 * no more than 1/hz seconds old).  Where this is called very often that
 * should be the case.
 *
 * This should be reasonably quick so that any value collected isn't totally
 * out of whack.  It can also be called from interrupt context, so go to
 * splvm() while summing the counters.  It's tempting to use a spin mutex
 * here but this routine is called from DDB.
 */

void
cpu_count_sync(bool poll)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	int64_t sum[CPU_COUNT_MAX], *ptr;
	static int lasttick;
	int curtick, s;
	enum cpu_count i;

	KASSERT(sizeof(ci->ci_counts) == sizeof(cpu_counts));

	if (__predict_false(!mp_online)) {
		memcpy(cpu_counts, curcpu()->ci_counts, sizeof(cpu_counts));
		return;
	}

	s = splvm();
	curtick = getticks();
	if (poll && atomic_load_acquire(&lasttick) == curtick) {
		splx(s);
		return;
	}
	memset(sum, 0, sizeof(sum));
	curcpu()->ci_counts[CPU_COUNT_SYNC]++;
	for (CPU_INFO_FOREACH(cii, ci)) {
		ptr = ci->ci_counts;
		for (i = 0; i < CPU_COUNT_MAX; i += 8) {
			sum[i+0] += CPU_COUNT_READ(&ptr[i+0]);
			sum[i+1] += CPU_COUNT_READ(&ptr[i+1]);
			sum[i+2] += CPU_COUNT_READ(&ptr[i+2]);
			sum[i+3] += CPU_COUNT_READ(&ptr[i+3]);
			sum[i+4] += CPU_COUNT_READ(&ptr[i+4]);
			sum[i+5] += CPU_COUNT_READ(&ptr[i+5]);
			sum[i+6] += CPU_COUNT_READ(&ptr[i+6]);
			sum[i+7] += CPU_COUNT_READ(&ptr[i+7]);
		}
		KASSERT(i == CPU_COUNT_MAX);
	}
	memcpy(cpu_counts, sum, sizeof(cpu_counts));
	atomic_store_release(&lasttick, curtick);
	splx(s);
}
