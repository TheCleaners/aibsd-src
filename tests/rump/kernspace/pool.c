/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * pool(9) and pool_cache(9).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kmem.h>
#include <sys/pool.h>

#include "kernspace.h"

#define	_STR(x)	#x
#define	STR(x)	_STR(x)
#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" STR(__LINE__) ": " #cond;	      \
	} while (0)

#define	PT_N	1000

/*
 * Objects go back to the cache, and then the memory is wanted: draining
 * the pool once gives back the pages.
 */
static const char *
pt_reclaim(void)
{
	pool_cache_t pc;
	void **v;
	unsigned i, before;

	pc = pool_cache_init(256, 0, 0, 0, "ptreclaim", NULL, IPL_NONE,
	    NULL, NULL, NULL);
	v = kmem_alloc(PT_N * sizeof(*v), KM_SLEEP);
	for (i = 0; i < PT_N; i++)
		v[i] = pool_cache_get(pc, PR_WAITOK);
	for (i = 0; i < PT_N; i++)
		pool_cache_put(pc, v[i]);
	kmem_free(v, PT_N * sizeof(*v));

	before = pc->pc_pool.pr_npages;
	CHECK(before >= PT_N * 256 / PAGE_SIZE);
	CHECK(pool_cache_reclaim(pc));
	CHECK(pc->pc_pool.pr_nout == 0);
	CHECK(pc->pc_pool.pr_npages == 0);

	pool_cache_destroy(pc);
	return NULL;
}

void
rumptest_pool(const char *name)
{
	const char *msg;

	if (strcmp(name, "reclaim") == 0)
		msg = pt_reclaim();
	else
		msg = "no such test";
	if (msg != NULL)
		panic("pool test %s: %s", name, msg);
}
