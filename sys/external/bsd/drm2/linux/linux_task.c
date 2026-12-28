/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Linux tasks: `current', task_struct, and struct pid.
 *
 * Every lwp that evaluates `current' gets a task_struct, allocated on
 * first use and kept as lwp-specific data until the lwp exits.  Tasks
 * are refcounted (get/put_task_struct): the lwp holds one reference,
 * kthread_run another until kthread_stop.  Each
 * process gets one more task, its group_leader, kept as proc-specific
 * data; it owns the process's struct pid.  When the process exits, the
 * pid stops naming it (pid_task() answers NULL) but lives on while
 * referenced.  Tasks and pids are freed after an RCU grace period,
 * because Linux code dereferences them under rcu_read_lock.
 *
 * Creating a task needs a sleepable context (lwp_setspecific, and
 * proc_getspecific's lock).  The rare first use of `current' in an
 * atomic context gets a shared placeholder task instead, not cached.
 * Lookups afterwards are lock-free.
 *
 * Limitation: NetBSD records the exit signal (p_xsig) only after the
 * process's files are closed, so code closing files at exit sees
 * PF_EXITING but not yet exit_code == SIGKILL.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/cpu.h>
#include <sys/intr.h>
#include <sys/kmem.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/pserialize.h>
#include <sys/signalvar.h>
#include <sys/specificdata.h>
#include <sys/systm.h>

#include <linux/irqflags.h>
#include <linux/mm_types.h>
#include <linux/pid.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/sched/mm.h>
#include <linux/slab.h>
#include <linux/workqueue.h>

static specificdata_key_t task_lwp_key = -1;
static specificdata_key_t task_proc_key = -1;
static kmutex_t task_lock;		/* creation of process tasks */

/* The placeholder, for atomic contexts and allocation failures.  */
static struct task_struct unknown_task;
static struct pid unknown_pid = {
	.count = 1,
	.nr = 0,
	.task = &unknown_task,
	.p_static = true,
};
static struct task_struct unknown_task = {
	.comm = "?",
	.group_leader = &unknown_task,
	.t_pid = &unknown_pid,
	.t_static = true,
};

static void
task_sleep_init(struct task_struct *t)
{

	t->__state = TASK_RUNNING;
	mutex_init(&t->t_sleep_lock, MUTEX_DEFAULT, IPL_SCHED);
	cv_init(&t->t_sleep_cv, "lnxtask");
}

static void
task_free_cb(struct rcu_head *rcu)
{
	struct task_struct *t = container_of(rcu, struct task_struct, t_rcu);

	cv_destroy(&t->t_sleep_cv);
	mutex_destroy(&t->t_sleep_lock);
	if (t->t_vma != NULL)
		kmem_free(t->t_vma, sizeof(*t->t_vma));

	kmem_free(t, sizeof(*t));
}

/*
 * put_task_struct(t)
 *
 *	Drop a reference to t, freeing it after RCU with the last one.
 */
void
put_task_struct(struct task_struct *t)
{

	if (t->t_static)
		return;
	membar_release();
	if (atomic_dec_uint_nv(&t->t_refs) != 0)
		return;
	membar_acquire();
	call_rcu(&t->t_rcu, task_free_cb);
}

static void
pid_free_cb(struct rcu_head *rcu)
{
	struct pid *pid = container_of(rcu, struct pid, rcu);

	kmem_free(pid, sizeof(*pid));
}

/*
 * put_pid(pid)
 *
 *	Drop a reference to pid, freeing it after RCU with the last one.
 *	NULL is allowed.
 */
void
put_pid(struct pid *pid)
{

	if (pid == NULL || pid->p_static)
		return;
	membar_release();
	if (atomic_dec_uint_nv(&pid->count) != 0)
		return;
	membar_acquire();
	call_rcu(&pid->rcu, pid_free_cb);
}

/*
 * pid_task(pid, type)
 *
 *	The task pid names, or NULL if its process has exited.  For
 *	PIDTYPE_TGID (and PIDTYPE_PID, as pids here name processes) the
 *	process's group_leader.  Caller holds rcu_read_lock to use it.
 */
struct task_struct *
pid_task(struct pid *pid, enum pid_type type)
{

	KASSERT(type == PIDTYPE_TGID || type == PIDTYPE_PID);
	if (pid == NULL)
		return NULL;
	return atomic_load_consume(&pid->task);
}

/*
 * get_pid_task(pid, type)
 *
 *	As pid_task, and a reference to the task (put_task_struct).
 */
struct task_struct *
get_pid_task(struct pid *pid, enum pid_type type)
{
	struct task_struct *t;
	unsigned old, new;

	rcu_read_lock();
	t = pid_task(pid, type);
	if (t != NULL && !t->t_static) {
		/* Not if the last reference has gone: it waits for us only. */
		for (old = atomic_load_relaxed(&t->t_refs);; old = new) {
			if (old == 0) {
				t = NULL;
				break;
			}
			new = atomic_cas_uint(&t->t_refs, old, old + 1);
			if (new == old)
				break;
		}
	}
	rcu_read_unlock();
	return t;
}

/*
 * The live process that t is a task of, or NULL.  A process with the same
 * number that came later has another task.
 */
static struct proc *
task_find_proc(const struct task_struct *t)
{
	struct proc *p;

	KASSERT(mutex_owned(&proc_lock));
	if (t->t_static || (p = proc_find(t->tgid)) == NULL ||
	    proc_getspecific(p, task_proc_key) != t->group_leader)
		return NULL;
	return p;
}

/*
 * find_get_pid(nr)
 *
 *	The struct pid of process nr, with a reference, or NULL.  A process
 *	that has never used a Linux driver has none, and is not found.
 */
struct pid *
find_get_pid(pid_t nr)
{
	struct task_struct *t;
	struct pid *pid = NULL;
	struct proc *p;

	mutex_enter(&proc_lock);
	if ((p = proc_find(nr)) != NULL && p->p_pid == nr &&
	    (t = proc_getspecific(p, task_proc_key)) != NULL)
		pid = get_pid(t->t_pid);
	mutex_exit(&proc_lock);
	return pid;
}

/*
 * get_task_mm(t)
 *
 *	The address space of t's process, with a reference (mmput), or NULL
 *	if the process has exited or t is a kernel thread's.
 */
struct vmspace *
get_task_mm(struct task_struct *t)
{
	struct vmspace *vm = NULL;
	struct proc *p;

	mutex_enter(&proc_lock);
	p = task_find_proc(t);
	if (p != NULL && (p->p_flag & PK_SYSTEM) == 0 &&
	    proc_vmspace_getref(p, &vm) != 0)
		vm = NULL;
	mutex_exit(&proc_lock);
	return vm;
}

struct task_mmput {
	struct work_struct	tm_work;
	struct vmspace		*tm_vm;
};

static void
task_mmput_work(struct work_struct *work)
{
	struct task_mmput *tm = container_of(work, struct task_mmput, tm_work);

	uvmspace_free(tm->tm_vm);
	kfree(tm);
}

/*
 * mmput(vm)
 *
 *	Give a reference from mmget or get_task_mm back.  If the process
 *	has exited meanwhile and this is the last one, everything is unmapped
 *	and drivers are told (mmu_notifier); a driver that calls this with a
 *	lock held, or from the work that it would then wait for, cannot have
 *	that happen here.  So it is left to a worker.
 */
void
mmput(struct vmspace *vm)
{
	struct task_mmput *tm;
	unsigned old, new;

	membar_release();	/* as uvmspace_free */
	for (old = (unsigned)atomic_load_relaxed(&vm->vm_refcnt); old > 1; old = new) {
		new = atomic_cas_uint((volatile unsigned *)&vm->vm_refcnt,
		    old, old - 1);
		if (new == old)
			return;
	}
	tm = kmalloc(sizeof(*tm), GFP_KERNEL|__GFP_NOFAIL);
	INIT_WORK(&tm->tm_work, task_mmput_work);
	tm->tm_vm = vm;
	queue_work(system_unbound_wq, &tm->tm_work);
}

/*
 * Signals
 */

struct task_signal {
	struct work_struct	ts_work;
	struct task_struct	*ts_task;
	int			ts_signo;
};

static void
task_signal(struct task_struct *t, int signo)
{
	struct proc *p;

	mutex_enter(&proc_lock);
	if ((p = task_find_proc(t)) != NULL && (p->p_flag & PK_SYSTEM) == 0)
		psignal(p, signo);
	mutex_exit(&proc_lock);
}

static void
task_signal_work(struct work_struct *work)
{
	struct task_signal *ts = container_of(work, struct task_signal,
	    ts_work);

	task_signal(ts->ts_task, ts->ts_signo);
	put_task_struct(ts->ts_task);
	kfree(ts);
}

int
send_sig(int signo, struct task_struct *t, int priv __unused)
{
	struct task_signal *ts;

	if (linux_can_sleep()) {
		task_signal(t, signo);
		return 0;
	}
	ts = kmalloc(sizeof(*ts), GFP_ATOMIC);
	if (ts == NULL) {
		printf("linux: no memory to send signal %d to process %d\n",
		    signo, (int)t->tgid);
		return -ENOMEM;
	}
	INIT_WORK(&ts->ts_work, task_signal_work);
	ts->ts_task = get_task_struct(t);
	ts->ts_signo = signo;
	schedule_work(&ts->ts_work);
	return 0;
}

static void	task_refresh(struct task_struct *);

bool
linux_can_sleep(void)
{

	if (cold)
		return true;
	if (cpu_intr_p() || cpu_softintr_p() ||
	    !pserialize_not_in_read_section() || curlwp->l_nopreempt != 0)
		return false;
#ifndef _RUMPKERNEL
	/* Rump's mutexes do not count held spin mutexes per CPU. */
	if (!MUTEX_NO_SPIN_ACTIVE_P(curcpu()))
		return false;
#endif
	return true;
}

/* proc-specific data destructor: the process is gone.  */
static void
proc_task_dtor(void *cookie)
{
	struct task_struct *t = cookie;

	atomic_store_release(&t->t_pid->task, NULL);
	atomic_store_relaxed(&t->mm, NULL);
	put_pid(t->t_pid);
	put_task_struct(t);
}

/* lwp-specific data destructor: the lwp is gone.  */
static void
lwp_task_dtor(void *cookie)
{
	struct task_struct *t = cookie;

	put_task_struct(t);
}

static void
task_set_comm(struct task_struct *t, const char *name)
{

	strlcpy(t->comm, name, sizeof(t->comm));
}

/* The process's task, made if need be.  Caller can sleep.  */
static struct task_struct *
proc_task(struct proc *p)
{
	struct task_struct *t;
	struct pid *pid;

	t = proc_getspecific(p, task_proc_key);
	if (t != NULL)
		return t;

	mutex_enter(&task_lock);
	t = proc_getspecific(p, task_proc_key);
	if (t == NULL) {
		t = kmem_zalloc(sizeof(*t), KM_SLEEP);
		pid = kmem_zalloc(sizeof(*pid), KM_SLEEP);
		pid->count = 1;		/* the process's own reference */
		pid->nr = p->p_pid;
		pid->task = t;
		t->t_refs = 1;		/* the process's */
		t->pid = t->tgid = p->p_pid;
		t->group_leader = t;
		t->t_proc = p;
		t->t_pid = pid;
		INIT_LIST_HEAD(&t->t_fd_reserved);
		task_sleep_init(t);
		task_set_comm(t, p->p_comm);
		if (p == &proc0)
			t->flags |= PF_KTHREAD|PF_NOFREEZE;
		proc_setspecific(p, task_proc_key, t);
	}
	mutex_exit(&task_lock);

	return t;
}

/*
 * linux_task_alloc(p)
 *
 *	Make a task for a thread of p, with one reference for the caller.
 *	Caller can sleep.  Attach it to the thread with linux_task_set,
 *	from the thread.
 */
struct task_struct *
linux_task_alloc(struct proc *p)
{
	struct task_struct *t;

	t = kmem_zalloc(sizeof(*t), KM_SLEEP);
	t->t_proc = p;
	t->group_leader = proc_task(p);
	t->pid = t->tgid = p->p_pid;
	t->t_refs = 1;
	INIT_LIST_HEAD(&t->t_fd_reserved);
	task_sleep_init(t);
	return t;
}

/*
 * linux_task_set(t)
 *
 *	Make t the task of the current lwp, which has none yet, taking a
 *	reference for the lwp (dropped when it exits).  As on Linux, its
 *	pid is then the thread's number and its tgid the process's; they
 *	are the same in a process's first thread.
 */
void
linux_task_set(struct task_struct *t)
{

	KASSERT(t->t_proc == curproc);
	KASSERT(lwp_getspecific(task_lwp_key) == NULL);
	t->t_lwp = curlwp;
	t->pid = curlwp->l_lid;
	get_task_struct(t);
	lwp_setspecific(task_lwp_key, t);
	task_refresh(t);
}

/* Bring the fields Linux code reads up to date.  Owner only.  */
static void
task_refresh(struct task_struct *t)
{
	struct lwp *l = t->t_lwp;
	struct proc *p = t->t_proc;
	unsigned flags = t->flags & ~(PF_EXITING|PF_KTHREAD|PF_NOFREEZE);

	/*
	 * Exec replaces the vmspace: read it each time.  A process that
	 * exits gives its own up and borrows the kernel's: on Linux it
	 * has none while its mappings are closed.
	 */
	if (l->l_flag & LW_SYSTEM) {
		t->mm = t->t_use_mm;
	} else {
		t->mm = p->p_vmspace == proc0.p_vmspace ? NULL : p->p_vmspace;
		if (atomic_load_relaxed(&t->group_leader->mm) != t->mm)
			atomic_store_relaxed(&t->group_leader->mm, t->mm);
	}
	if (l->l_flag & LW_SYSTEM) {
		flags |= PF_KTHREAD|PF_NOFREEZE;
		if (l->l_name != NULL)
			task_set_comm(t, l->l_name);
	} else {
		task_set_comm(t, p->p_comm);
	}
	if (p->p_sflag & PS_WEXIT) {
		flags |= PF_EXITING;
		/* Linux encoding: a signal number, or a status << 8.  */
		t->exit_code = p->p_xsig ? p->p_xsig : (p->p_xexit << 8);
	} else {
		t->exit_code = 0;
	}
	t->flags = flags;
}

/*
 * get_current()
 *
 *	The calling thread's task; Linux's `current'.
 */
struct task_struct *
get_current(void)
{
	struct task_struct *t;

	if (__predict_false(cpu_intr_p()))
		return &unknown_task;

	t = lwp_getspecific(task_lwp_key);
	if (__predict_false(t == NULL)) {
		if (!linux_can_sleep())
			return &unknown_task;
		t = linux_task_alloc(curproc);
		linux_task_set(t);
		put_task_struct(t);	/* the lwp's reference remains */
	}
	task_refresh(t);
	return t;
}

/*
 * Sleeping Linux's way.  A thread announces it is going to sleep
 * (set_current_state), checks its condition, then sleeps
 * (schedule/schedule_timeout); a waker makes the condition true, then
 * wake_up_process() puts the task back to TASK_RUNNING and wakes it.
 * schedule_timeout does not sleep if the task is running again, which
 * closes the window between checking and sleeping.  Sleeps may also end
 * spuriously, as in Linux: callers loop.  The lock is a spin lock at
 * IPL_SCHED because wakeups come from fence callbacks in interrupt
 * context.
 */

void
set_current_state(unsigned state)
{
	struct task_struct *t = current;

	mutex_spin_enter(&t->t_sleep_lock);	/* also a full barrier */
	t->__state = state;
	mutex_spin_exit(&t->t_sleep_lock);
}

void
__set_current_state(unsigned state)
{

	set_current_state(state);
}

/*
 * schedule_timeout(timeout)
 *
 *	Sleep in the state set before, until woken, interrupted (if
 *	TASK_INTERRUPTIBLE) or timeout ticks pass.  Returns the ticks
 *	left (0 on timeout); MAX_SCHEDULE_TIMEOUT means forever.  The
 *	task is TASK_RUNNING afterwards.
 */
long
schedule_timeout(long timeout)
{
	struct task_struct *t = current;
	unsigned start, elapsed;
	int ticks, error = 0;

	KASSERT(timeout >= 0);
	KASSERTMSG(!t->t_static, "sleeping without a task (atomic context?)");

	if (__predict_false(cold)) {
		/* Early boot: no sleeping; delay instead.  */
		if (timeout != MAX_SCHEDULE_TIMEOUT)
			DELAY(MIN((unsigned long)timeout,
			    (unsigned long)INT_MAX / 1000000) * 1000000 / hz);
		__set_current_state(TASK_RUNNING);
		return 0;
	}

	ticks = timeout >= MAX_SCHEDULE_TIMEOUT ? 0 :
	    (int)MAX(1, MIN(timeout, INT_MAX));
	start = getticks();

	mutex_spin_enter(&t->t_sleep_lock);
	if (t->__state != TASK_RUNNING) {
		if (t->__state & TASK_INTERRUPTIBLE)
			error = cv_timedwait_sig(&t->t_sleep_cv,
			    &t->t_sleep_lock, ticks);
		else
			error = cv_timedwait(&t->t_sleep_cv,
			    &t->t_sleep_lock, ticks);
	}
	t->__state = TASK_RUNNING;
	mutex_spin_exit(&t->t_sleep_lock);

	if (timeout >= MAX_SCHEDULE_TIMEOUT)
		return MAX_SCHEDULE_TIMEOUT;
	/*
	 * Timed out: 0, whatever the tick counter says -- it may not
	 * have visibly advanced yet when a one-tick wait expires.
	 */
	if (error == EWOULDBLOCK)
		return 0;
	elapsed = getticks() - start;
	return timeout - MIN((unsigned long)timeout, elapsed);
}

/*
 * A task that is not about to sleep lets others run.  Loops that wait for
 * hardware count on that: what they wait for may need this CPU.
 */
void
schedule(void)
{

	KASSERTMSG(!current->t_static, "no task to let others run");
	if (current->__state == TASK_RUNNING && !cold) {
		yield();
		return;
	}
	(void)schedule_timeout(MAX_SCHEDULE_TIMEOUT);
}

/*
 * wake_up_state(t, state)
 *
 *	If t is sleeping (or about to) in one of the given states, make
 *	it TASK_RUNNING and wake it.  Returns 1 if it did.  Any context.
 */
int
wake_up_state(struct task_struct *t, unsigned state)
{
	int woken = 0;

	if (t->t_static)
		return 0;
	mutex_spin_enter(&t->t_sleep_lock);
	if (t->__state != TASK_RUNNING && (t->__state & state) != 0) {
		t->__state = TASK_RUNNING;
		cv_broadcast(&t->t_sleep_cv);
		woken = 1;
	}
	mutex_spin_exit(&t->t_sleep_lock);
	return woken;
}

int
wake_up_process(struct task_struct *t)
{

	return wake_up_state(t, TASK_NORMAL);
}

int
linux_sched_init(void)
{
	int error;

	mutex_init(&task_lock, MUTEX_DEFAULT, IPL_NONE);
	INIT_LIST_HEAD(&unknown_task.t_fd_reserved);
	task_sleep_init(&unknown_task);
	error = lwp_specific_key_create(&task_lwp_key, lwp_task_dtor);
	if (error)
		goto fail0;
	error = proc_specific_key_create(&task_proc_key, proc_task_dtor);
	if (error)
		goto fail1;
	return 0;

fail1:	lwp_specific_key_delete(task_lwp_key);
	task_lwp_key = -1;
fail0:	mutex_destroy(&task_lock);
	return error;
}

void
linux_sched_fini(void)
{

	flush_workqueue(system_wq);		/* task_signal_work */
	flush_workqueue(system_unbound_wq);	/* task_mmput_work */
	/* Deleting the keys runs the destructors for every lwp and proc.  */
	lwp_specific_key_delete(task_lwp_key);
	proc_specific_key_delete(task_proc_key);
	task_lwp_key = task_proc_key = -1;
	rcu_barrier();
	mutex_destroy(&task_lock);
}

/*
 * local_irq_disable, local_irq_enable
 *
 *	Linux's interrupts-off section without a flags variable.  The
 *	level to return to is kept per CPU: with the level raised the
 *	LWP neither sleeps nor moves, and an interrupt handler that
 *	enters such a section itself leaves it before it returns.  As
 *	on Linux the sections do not count: one enable ends them.
 */
static struct linux_irq_off {
	int	lio_s;
	bool	lio_off;
} linux_irq_off[MAXCPUS] __cacheline_aligned;

void
local_irq_disable(void)
{
	struct linux_irq_off *lio;
	int s;

	s = splvm();
	lio = &linux_irq_off[cpu_index(curcpu())];
	if (!lio->lio_off) {
		lio->lio_s = s;
		lio->lio_off = true;
	}
}

void
local_irq_enable(void)
{
	struct linux_irq_off *lio = &linux_irq_off[cpu_index(curcpu())];

	if (lio->lio_off) {
		lio->lio_off = false;
		splx(lio->lio_s);
	}
}

bool
irqs_disabled(void)
{
	bool off;

	if (cpu_intr_p())
		return true;
	kpreempt_disable();
	off = linux_irq_off[cpu_index(curcpu())].lio_off;
#ifndef _RUMPKERNEL	/* no interrupt levels, and mutexes that count none */
	if (curcpu()->ci_mtx_count != 0)
		off = true;
#endif
	kpreempt_enable();
	return off;
}

/*
 * local_bh_disable, local_bh_enable
 *
 *	No softint runs on this CPU in between.  Without that, a tasklet
 *	(a softint, which preempts any thread) that spins for something
 *	the interrupted thread holds would spin forever.  The depth and
 *	the level to return to are kept per CPU, as above: the LWP does
 *	not move, and whatever interrupts it leaves the sections it
 *	enters before it returns.  The last enable runs what is pending.
 */
static struct linux_bh_off {
	int	lbo_s;
	u_int	lbo_depth;
} linux_bh_off[MAXCPUS] __cacheline_aligned;

void
local_bh_disable(void)
{
	struct linux_bh_off *lbo;
	int s;

	s = splsoftserial();
	lbo = &linux_bh_off[cpu_index(curcpu())];
	if (lbo->lbo_depth++ == 0)
		lbo->lbo_s = s;
}

void
local_bh_enable(void)
{
	struct linux_bh_off *lbo = &linux_bh_off[cpu_index(curcpu())];

	KASSERTMSG(lbo->lbo_depth > 0, "not disabled, or slept since");
	if (--lbo->lbo_depth == 0)
		splx(lbo->lbo_s);
}
