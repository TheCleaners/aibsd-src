/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Kernel side of tests/modules/t_callout: callout(9) cases that need
 * two CPUs and exact timing.  kern.callout_test.run starts a case,
 * kern.callout_test.result reads its outcome ("ok", "skipped: ..." or
 * what failed).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/callout.h>
#include <sys/condvar.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/kthread.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include "callout_lock_tests.h"

#include "../h_tester_run.h"

MODULE(MODULE_CLASS_MISC, callout_tester, NULL);

static char result[128];
static struct sysctllog *clog;
static kmutex_t run_lock;

/*
 * 1. callout_halt() waits for a function that is running, also when
 *    the callout has been scheduled again from another CPU meanwhile.
 *
 * The function, started on one CPU, waits for a mutex.  The thread
 * that holds the mutex, on another CPU, schedules the callout again
 * and halts it with the mutex as interlock: halt has to give the mutex
 * up, let the function finish and only then return.
 */
static struct {
	kmutex_t		lock;
	callout_t		ch;
	volatile unsigned	inside;		/* the function is running */
	volatile unsigned	armed;		/* the first CPU has armed it */
	volatile unsigned	seen;		/* inside, when halt returned */
	volatile int		halted;		/* what halt returned */
	volatile unsigned	done;
} mv;

static void
mv_func(void *arg)
{

	atomic_store_relaxed(&mv.inside, 1);
	mutex_enter(&mv.lock);
	mutex_exit(&mv.lock);
	atomic_store_relaxed(&mv.inside, 0);
}

/* On the first CPU: arm the callout here, once the other holds the lock. */
static void
mv_arm(void *arg)
{

	callout_schedule(&mv.ch, 1);
	atomic_store_relaxed(&mv.armed, 1);
	kthread_exit(0);
}

/* On the second CPU.  */
static void
mv_halt(void *arg)
{
	struct cpu_info *first = arg;
	lwp_t *l;
	int i;

	mutex_enter(&mv.lock);
	if (kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN, first,
	    mv_arm, NULL, &l, "cotest1") != 0) {
		mutex_exit(&mv.lock);
		atomic_store_relaxed(&mv.done, 2);
		kthread_exit(0);
	}
	/* Until the function runs and waits for us; with the lock held. */
	for (i = 0; i < 2000 && atomic_load_relaxed(&mv.inside) == 0; i++)
		DELAY(1000);
	if (atomic_load_relaxed(&mv.inside) == 0) {
		mutex_exit(&mv.lock);
		(void)kthread_join(l);
		callout_halt(&mv.ch, NULL);
		atomic_store_relaxed(&mv.done, 3);
		kthread_exit(0);
	}

	callout_schedule(&mv.ch, 10 * hz);
	mv.halted = callout_halt(&mv.ch, &mv.lock);
	/* Still with the lock: the function cannot have moved since. */
	mv.seen = atomic_load_relaxed(&mv.inside);
	mutex_exit(&mv.lock);

	(void)kthread_join(l);
	/* Let the function end before the callout is destroyed.  */
	for (i = 0; i < 2000 && atomic_load_relaxed(&mv.inside) != 0; i++)
		kpause("cotest", false, 1, NULL);
	atomic_store_relaxed(&mv.done, 1);
	kthread_exit(0);
}

static void
test_halt_moved(void)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci, *first = NULL, *second = NULL;
	lwp_t *l;

	for (CPU_INFO_FOREACH(cii, ci)) {
		if (first == NULL)
			first = ci;
		else if (second == NULL)
			second = ci;
	}
	if (second == NULL) {
		strlcpy(result, "skipped: one CPU", sizeof(result));
		return;
	}

	memset(&mv, 0, sizeof(mv));
	mutex_init(&mv.lock, MUTEX_DEFAULT, IPL_SOFTCLOCK);
	callout_init(&mv.ch, CALLOUT_MPSAFE);
	callout_setfunc(&mv.ch, mv_func, NULL);

	if (kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
	    second, mv_halt, first, &l, "cotest2") != 0) {
		strlcpy(result, "no thread", sizeof(result));
		goto out;
	}
	(void)kthread_join(l);

	if (mv.done == 3)
		strlcpy(result, "the callout did not run", sizeof(result));
	else if (mv.done != 1)
		strlcpy(result, "no thread", sizeof(result));
	else if (mv.seen != 0)
		snprintf(result, sizeof(result), "callout_halt returned %d "
		    "while the function was running", mv.halted);
	else if (!mv.halted)
		strlcpy(result, "callout_halt did not report the run it "
		    "waited for", sizeof(result));
	else
		strlcpy(result, "ok", sizeof(result));
out:
	callout_halt(&mv.ch, NULL);
	callout_destroy(&mv.ch);
	mutex_destroy(&mv.lock);
}

/*
 * Sleeps with an adaptive mutex held, one with a timeout and one
 * without, under wait messages of their own: for the test of the
 * counts that a LOCKDEBUG kernel keeps of such sleeps.
 */
struct sleepheld {
	kmutex_t	held;
	kmutex_t	lock;
	kcondvar_t	cv;
	callout_t	ch;
	bool		woken;
};

static void
sleepheld_wake(void *arg)
{
	struct sleepheld *sh = arg;

	mutex_enter(&sh->lock);
	sh->woken = true;
	cv_broadcast(&sh->cv);
	mutex_exit(&sh->lock);
}

static void
test_sleepheld(void)
{
	struct sleepheld sh;

	mutex_init(&sh.held, MUTEX_DEFAULT, IPL_NONE);
	mutex_init(&sh.lock, MUTEX_DEFAULT, IPL_NONE);
	cv_init(&sh.cv, "slhwait");
	callout_init(&sh.ch, CALLOUT_MPSAFE);
	callout_setfunc(&sh.ch, sleepheld_wake, &sh);
	sh.woken = false;

	mutex_enter(&sh.held);
	kpause("slhtimed", false, 2, NULL);
	mutex_enter(&sh.lock);
	callout_schedule(&sh.ch, 2);
	while (!sh.woken)
		cv_wait(&sh.cv, &sh.lock);
	mutex_exit(&sh.lock);
	mutex_exit(&sh.held);

	callout_halt(&sh.ch, NULL);
	callout_destroy(&sh.ch);
	cv_destroy(&sh.cv);
	mutex_destroy(&sh.lock);
	mutex_destroy(&sh.held);
	strlcpy(result, "ok", sizeof(result));
}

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
	strlcpy(result, "started", sizeof(result));
	switch (n) {
	case 1:	test_halt_moved();	break;
	case 2:	test_sleepheld();	break;
	default:
		/* From 100 on: the tests of callouts with a lock. */
		if (n >= 100 && n < 100 + CALLOUT_LOCK_NTESTS) {
			const char *msg = callout_lock_tests[n - 100].fn();

			strlcpy(result, msg != NULL ? msg : "ok",
			    sizeof(result));
			break;
		}
		strlcpy(result, "no such test", sizeof(result));
		error = EINVAL;
	}
	mutex_exit(&run_lock);
	tester_end();
	return error;
}

static int
callout_tester_modcmd(modcmd_t cmd, void *arg __unused)
{
	const struct sysctlnode *rnode;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&run_lock, MUTEX_DEFAULT, IPL_NONE);
		error = sysctl_createv(&clog, 0, NULL, &rnode,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "callout_test",
		    SYSCTL_DESCR("callout(9) test"),
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
			    CTLTYPE_INT, "run",
			    SYSCTL_DESCR("Run the test of this number"),
			    sysctl_run, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT, CTLTYPE_STRING, "result",
			    SYSCTL_DESCR("Outcome of the last test"),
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
