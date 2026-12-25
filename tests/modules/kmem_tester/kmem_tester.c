/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Allocations of kernel memory that are large for the machine.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/vmem.h>

#include <uvm/uvm.h>

#include "../h_tester_run.h"

static char result[256];

/*
 * More than the machine has: refused, whether the caller may sleep or
 * not.
 */
static void
test_toomuch(void)
{
	const size_t sizes[] = {
		ptoa((size_t)uvmexp.npages),
		uvm_km_maxsize() + PAGE_SIZE,
		SIZE_MAX / 2,
		SIZE_MAX,
	};
	size_t i;

	for (i = 0; i < __arraycount(sizes); i++) {
		if (kmem_alloc(sizes[i], KM_SLEEP | KM_CANFAIL) != NULL ||
		    kmem_alloc(sizes[i], KM_NOSLEEP) != NULL) {
			snprintf(result, sizeof(result),
			    "had %zu bytes", sizes[i]);
			return;
		}
	}
	strlcpy(result, "ok", sizeof(result));
}

/*
 * Two threads that take more than half of the free memory each, at the
 * same time, over and over: one has to wait for the other, and may not
 * keep what the other needs.
 */
#define	KT_ROUNDS	5

static size_t pair_size;

static void
pair_thread(void *arg)
{
	uint8_t *p;
	int i;

	for (i = 0; i < KT_ROUNDS; i++) {
		p = kmem_alloc(pair_size, KM_SLEEP);
		p[0] = p[pair_size - 1] = 1;
		kpause("kmemhold", false, mstohz(50), NULL);
		kmem_free(p, pair_size);
	}
	kthread_exit(0);
}

static void
test_pair(void)
{
	struct lwp *l[2];
	int i, error;

	if ((uint64_t)uvmexp.npages > atop((uint64_t)16 << 30)) {
		strlcpy(result, "skip: takes too long with so much memory",
		    sizeof(result));
		return;
	}
	pair_size = ptoa((size_t)uvm_availmem(false) / 20 * 11);
	if (vmem_size(kmem_arena, VMEM_FREE) / 2 < pair_size) {
		strlcpy(result, "skip: not enough address space",
		    sizeof(result));
		return;
	}
	for (i = 0; i < 2; i++) {
		error = kthread_create(PRI_NONE,
		    KTHREAD_MPSAFE | KTHREAD_MUSTJOIN, NULL, pair_thread,
		    NULL, &l[i], "kmempair%d", i);
		if (error)
			panic("kthread_create: %d", error);
	}
	for (i = 0; i < 2; i++)
		(void)kthread_join(l[i]);
	strlcpy(result, "ok", sizeof(result));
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
	if (n != 1 && n != 2)
		return EINVAL;
	if (!tester_begin())
		return ENXIO;
	mutex_enter(&run_lock);
	if (n == 1)
		test_toomuch();
	else
		test_pair();
	mutex_exit(&run_lock);
	tester_end();
	return 0;
}

static struct sysctllog *clog;

MODULE(MODULE_CLASS_MISC, kmem_tester, NULL);

static int
kmem_tester_modcmd(modcmd_t cmd, void *arg __unused)
{
	const struct sysctlnode *rnode;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
		strlcpy(result, "not run", sizeof(result));
		error = sysctl_createv(&clog, 0, NULL, &rnode,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "kmem_test",
		    SYSCTL_DESCR("Kernel memory test"),
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
			    CTLTYPE_INT, "run", SYSCTL_DESCR("Run a test"),
			    sysctl_run, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT, CTLTYPE_STRING, "result",
			    SYSCTL_DESCR("Outcome"),
			    NULL, 0, result, sizeof(result), CTL_CREATE,
			    CTL_EOL);
		if (error) {
			sysctl_teardown(&clog);
			mutex_destroy(&run_lock);
		}
		return error;
	case MODULE_CMD_FINI:
		tester_close();
		sysctl_teardown(&clog);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
