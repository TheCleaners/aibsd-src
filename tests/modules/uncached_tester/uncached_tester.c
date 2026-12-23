/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Kernel side of t_uncached: a page of RAM mapped uncached or
 * write-combining next to a cacheable mapping of it.  The pmap cleans
 * and invalidates the page before it stores an entry that maps it that
 * way, and again once such an entry is removed (tests/models/dma/
 * FreshPage.tla).  Where it does not, on a CPU whose caches the
 * uncached accesses go past, the checks here see stale data.  On a CPU
 * that keeps the views coherent itself they pass either way.
 *
 * Writing a test number to kern.uncached_test.run runs that test; its
 * outcome, "ok" or what went wrong, is in kern.uncached_test.result.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/types.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <uvm/uvm.h>

#include "../h_tester_run.h"

#define	NPAGES		16
#define	NWORDS		(PAGE_SIZE / sizeof(uint32_t))

enum how {
	HOW_KENTER,		/* pmap_kenter_pa / pmap_kremove */
	HOW_ENTER,		/* pmap_enter / pmap_remove */
	HOW_PAGE_PROTECT,	/* pmap_enter / pmap_page_protect(NONE) */
};

static char result[512];

static uint32_t
pattern(u_int seed, u_int page, u_int word)
{

	return (seed * 0x9e3779b9u) ^ (page << 20) ^ word ^ 0x5a5a0000u;
}

/*
 * The first word of a page that differs from the pattern, or -1.
 */
static long
mismatch(volatile const uint32_t *p, u_int seed, u_int page)
{

	for (u_int i = 0; i < NWORDS; i++) {
		if (p[i] != pattern(seed, page, i))
			return i;
	}
	return -1;
}

static void
fill(volatile uint32_t *p, u_int seed, u_int page)
{

	for (u_int i = 0; i < NWORDS; i++)
		p[i] = pattern(seed, page, i);
}

static void
map_uncached(enum how how, vaddr_t va, struct vm_page *pg, u_int flags)
{
	const paddr_t pa = VM_PAGE_TO_PHYS(pg);
	const vm_prot_t prot = VM_PROT_READ | VM_PROT_WRITE;

	switch (how) {
	case HOW_KENTER:
		pmap_kenter_pa(va, pa, prot, flags);
		break;
	case HOW_ENTER:
	case HOW_PAGE_PROTECT:
		if (pmap_enter(pmap_kernel(), va, pa, prot,
		    prot | PMAP_WIRED | flags) != 0)
			panic("%s: pmap_enter", __func__);
		break;
	}
	pmap_update(pmap_kernel());
}

static void
unmap_uncached(enum how how, vaddr_t va, struct vm_page *pg)
{

	switch (how) {
	case HOW_KENTER:
		pmap_kremove(va, PAGE_SIZE);
		break;
	case HOW_ENTER:
		pmap_remove(pmap_kernel(), va, va + PAGE_SIZE);
		break;
	case HOW_PAGE_PROTECT:
		pmap_page_protect(pg, VM_PROT_NONE);
		break;
	}
	pmap_update(pmap_kernel());
}

static int
run_one(enum how how, u_int flags, const char *what)
{
	struct vm_page *pgs[NPAGES];
	vaddr_t cva, uva;
	size_t off = 0;
	int error = 0;
	u_int i;

	/*
	 * Cacheable views through pmap_kenter_pa: no direct map is needed,
	 * and pmap_page_protect leaves them alone.
	 */
	cva = uvm_km_alloc(kernel_map, NPAGES * PAGE_SIZE, 0,
	    UVM_KMF_VAONLY | UVM_KMF_WAITVA);
	uva = uvm_km_alloc(kernel_map, NPAGES * PAGE_SIZE, 0,
	    UVM_KMF_VAONLY | UVM_KMF_WAITVA);
	for (i = 0; i < NPAGES; i++) {
		pgs[i] = uvm_pagealloc(NULL, 0, NULL, UVM_PGA_ZERO);
		if (pgs[i] == NULL) {
			while (i-- > 0)
				uvm_pagefree(pgs[i]);
			snprintf(result, sizeof(result), "skip: no pages");
			goto out;
		}
		pmap_kenter_pa(cva + i * PAGE_SIZE, VM_PAGE_TO_PHYS(pgs[i]),
		    VM_PROT_READ | VM_PROT_WRITE, 0);
	}
	pmap_update(pmap_kernel());

	/*
	 * 1. Data stored through the cacheable view, likely still in dirty
	 * lines, is what the uncached view reads once it is entered.
	 */
	for (i = 0; i < NPAGES; i++)
		fill((uint32_t *)(cva + i * PAGE_SIZE), 1, i);
	for (i = 0; i < NPAGES; i++)
		map_uncached(how, uva + i * PAGE_SIZE, pgs[i], flags);
	for (i = 0; i < NPAGES; i++) {
		const long w = mismatch((uint32_t *)(uva + i * PAGE_SIZE),
		    1, i);
		if (w >= 0) {
			off = snprintf(result, sizeof(result), "%s: page %u "
			    "word %ld read %#x through the uncached mapping, "
			    "not the %#x stored through the cacheable one "
			    "before it was entered", what, i, w,
			    ((uint32_t *)(uva + i * PAGE_SIZE))[w],
			    pattern(1, i, w));
			error = 1;
			break;
		}
	}

	/*
	 * 2. Lines of the old contents loaded through the cacheable view
	 * while the page is mapped uncached (as speculation may) are gone
	 * once the uncached mapping is removed: the cacheable view reads
	 * what was stored through the uncached one.  Checked whatever 1
	 * found, so that each check fails on its own.
	 */
	{
		volatile uint32_t sink = 0;

		for (i = 0; i < NPAGES; i++) {
			const uint32_t *c = (uint32_t *)(cva + i * PAGE_SIZE);
			for (u_int j = 0; j < NWORDS; j += 4)
				sink += c[j];
		}
		(void)sink;
		for (i = 0; i < NPAGES; i++)
			fill((uint32_t *)(uva + i * PAGE_SIZE), 2, i);
	}
	for (i = 0; i < NPAGES; i++)
		unmap_uncached(how, uva + i * PAGE_SIZE, pgs[i]);
	for (i = 0; i < NPAGES; i++) {
		const long w = mismatch((uint32_t *)(cva + i * PAGE_SIZE),
		    2, i);
		if (w >= 0) {
			if (off >= sizeof(result))
				off = sizeof(result) - 1;
			snprintf(result + off, sizeof(result) - off,
			    "%s%s: page %u word %ld read %#x through the "
			    "cacheable mapping after the uncached one was "
			    "removed, not the %#x stored through it",
			    error ? "; " : "", what, i, w,
			    ((uint32_t *)(cva + i * PAGE_SIZE))[w],
			    pattern(2, i, w));
			error = 1;
			break;
		}
	}

	/*
	 * The last stores are cacheable, so that a line still in a cache
	 * is the newest copy whatever the pmap did.
	 */
	for (i = 0; i < NPAGES; i++)
		memset((void *)(cva + i * PAGE_SIZE), 0, PAGE_SIZE);
	pmap_kremove(cva, NPAGES * PAGE_SIZE);
	pmap_update(pmap_kernel());
	for (i = 0; i < NPAGES; i++)
		uvm_pagefree(pgs[i]);
	if (error == 0)
		strlcpy(result, "ok", sizeof(result));
out:
	uvm_km_free(kernel_map, cva, NPAGES * PAGE_SIZE, UVM_KMF_VAONLY);
	uvm_km_free(kernel_map, uva, NPAGES * PAGE_SIZE, UVM_KMF_VAONLY);
	return error;
}

static int
run_test(int n)
{
	static const struct {
		enum how how;
		u_int flags;
		const char *what;
	} tests[] = {
		[1] = { HOW_KENTER, PMAP_NOCACHE, "kenter nocache" },
		[2] = { HOW_KENTER, PMAP_WRITE_COMBINE, "kenter wc" },
		[3] = { HOW_ENTER, PMAP_NOCACHE, "enter nocache" },
		[4] = { HOW_ENTER, PMAP_WRITE_COMBINE, "enter wc" },
		[5] = { HOW_PAGE_PROTECT, PMAP_WRITE_COMBINE,
			"page_protect wc" },
	};

	if (n < 1 || n >= (int)__arraycount(tests))
		return EINVAL;
	strlcpy(result, "not run", sizeof(result));
	(void)run_one(tests[n].how, tests[n].flags, tests[n].what);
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
uncached_tester_init(void)
{
	const struct sysctlnode *rnode;
	int error;

	mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
	strlcpy(result, "not run", sizeof(result));
	error = sysctl_createv(&clog, 0, NULL, &rnode, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "uncached_test",
	    SYSCTL_DESCR("Uncached mappings of RAM next to cacheable ones"),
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

MODULE(MODULE_CLASS_MISC, uncached_tester, NULL);

static int
uncached_tester_modcmd(modcmd_t cmd, void *arg __unused)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return uncached_tester_init();
	case MODULE_CMD_FINI:
		tester_close();
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
