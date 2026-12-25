/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * vmem(9): allocations that the checks of the callers in the tree do not
 * reach.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/pool.h>
#include <sys/vmem.h>

#include "kernspace.h"

#define	_STR(x)	#x
#define	STR(x)	_STR(x)
#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" STR(__LINE__) ": " #cond;	      \
	} while (0)

/*
 * An arena at the end of the address space, and an alignment whose next
 * multiple is past it.
 */
static const char *
vm_fit_end(void)
{
	const vmem_addr_t base = VMEM_ADDR_MAX - 0xffff;
	vmem_addr_t addr;
	vmem_t *vm;
	int error;

	vm = vmem_create("fitend", base, 0xf000, 0x1000, NULL, NULL, NULL, 0,
	    VM_SLEEP, IPL_NONE);
	CHECK(vm != NULL);

	/* The first address is a multiple of 64 KB, and the only one. */
	error = vmem_xalloc(vm, 0x1000, 0x10000, 0, 0, VMEM_ADDR_MIN,
	    VMEM_ADDR_MAX, VM_BESTFIT | VM_NOSLEEP, &addr);
	CHECK(error == 0);
	CHECK(addr == base);

	/* Now there is none. */
	error = vmem_xalloc(vm, 0x1000, 0x10000, 0, 0, VMEM_ADDR_MIN,
	    VMEM_ADDR_MAX, VM_BESTFIT | VM_NOSLEEP, &addr);
	CHECK(error == ENOMEM);

	/* The rest can be had. */
	error = vmem_xalloc(vm, 0xe000, 0x1000, 0, 0, VMEM_ADDR_MIN,
	    VMEM_ADDR_MAX, VM_BESTFIT | VM_NOSLEEP, &addr);
	CHECK(error == 0);
	CHECK(addr == base + 0x1000);

	vmem_xfree(vm, base, 0x1000);
	vmem_xfree(vm, base + 0x1000, 0xe000);
	vmem_destroy(vm);
	return NULL;
}

/*
 * Sizes that become zero when they are rounded up to the quantum.
 */
static const char *
vm_huge(void)
{
	vmem_addr_t a;
	vmem_t *vm;

	vm = vmem_create("huge", 0x1000, 0x100000, 0x1000, NULL, NULL, NULL,
	    0, VM_SLEEP, IPL_NONE);
	CHECK(vm != NULL);
	CHECK(vmem_alloc(vm, ~(vmem_size_t)0, VM_BESTFIT | VM_NOSLEEP, &a) ==
	    ENOMEM);
	CHECK(vmem_alloc(vm, ~(vmem_size_t)0 - 0xffe, VM_INSTANTFIT | VM_NOSLEEP,
	    &a) == ENOMEM);
	vmem_destroy(vm);
	return NULL;
}

/*
 * An arena with quantum caches, which are pool caches on top of it.
 */
static const char *
vm_qcache(void)
{
	vmem_addr_t a[50];
	vmem_t *vm;
	unsigned i;

	vm = vmem_create("qcache", 0x10000, 0x100000, 0x1000, NULL, NULL, NULL,
	    0x4000, VM_SLEEP, IPL_NONE);
	CHECK(vm != NULL);
	for (i = 0; i < __arraycount(a); i++) {
		CHECK(vmem_alloc(vm, 0x1000 << (i % 3), VM_INSTANTFIT |
		    ((i & 1) ? VM_SLEEP : VM_NOSLEEP), &a[i]) == 0);
	}
	for (i = 0; i < __arraycount(a); i++)
		vmem_free(vm, a[i], 0x1000 << (i % 3));
	vmem_destroy(vm);
	return NULL;
}

/*
 * Arenas made and destroyed, with something allocated and freed: all
 * the memory for them comes back.  Two boundary tags lost each time
 * would be about 150 pages.
 */
static const char *
vm_destroy(void)
{
	vmem_addr_t a, b;
	vmem_t *vm;
	int before, after;
	unsigned i;

	before = pool_totalpages();
	for (i = 0; i < 5000; i++) {
		vm = vmem_create("destroy", 0x1000, 0x100000, 0x1000, NULL,
		    NULL, NULL, 0, VM_SLEEP, IPL_NONE);
		CHECK(vm != NULL);
		CHECK(vmem_alloc(vm, 0x3000, VM_BESTFIT | VM_NOSLEEP,
		    &a) == 0);
		CHECK(vmem_alloc(vm, 0x2000, VM_BESTFIT | VM_NOSLEEP,
		    &b) == 0);
		vmem_free(vm, a, 0x3000);
		vmem_free(vm, b, 0x2000);
		vmem_destroy(vm);
	}
	after = pool_totalpages();
	CHECK(after - before < 30);
	return NULL;
}

/*
 * Four free segments of the same size, of which the search takes the last.
 * The arena stays for the caller, who reads kern.vmemstat.
 */
static const char *
vm_counters(void)
{
	vmem_addr_t a;
	vmem_t *vm;
	unsigned i;

	vm = vmem_create("counters", 0x10000, 0x8000, 0x1000, NULL, NULL,
	    NULL, 0, VM_SLEEP, IPL_NONE);
	CHECK(vm != NULL);
	for (i = 0; i < 8; i++)
		CHECK(vmem_alloc(vm, 0x1000, VM_BESTFIT | VM_NOSLEEP,
		    &a) == 0);
	CHECK(vmem_alloc(vm, 0x1000, VM_BESTFIT | VM_NOSLEEP, &a) == ENOMEM);
	for (i = 0; i < 8; i += 2)
		vmem_free(vm, 0x10000 + i * 0x1000, 0x1000);
	CHECK(vmem_xalloc(vm, 0x1000, 0x10000, 0, 0, VMEM_ADDR_MIN,
	    VMEM_ADDR_MAX, VM_BESTFIT | VM_NOSLEEP, &a) == 0);
	CHECK(a == 0x10000);
	return NULL;
}

void
rumptest_vmem(const char *name)
{
	const char *msg;

	if (strcmp(name, "fit_end") == 0)
		msg = vm_fit_end();
	else if (strcmp(name, "destroy") == 0)
		msg = vm_destroy();
	else if (strcmp(name, "huge") == 0)
		msg = vm_huge();
	else if (strcmp(name, "counters") == 0)
		msg = vm_counters();
	else if (strcmp(name, "qcache") == 0)
		msg = vm_qcache();
	else
		msg = "no such test";
	if (msg != NULL)
		panic("vmem test %s: %s", name, msg);
}
