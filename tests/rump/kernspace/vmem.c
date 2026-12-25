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

void
rumptest_vmem(const char *name)
{
	const char *msg;

	if (strcmp(name, "fit_end") == 0)
		msg = vm_fit_end();
	else
		msg = "no such test";
	if (msg != NULL)
		panic("vmem test %s: %s", name, msg);
}
