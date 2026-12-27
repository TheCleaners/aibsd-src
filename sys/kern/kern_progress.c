/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Progress of programs, measured with counters that run all the time and
 * that nobody has to reserve: instructions, clock cycles, and cycles of a
 * clock of constant rate.  Instructions per constant cycle is what a program
 * achieves on a CPU, whatever holds it back there: the clock, the cache, or
 * who runs next to it.
 *
 * The counters are read at the clock tick, not at each switch.  What they
 * counted since the last tick goes to the LWP that runs now, if only its
 * process ran in between.  The CPU's counters stand still while it idles, so
 * the time a program slept doesn't matter.  Interrupts count as part of it.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/kauth.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/progress.h>
#include <sys/sched.h>
#include <sys/sdt.h>
#include <sys/sysctl.h>
#include <sys/xcall.h>

u_int progress_on __read_mostly;
static u_int progress_large __read_mostly;	/* size of the largest cache */
static const struct progress_ops *progress_ops __read_mostly;

/* Only the CPU that runs the LWP writes; anyone may read. */
#ifdef __HAVE_ATOMIC64_LOADSTORE
#define	PG_LOAD(p)	atomic_load_relaxed(p)
#define	PG_STORE(p, v)	atomic_store_relaxed(p, v)
#else
#define	PG_LOAD(p)	(*(p))
#define	PG_STORE(p, v)	(*(p) = (v))
#endif

static void
progress_add(struct progress *to, const struct progress *pg)
{

	PG_STORE(&to->pg_ins, to->pg_ins + pg->pg_ins);
	PG_STORE(&to->pg_act, to->pg_act + pg->pg_act);
	PG_STORE(&to->pg_ref, to->pg_ref + pg->pg_ref);
	PG_STORE(&to->pg_stall, to->pg_stall + pg->pg_stall);
	PG_STORE(&to->pg_mem, to->pg_mem + pg->pg_mem);
	PG_STORE(&to->pg_near, to->pg_near + pg->pg_near);
	PG_STORE(&to->pg_large, to->pg_large + pg->pg_large);
}

/*
 * The CPU is about to run "l".  Called by mi_switch() at IPL_SCHED.
 */
void
progress_switch(struct cpu_info *ci, const struct lwp *l)
{
	struct schedstate_percpu * const spc = &ci->ci_schedstate;

	if ((l->l_flag & LW_IDLE) == 0 && (l->l_pflag & LP_INTR) == 0 &&
	    l->l_proc != spc->spc_pgproc)
		spc->spc_pgproc = NULL;
}

/*
 * The clock tick, on each CPU.  An idle CPU goes on with what it has.
 */
void
progress_tick(struct cpu_info *ci)
{
	struct schedstate_percpu * const spc = &ci->ci_schedstate;
	struct lwp * const l = ci->ci_onproc;
	struct progress now, d;

	if ((l->l_flag & LW_IDLE) != 0)
		return;

	(*progress_ops->po_read)(&now);
	if (spc->spc_pgproc == l->l_proc) {
		d.pg_ins = now.pg_ins - spc->spc_pglast.pg_ins;
		d.pg_act = now.pg_act - spc->spc_pglast.pg_act;
		d.pg_ref = now.pg_ref - spc->spc_pglast.pg_ref;
		d.pg_stall = now.pg_stall - spc->spc_pglast.pg_stall;
		d.pg_mem = now.pg_mem - spc->spc_pglast.pg_mem;
		d.pg_near = now.pg_near - spc->spc_pglast.pg_near;
		d.pg_large = ci->ci_llc != NULL &&
		    ci->ci_llc->llc_kb == progress_large ? d.pg_ref : 0;
		/* No CPU gets here without an instruction: it slept (S3). */
		if (d.pg_ins == 0)
			(*progress_ops->po_enable)();
		/* A counter somebody set back says nothing. */
		if ((int64_t)d.pg_ins > 0 && (int64_t)d.pg_act > 0 &&
		    (int64_t)d.pg_ref > 0 && (int64_t)d.pg_stall >= 0 &&
		    (int64_t)d.pg_mem >= 0 && (int64_t)d.pg_near >= 0) {
			progress_add(&l->l_progress, &d);
			PG_STORE(&spc->spc_pgact, spc->spc_pgact + d.pg_act);
			PG_STORE(&spc->spc_pgref, spc->spc_pgref + d.pg_ref);
		}
	}
	spc->spc_pglast = now;
	spc->spc_pgproc = l->l_proc;
}

/*
 * The process keeps what its LWP did.  With the LWP coming off p_lwps, so
 * that the sum never goes back.
 */
void
progress_lwp_exit(struct proc *p, struct lwp *l)
{

	KASSERT(mutex_owned(p->p_lock));

	progress_add(&p->p_progress, &l->l_progress);
}

static void
progress_enable_xc(void *arg1, void *arg2)
{
	struct cpu_info *ci;
	int s;

	(*progress_ops->po_enable)();
	s = splsched();
	ci = curcpu();
	ci->ci_schedstate.spc_pgproc = NULL;
	splx(s);
}

/*
 * The CPUs have counters.  Called once, before the user can turn them on.
 */
void
progress_attach(const struct progress_ops *po)
{

	KASSERT(progress_ops == NULL);
	atomic_store_release(&progress_ops, po);
}

/*
 * Start to measure, if the CPUs can.
 */
int
progress_start(void)
{
	const struct cpu_llc *llc;
	u_int large = 0;

	if (atomic_load_consume(&progress_ops) == NULL)
		return SET_ERROR(EOPNOTSUPP);
	if ((llc = cpu_llcs) != NULL) {
		do {
			large = MAX(large, llc->llc_kb);
		} while ((llc = llc->llc_next) != cpu_llcs);
	}
	progress_large = large;
	xc_wait(xc_broadcast(0, progress_enable_xc, NULL, NULL));
	atomic_store_relaxed(&progress_on, 1);
	return 0;
}

/*
 * The clock cycles of a CPU, and those of the constant rate in the same
 * time: how fast it ran.
 */
void
progress_clock(const struct cpu_info *ci, uint64_t *act, uint64_t *ref)
{

	*act = PG_LOAD(&ci->ci_schedstate.spc_pgact);
	*ref = PG_LOAD(&ci->ci_schedstate.spc_pgref);
}

/*
 * Whether the CPUs count how long programs wait for data, and from where
 * it comes.
 */
bool
progress_memory(void)
{
	const struct progress_ops *po = atomic_load_consume(&progress_ops);

	return po != NULL && po->po_mem;
}

/*
 * What an LWP has got done, which may be running.
 */
void
progress_get(const struct lwp *l, struct progress *pg)
{

	pg->pg_ins = PG_LOAD(&l->l_progress.pg_ins);
	pg->pg_act = PG_LOAD(&l->l_progress.pg_act);
	pg->pg_ref = PG_LOAD(&l->l_progress.pg_ref);
	pg->pg_stall = PG_LOAD(&l->l_progress.pg_stall);
	pg->pg_mem = PG_LOAD(&l->l_progress.pg_mem);
	pg->pg_near = PG_LOAD(&l->l_progress.pg_near);
	pg->pg_large = PG_LOAD(&l->l_progress.pg_large);
}

static int
sysctl_progress(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	u_int on = atomic_load_relaxed(&progress_on);
	int error;

	node.sysctl_data = &on;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	if (on > 1)
		return SET_ERROR(EINVAL);
	if (on != 0)
		return progress_start();
	if (sched_home_active())
		return SET_ERROR(EBUSY);
	atomic_store_relaxed(&progress_on, 0);
	return 0;
}

/*
 * kern.proc_progress.PID: that of a process, to those who may see its
 * environment.  What a program computes shows in how fast it does.
 */
static int
sysctl_proc_progress(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	struct progress sum, one;
	struct proc *p;
	struct lwp *t;
	int error;

	if (namelen == 1 && name[0] == CTL_QUERY)
		return sysctl_query(SYSCTLFN_CALL(rnode));
	if (namelen != 1 || newp != NULL)
		return SET_ERROR(EINVAL);

	mutex_enter(&proc_lock);
	if ((p = proc_find(name[0])) == NULL) {
		mutex_exit(&proc_lock);
		return SET_ERROR(ESRCH);
	}
	mutex_enter(p->p_lock);
	mutex_exit(&proc_lock);
	error = kauth_authorize_process(l->l_cred, KAUTH_PROCESS_CANSEE, p,
	    KAUTH_ARG(KAUTH_REQ_PROCESS_CANSEE_ENV), NULL, NULL);
	if (error) {
		mutex_exit(p->p_lock);
		return error;
	}
	sum = p->p_progress;
	LIST_FOREACH(t, &p->p_lwps, l_sibling) {
		progress_get(t, &one);
		progress_add(&sum, &one);
	}
	mutex_exit(p->p_lock);

	node.sysctl_data = &sum;
	node.sysctl_size = sizeof(sum);
	return sysctl_lookup(oname, 0, oldp, oldlenp, NULL, 0, oname, l, &node);
}

SYSCTL_SETUP(sysctl_progress_setup, "progress of programs")
{

	sysctl_createv(clog, 0, NULL, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT, "progress",
	    SYSCTL_DESCR("Measure the progress of programs"),
	    sysctl_progress, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, NULL, NULL,
	    CTLFLAG_PERMANENT, CTLTYPE_STRUCT, "proc_progress",
	    SYSCTL_DESCR("Progress of a process, as measured"),
	    sysctl_proc_progress, 0, NULL, sizeof(struct progress),
	    CTL_KERN, CTL_CREATE, CTL_EOL);
}
