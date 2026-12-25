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

/*
 * KM_CANFAIL: like KM_SLEEP, but what cannot be had is refused.  The
 * caller has limited the memory to 64 MB.
 */
static const char *
kt_canfail(void)
{
	void *p;

	p = kmem_alloc(100, KM_SLEEP | KM_CANFAIL);
	CHECK(p != NULL);
	kmem_free(p, 100);
	p = kmem_zalloc(100000, KM_SLEEP | KM_CANFAIL);
	CHECK(p != NULL);
	kmem_free(p, 100000);

	CHECK(kmem_alloc((size_t)100 << 20, KM_SLEEP | KM_CANFAIL) == NULL);
	CHECK(kmem_alloc((size_t)100 << 20, KM_NOSLEEP) == NULL);
	CHECK(kmem_zalloc(SIZE_MAX, KM_SLEEP | KM_CANFAIL) == NULL);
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
	else if (strcmp(name, "canfail") == 0)
		msg = kt_canfail();
	else
		msg = "no such test";
	if (msg != NULL)
		panic("kmem test %s: %s", name, msg);
}
