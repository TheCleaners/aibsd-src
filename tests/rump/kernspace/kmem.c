/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * kmem(9) and malloc(9).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kmem.h>
#include <sys/malloc.h>

#include "kernspace.h"

#define	_STR(x)	#x
#define	STR(x)	_STR(x)
#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" STR(__LINE__) ": " #cond;	      \
	} while (0)

/*
 * Sizes close to the largest number, that become small ones when they are
 * rounded up or something is added.
 */
static const size_t kt_offsets[] = {
	0, 1, 6, 7, 8, 15, 16, 63, 64, 4000, 4078, 4079, 4080, 4094, 4095,
	4096, 8191, 8192, 65536,
};

static const char *
kt_huge_kmem(void)
{
	unsigned i;

	for (i = 0; i < __arraycount(kt_offsets); i++) {
		CHECK(kmem_alloc(SIZE_MAX - kt_offsets[i], KM_NOSLEEP) ==
		    NULL);
		CHECK(kmem_intr_alloc(SIZE_MAX - kt_offsets[i], KM_NOSLEEP) ==
		    NULL);
	}
	CHECK(kmem_alloc(SIZE_MAX / 2 + 1, KM_NOSLEEP) == NULL);
	return NULL;
}

static const char *
kt_huge_malloc(void)
{
	unsigned i;

	for (i = 0; i < __arraycount(kt_offsets); i++) {
		CHECK(malloc(SIZE_MAX - kt_offsets[i], M_TEMP, M_NOWAIT) ==
		    NULL);
	}
	return NULL;
}

void
rumptest_kmem(const char *name)
{
	const char *msg;

	if (strcmp(name, "huge_kmem") == 0)
		msg = kt_huge_kmem();
	else if (strcmp(name, "huge_malloc") == 0)
		msg = kt_huge_malloc();
	else
		msg = "no such test";
	if (msg != NULL)
		panic("kmem test %s: %s", name, msg);
}
