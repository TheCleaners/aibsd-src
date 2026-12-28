/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Does an interrupt from another CPU get through to one that runs at
 * IPL_SCHED, as a CPU does that waits for the lock of an LWP?
 *
 *	kern.ipi_test.run = 1	ask every other CPU while it is busy at
 *				IPL_SCHED for a second at most
 *	kern.ipi_test.asked	how many were asked
 *	kern.ipi_test.late	how many answered only after that
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/intr.h>
#include <sys/ipi.h>
#include <sys/kernel.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sysctl.h>

#include "../h_tester_run.h"

MODULE(MODULE_CLASS_MISC, ipi_tester, NULL);

static kmutex_t run_lock;
static struct sysctllog *ipi_log;
static int ipi_asked, ipi_late;
static volatile u_int busy, answered, was_late;

static void
answer(void *arg)
{

	atomic_store_release(&answered, 1);
}

static void
busy_thread(void *arg)
{
	int s;

	s = splsched();
	/*
	 * Some machines tell the interrupt controller about a raised
	 * level only when an interrupt comes in that has to wait.  Let
	 * the clock do that first.
	 */
	DELAY(3 * tick);
	atomic_store_release(&busy, 1);
	for (u_int us = 0; us < 1000000; us += 10) {
		if (atomic_load_acquire(&answered))
			break;
		DELAY(10);
	}
	was_late = !atomic_load_acquire(&answered);
	splx(s);
	kthread_exit(0);
}

static int
ask(struct cpu_info *ci)
{
	ipi_msg_t msg = { .func = answer };
	lwp_t *l;
	int error;

	busy = answered = was_late = 0;
	error = kthread_create(PRI_SOFTSERIAL, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    ci, busy_thread, NULL, &l, "ipitest");
	if (error)
		return error;
	while (!atomic_load_acquire(&busy))
		(void)kpause("ipitest", false, 1, NULL);
	kpreempt_disable();
	ipi_unicast(&msg, ci);
	ipi_wait(&msg);
	kpreempt_enable();
	(void)kthread_join(l);

	ipi_asked++;
	ipi_late += was_late;
	return 0;
}

static int
run_sysctl(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	int v = 0, error, bound;

	node.sysctl_data = &v;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;

	if (!tester_begin())
		return ENXIO;
	mutex_enter(&run_lock);
	ipi_asked = ipi_late = 0;
	/* Stay here, away from the CPU that is busy. */
	bound = curlwp_bind();
	for (CPU_INFO_FOREACH(cii, ci)) {
		if (ci == curcpu() ||
		    (ci->ci_schedstate.spc_flags & SPCF_OFFLINE) != 0)
			continue;
		error = ask(ci);
		if (error)
			break;
	}
	curlwp_bindx(bound);
	mutex_exit(&run_lock);
	tester_end();
	return error;
}

static int
ipi_tester_modcmd(modcmd_t cmd, void *arg)
{
	const struct sysctlnode *node;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
		error = sysctl_createv(&ipi_log, 0, NULL, &node,
		    0, CTLTYPE_NODE, "ipi_test", NULL, NULL, 0, NULL, 0,
		    CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&ipi_log, 0, &node, NULL,
			    CTLFLAG_READWRITE, CTLTYPE_INT, "run", NULL,
			    run_sysctl, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&ipi_log, 0, &node, NULL,
			    0, CTLTYPE_INT, "asked", NULL,
			    NULL, 0, &ipi_asked, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&ipi_log, 0, &node, NULL,
			    0, CTLTYPE_INT, "late", NULL,
			    NULL, 0, &ipi_late, 0, CTL_CREATE, CTL_EOL);
		if (error) {
			sysctl_teardown(&ipi_log);
			mutex_destroy(&run_lock);
		}
		return error;
	case MODULE_CMD_FINI:
		tester_close();
		sysctl_teardown(&ipi_log);
		mutex_destroy(&run_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
