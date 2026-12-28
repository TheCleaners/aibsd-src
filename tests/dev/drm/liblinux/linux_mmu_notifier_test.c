/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Kernel-side tests of the ends of address spaces in mmu_notifiers
 * (linux_mmu_notifier.c); see drm_linux_tests.h.
 *
 * A rump kernel's address space does not end: end_of_mm does what
 * uvmspace_free does with a hook.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/kthread.h>
#include <sys/proc.h>
#include <sys/systm.h>

#include <linux/err.h>
#include <linux/mmu_notifier.h>
#include <linux/slab.h>

#include <rump/rump.h>
#include <rump-sys/kern_if.h>

#include "drm_linux_tests.h"

#undef	kthread_create

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

static struct vmspace mms[2];		/* only their addresses are used */
static volatile unsigned nalloc, nrelease, nfree, nbad;
static bool put_in_release;		/* as amdkfd does */

static struct mmu_notifier *
test_alloc(struct mm_struct *mm)
{

	atomic_inc_uint(&nalloc);
	return kzalloc(sizeof(struct mmu_notifier), GFP_KERNEL);
}

static void
test_release(struct mmu_notifier *mn, struct mm_struct *mm)
{

	if (mn->mm != mm)
		atomic_inc_uint(&nbad);
	atomic_inc_uint(&nrelease);
	if (put_in_release) {
		mmu_notifier_put(mn);
		kpause("mnrel", false, 1, NULL);
		if (mn->mm != mm)		/* still there? */
			atomic_inc_uint(&nbad);
	} else if (nrelease & 1) {
		kpause("mnrel", false, 1, NULL);
	}
}

static void
test_free(struct mmu_notifier *mn)
{

	atomic_inc_uint(&nfree);
	memset(mn, 0xa5, sizeof(*mn));
	kfree(mn);
}

static const struct mmu_notifier_ops test_ops = {
	.release = test_release,
	.alloc_notifier = test_alloc,
	.free_notifier = test_free,
}, other_ops = {
	.release = test_release,
	.alloc_notifier = test_alloc,
	.free_notifier = test_free,
};

/* Whether the notifier was still on the address space.  */
static bool
end_of_mm(struct vmspace *mm, struct uvmspace_hook *vh)
{

	if (!uvmspace_unhook(mm, vh))
		return false;
	(*vh->vh_func)(mm, vh);
	return true;
}

static void
counts_reset(void)
{

	nalloc = nrelease = nfree = nbad = 0;
}

const char *
drm_linux_test_task_mmu_notifier(void)
{
	struct mmu_notifier *a, *b, *c;

	drm_linux_test_setup();
	linux_mmu_notifier_init();

	/* One for each kind and address space, freed by the last put.  */
	counts_reset();
	a = mmu_notifier_get(&test_ops, &mms[0]);
	CHECK(!IS_ERR(a));
	CHECK(mmu_notifier_get(&test_ops, &mms[0]) == a);
	b = mmu_notifier_get(&test_ops, &mms[1]);
	c = mmu_notifier_get(&other_ops, &mms[0]);
	CHECK(a != b && a != c && b != c);
	CHECK(nalloc == 3);
	mmu_notifier_put(a);
	CHECK(nfree == 0);
	mmu_notifier_put(a);
	CHECK(nfree == 1);
	mmu_notifier_put(b);
	mmu_notifier_put(c);
	mmu_notifier_synchronize();
	CHECK(nfree == 3);
	CHECK(nrelease == 0);

	/* The end, with the last put in release: freed after it.  */
	counts_reset();
	put_in_release = true;
	a = mmu_notifier_get(&test_ops, &mms[0]);
	CHECK(end_of_mm(&mms[0], &a->mn_hook));
	CHECK(nrelease == 1 && nfree == 1 && nbad == 0);

	/* The end first, a put later.  */
	counts_reset();
	put_in_release = false;
	a = mmu_notifier_get(&test_ops, &mms[0]);
	CHECK(end_of_mm(&mms[0], &a->mn_hook));
	CHECK(nrelease == 1 && nfree == 0 && nbad == 0);
	mmu_notifier_synchronize();
	mmu_notifier_put(a);
	CHECK(nfree == 1);

	linux_mmu_notifier_fini();
	return NULL;
}

/*
 * The last put races with the end.  The thread that ends the address space
 * has its hook taken before the put may free it, as uvmspace_free has.
 */
static struct mmu_notifier *volatile race_mn;
static volatile unsigned race_taken, race_exit;

static void
race_end(void *cookie)
{
	struct mmu_notifier *mn;

	while (!race_exit) {
		mn = atomic_swap_ptr(__UNVOLATILE(&race_mn), NULL);
		if (mn == NULL) {
			kpause("mnrace", false, 1, NULL);
			continue;
		}
		if (uvmspace_unhook(&mms[0], &mn->mn_hook)) {
			atomic_store_release(&race_taken, 1);
			(*mn->mn_hook.vh_func)(&mms[0], &mn->mn_hook);
		} else {
			atomic_store_release(&race_taken, 1);
		}
	}
	kthread_exit(0);
}

const char *
drm_linux_test_task_mmu_notifier_race(void)
{
	struct mmu_notifier *mn;
	struct lwp *l;
	unsigned i, released = 0;

	drm_linux_test_setup();
	linux_mmu_notifier_init();
	counts_reset();
	put_in_release = false;
	if (kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    race_end, NULL, &l, "mnrace"))
		return "kthread_create";
	for (i = 0; i < 200; i++) {
		race_taken = 0;
		mn = mmu_notifier_get(&test_ops, &mms[0]);
		CHECK(!IS_ERR(mn));
		atomic_store_release(&race_mn, mn);
		while (!atomic_load_acquire(&race_taken))
			kpause("mntake", false, 1, NULL);
		mmu_notifier_put(mn);
		mmu_notifier_synchronize();
		/* Nothing of this one may come after synchronize.  */
		CHECK(nfree == i + 1);
		CHECK(nrelease == i + 1);
		released = nrelease;
	}
	race_exit = 1;
	kthread_join(l);
	CHECK(nbad == 0);
	CHECK(released == 200);
	linux_mmu_notifier_fini();
	return NULL;
}
