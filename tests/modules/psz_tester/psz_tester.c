/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * psz_tester: drive pserialize_defer() from every CPU at once.
 *
 * Readers on every CPU enter read sections, pick up the current object
 * and check it stays alive until they leave.  Writers replace the
 * object and defer the old one's "free".  A deferred callback only
 * marks the object dead and parks it; it is really freed at the end,
 * after pserialize_defer_barrier(), so a premature callback shows as a
 * reader seeing a dead object rather than as memory corruption.
 * The load threads are time-shared, below kernel threads: they occupy
 * every CPU but leave the reclaimer and the waiting caller room.
 *
 * kern.psz_test.run=<ms>	run, deferring as designed
 * kern.psz_test.early=<ms>	run, "freeing" at once (must be caught)
 * kern.psz_test.nogp=<ms>	run, deferring, with the kernel's batches
 *				run without their grace period (DIAGNOSTIC
 *				kernels; must be caught)
 * kern.psz_test.result		"ok seen=... deferred=... freed=..." or
 *				"FAIL ..." or "skip ..."
 *
 * Before the final barrier every deferred free must have run on its
 * own within two seconds: the reclaimer was woken by the pushes.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/ksyms.h>
#include <sys/kthread.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/condvar.h>
#include <sys/pserialize.h>
#include <sys/sysctl.h>

#define	PSZT_LIVE	0x4c495645u
#define	PSZT_DEAD	0x44454144u
#define	PSZT_WRITERS	2

struct pszt_obj {
	struct pserialize_cb	po_cb;
	struct pszt_obj		*po_self;
	volatile uint32_t	po_magic;
	struct pszt_obj		*po_grave;	/* parked after "free" */
};

static struct pszt_obj *volatile pszt_cur;
static struct pszt_obj *volatile pszt_graveyard;
static volatile bool pszt_stop;
static volatile bool pszt_early;
static volatile uint64_t pszt_seen, pszt_bad, pszt_deferred, pszt_freed;
static unsigned pszt_running;
static kmutex_t pszt_lock;
static kcondvar_t pszt_cv;
static char pszt_result[128] = "none";

static struct pszt_obj *
pszt_new(void)
{
	struct pszt_obj *po = kmem_zalloc(sizeof(*po), KM_SLEEP);

	po->po_self = po;
	po->po_magic = PSZT_LIVE;
	return po;
}

static void
pszt_bury(struct pszt_obj *po)
{
	struct pszt_obj *head;

	po->po_magic = PSZT_DEAD;
	do {
		head = pszt_graveyard;
		po->po_grave = head;
		membar_release();
	} while (atomic_cas_ptr(&pszt_graveyard, head, po) != head);
	atomic_inc_64(&pszt_freed);
}

static void
pszt_free_cb(struct pserialize_cb *cb)
{

	pszt_bury(container_of(cb, struct pszt_obj, po_cb));
}

static void
pszt_done(void)
{

	mutex_enter(&pszt_lock);
	if (--pszt_running == 0)
		cv_broadcast(&pszt_cv);
	mutex_exit(&pszt_lock);
	kthread_exit(0);
}

static void
pszt_reader(void *arg)
{
	struct pszt_obj *po;
	unsigned i;
	int s;

	while (!pszt_stop) {
		s = pserialize_read_enter();
		po = atomic_load_consume(&pszt_cur);
		if (po->po_self != po || po->po_magic != PSZT_LIVE)
			atomic_inc_64(&pszt_bad);
		for (i = 0; i < 64; i++)	/* hold it a little */
			__insn_barrier();
		if (po->po_self != po || po->po_magic != PSZT_LIVE)
			atomic_inc_64(&pszt_bad);
		pserialize_read_exit(s);
		atomic_inc_64(&pszt_seen);
		preempt_point();
	}
	pszt_done();
}

static void
pszt_writer(void *arg)
{
	struct pszt_obj *po, *old;

	while (!pszt_stop) {
		po = pszt_new();
		membar_release();	/* po initialised before published */
		old = atomic_swap_ptr(&pszt_cur, po);
		atomic_inc_64(&pszt_deferred);
		if (pszt_early)
			pszt_bury(old);		/* the bug the test must see */
		else
			pserialize_defer(&old->po_cb, pszt_free_cb);
		preempt_point();
	}
	pszt_done();
}

static int
pszt_run(int ms, int mode)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	struct pszt_obj *po, *next;
	volatile bool *skip = NULL;
	unsigned long addr;
	bool drained;
	int error, i;
	bool early = mode == 2;

	if (mode == 3) {
		if (ksyms_getval_unlocked(NULL, "pserialize_defer_skip_grace",
		    NULL, &addr, KSYMS_EXTERN) != 0) {
			snprintf(pszt_result, sizeof(pszt_result),
			    "skip: kernel without the grace-period hook");
			return 0;
		}
		skip = (volatile bool *)addr;
		*skip = true;
	}

	pszt_stop = false;
	pszt_early = early;
	pszt_seen = pszt_bad = pszt_deferred = pszt_freed = 0;
	pszt_cur = pszt_new();
	pszt_running = 0;

	for (CPU_INFO_FOREACH(cii, ci)) {
		mutex_enter(&pszt_lock);
		pszt_running++;
		mutex_exit(&pszt_lock);
		error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_TS, ci,
		    pszt_reader, NULL, NULL, "psztr%u", cpu_index(ci));
		if (error)
			panic("psz_tester: reader: %d", error);
	}
	for (i = 0; i < PSZT_WRITERS; i++) {
		mutex_enter(&pszt_lock);
		pszt_running++;
		mutex_exit(&pszt_lock);
		error = kthread_create(PRI_NONE, KTHREAD_MPSAFE | KTHREAD_TS, NULL,
		    pszt_writer, NULL, NULL, "psztw%d", i);
		if (error)
			panic("psz_tester: writer: %d", error);
	}

	kpause("psztrun", false, mstohz(ms), NULL);
	pszt_stop = true;
	mutex_enter(&pszt_lock);
	while (pszt_running > 0)
		cv_wait(&pszt_cv, &pszt_lock);
	mutex_exit(&pszt_lock);

	/* The pushes alone must get every deferred free run. */
	for (i = 0; i < 200 && pszt_freed != pszt_deferred; i++)
		kpause("psztdrn", false, MAX(1, mstohz(10)), NULL);
	drained = pszt_freed == pszt_deferred;

	/* Every deferred callback queued so far has run after this. */
	pserialize_defer_barrier();
	if (skip != NULL)
		*skip = false;

	snprintf(pszt_result, sizeof(pszt_result),
	    "%s seen=%" PRIu64 " bad=%" PRIu64 " deferred=%" PRIu64
	    " freed=%" PRIu64 " drained=%s",
	    (pszt_bad == 0 && pszt_freed == pszt_deferred && drained) ?
	    "ok" : "FAIL",
	    pszt_seen, pszt_bad, pszt_deferred, pszt_freed,
	    drained ? "yes" : "no");

	/* No reader runs any more: really free. */
	for (po = pszt_graveyard; po != NULL; po = next) {
		next = po->po_grave;
		kmem_free(po, sizeof(*po));
	}
	pszt_graveyard = NULL;
	kmem_free(pszt_cur, sizeof(*pszt_cur));
	pszt_cur = NULL;
	return 0;
}

static int
pszt_sysctl(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int ms = 0, error;

	node.sysctl_data = &ms;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (ms <= 0 || ms > 60000)
		return EINVAL;
	return pszt_run(ms, node.sysctl_num);
}

static struct sysctllog *pszt_log;

MODULE(MODULE_CLASS_MISC, psz_tester, NULL);

static int
psz_tester_modcmd(modcmd_t cmd, void *arg __unused)
{
	const struct sysctlnode *rnode;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&pszt_lock, MUTEX_DEFAULT, IPL_NONE);
		cv_init(&pszt_cv, "psztest");
		error = sysctl_createv(&pszt_log, 0, NULL, &rnode,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "psz_test", NULL,
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&pszt_log, 0, &rnode, NULL,
			    CTLFLAG_READWRITE, CTLTYPE_INT, "run", NULL,
			    pszt_sysctl, 0, NULL, 0, 1, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&pszt_log, 0, &rnode, NULL,
			    CTLFLAG_READWRITE, CTLTYPE_INT, "early", NULL,
			    pszt_sysctl, 0, NULL, 0, 2, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&pszt_log, 0, &rnode, NULL,
			    CTLFLAG_READWRITE, CTLTYPE_INT, "nogp", NULL,
			    pszt_sysctl, 0, NULL, 0, 3, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&pszt_log, 0, &rnode, NULL,
			    CTLFLAG_READONLY, CTLTYPE_STRING, "result", NULL,
			    NULL, 0, pszt_result, 0, CTL_CREATE, CTL_EOL);
		if (error) {
			sysctl_teardown(&pszt_log);
			cv_destroy(&pszt_cv);
			mutex_destroy(&pszt_lock);
		}
		return error;
	case MODULE_CMD_FINI:
		sysctl_teardown(&pszt_log);
		pserialize_defer_barrier();
		cv_destroy(&pszt_cv);
		mutex_destroy(&pszt_lock);
		return 0;
	default:
		return ENOTTY;
	}
}
