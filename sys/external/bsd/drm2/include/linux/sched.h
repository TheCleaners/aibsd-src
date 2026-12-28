/*	$NetBSD: sched.h,v 1.23 2021/12/27 13:28:41 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _LINUX_SCHED_H_
#define _LINUX_SCHED_H_

#include <sys/param.h>

#include <sys/cdefs.h>
#include <sys/kernel.h>
#include <sys/lwp.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/systm.h>
#include <sys/sched.h>

#include <uvm/uvm_param.h>	/* VM_MAXUSER_ADDRESS */

#include <asm/barrier.h>
#include <asm/param.h>
#include <asm/processor.h>

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/list.h>
#include <linux/pid.h>
#include <linux/rcupdate.h>

struct seq_file;
struct linux_kthread;

#define	TASK_COMM_LEN	16

#define	MAX_SCHEDULE_TIMEOUT	(INT_MAX/2)	/* paranoia */

/*
 * Task states, for sleeping Linux's way: set_current_state(), check the
 * condition, schedule(); a waker sets the condition and calls
 * wake_up_process().  See linux_task.c.
 */
#define	TASK_RUNNING		0
#define	TASK_UNINTERRUPTIBLE	__BIT(0)
#define	TASK_INTERRUPTIBLE	__BIT(1)
#define	TASK_WAKEKILL		__BIT(2)
#define	TASK_NOLOAD		__BIT(3)
#define	TASK_KILLABLE		(TASK_WAKEKILL | TASK_UNINTERRUPTIBLE)
#define	TASK_IDLE		(TASK_UNINTERRUPTIBLE | TASK_NOLOAD)
#define	TASK_NORMAL		(TASK_INTERRUPTIBLE | TASK_UNINTERRUPTIBLE)

/* task_struct flags */
#define	PF_EXITING	0x00000004	/* process is exiting */
#define	PF_NOFREEZE	0x00008000	/* not frozen for system sleep */
#define	PF_KTHREAD	0x00200000	/* kernel thread */

/*
 * Tasks: one per thread (lwp), made on first use of `current' and freed
 * when the lwp exits; see linux_task.c.  The fields Linux code reads
 * directly are refreshed from the lwp and its process each time
 * `current' is evaluated, so they describe the calling thread.
 *
 * group_leader is a task for the whole process (its own group_leader),
 * which owns the process's struct pid.  Tasks are freed after an RCU
 * grace period, so pid_task() results may be used under rcu_read_lock.
 */
struct task_struct {
	char			comm[TASK_COMM_LEN];
	pid_t			pid;
	pid_t			tgid;
	unsigned		flags;		/* PF_* */
	unsigned		__state;	/* TASK_* */
	int			exit_code;	/* while PF_EXITING */
	struct task_struct	*group_leader;
	/* NULL for kernel threads, but see kthread_use_mm.  */
	struct vmspace		*mm;

	/* NetBSD */
	struct lwp		*t_lwp;		/* NULL for a process task */
	struct proc		*t_proc;
	struct pid		*t_pid;		/* process task only */
	struct linux_kthread	*t_kthread;	/* from kthread_run */
	volatile unsigned	t_refs;		/* get/put_task_struct */
	void			*t_ioctl_buf;	/* see <asm/uaccess.h> */
	size_t			t_ioctl_len;
	struct list_head	t_fd_reserved;	/* see linux_kfile.c */
	void			*t_vmfault;	/* see linux_mmap.c */
	struct vm_area_struct	*t_vma;		/* find_vma_intersection */
	struct vmspace		*t_use_mm;	/* kthread_use_mm */
	kmutex_t		t_sleep_lock;	/* __state; spin */
	kcondvar_t		t_sleep_cv;
	bool			t_static;	/* never freed */
	struct rcu_head		t_rcu;
};

#define	get_current	linux_get_current
#define	put_task_struct	linux_put_task_struct

struct task_struct *get_current(void);
void	put_task_struct(struct task_struct *);

static inline struct task_struct *
get_task_struct(struct task_struct *t)
{

	atomic_inc_uint(&t->t_refs);
	return t;
}
#define	current		get_current()

static inline pid_t
task_pid_nr(struct task_struct *t)
{
	return t->pid;
}

/* No pid namespaces: the pid seen from the caller's namespace.  */
static inline pid_t
task_pid_vnr(struct task_struct *t)
{
	return t->pid;
}

static inline pid_t
task_tgid_nr(struct task_struct *t)
{
	return t->tgid;
}

static inline struct pid_namespace *
task_active_pid_ns(struct task_struct *t __unused)
{
	return NULL;
}

static inline pid_t
task_pid_nr_ns(struct task_struct *t, struct pid_namespace *ns __unused)
{
	return t->pid;
}

static inline pid_t
task_tgid_nr_ns(struct task_struct *t, struct pid_namespace *ns __unused)
{
	return t->tgid;
}

/* The process's pid; reference it with get_pid to keep it.  */
static inline struct pid *
task_tgid(struct task_struct *t)
{
	return t->group_leader->t_pid;
}

static inline char *
get_task_comm(char *buf, struct task_struct *t)
{
	strlcpy(buf, t->comm, TASK_COMM_LEN);
	return buf;
}

static inline bool
same_thread_group(struct task_struct *a, struct task_struct *b)
{
	return a->group_leader == b->group_leader;
}

static inline bool
need_resched(void)
{

	return preempt_needed();
}

static inline void
cond_resched(void)
{

	preempt_point();
}

/*
 * Let others run if they should, dropping the spin lock meanwhile;
 * true if it did.
 */
#define	cond_resched_lock(lock)	({					      \
	bool __crl_did = false;						      \
	if (need_resched()) {						      \
		spin_unlock(lock);					      \
		cond_resched();						      \
		spin_lock(lock);					      \
		__crl_did = true;					      \
	}								      \
	__crl_did;							      \
})

/*
 * The caller's process is exiting, or dumping core, and waits for this
 * thread to leave the kernel.  Linux sends such threads SIGKILL; here
 * no signal is pending, but interruptible sleeps return at once, so a
 * loop that sleeps until signal_pending() must see one.
 */
static inline bool
linux_exit_pending(void)
{

	return __predict_false((atomic_load_relaxed(&curlwp->l_flag) &
	    (LW_WEXIT | LW_WCORE)) != 0);
}

static inline bool
signal_pending_state(int state, struct task_struct *p)
{

	KASSERT(p == current);
	KASSERT(state & (TASK_INTERRUPTIBLE|TASK_UNINTERRUPTIBLE));
	if (state & TASK_UNINTERRUPTIBLE)
		return false;
	return linux_exit_pending() || sigispending(curlwp, 0);
}

static inline void
sched_setscheduler(struct task_struct *p, int class,
    struct sched_param *param)
{

	KASSERT(p == current);
	KASSERT(class == SCHED_FIFO);
	KASSERT(param->sched_priority == 1);

	lwp_lock(curlwp);
	curlwp->l_class = class;
	lwp_changepri(curlwp, PRI_KERNEL_RT);
	lwp_unlock(curlwp);
}

/*
 * Make a thread real-time FIFO.  XXX Not done: kthread_workers run on
 * ordinary workqueue threads, which may add latency to vblank work.
 */
static inline void
sched_set_fifo(struct task_struct *task)
{
	(void)task;
}

/* Whether the caller may sleep (thread context, no spin lock, ...).  */
#define	linux_can_sleep		linux_linux_can_sleep
bool	linux_can_sleep(void);

#define	__set_current_state	linux___set_current_state
#define	io_schedule_timeout	linux_schedule_timeout
#define	schedule		linux_schedule
#define	schedule_timeout	linux_schedule_timeout
#define	set_current_state	linux_set_current_state
#define	wake_up_process		linux_wake_up_process
#define	wake_up_state		linux_wake_up_state

void	set_current_state(unsigned);
void	__set_current_state(unsigned);
void	schedule(void);
long	schedule_timeout(long);

/*
 * schedule_hrtimeout(expires, mode): sleep in the current state until
 * *expires (relative only here) or a wakeup, at tick resolution
 * (rounded up to one tick).  0 if the time passed, -EINTR if woken.
 */
#define	schedule_hrtimeout(expires, mode)				      \
	(schedule_timeout(MAX(1, nsecs_to_jiffies(*(expires)))) == 0 ?	      \
	    0 : -EINTR)
int	wake_up_process(struct task_struct *);
int	wake_up_state(struct task_struct *, unsigned);

static inline long
schedule_timeout_interruptible(long timeout)
{

	set_current_state(TASK_INTERRUPTIBLE);
	return schedule_timeout(timeout);
}

static inline long
schedule_timeout_uninterruptible(long timeout)
{

	set_current_state(TASK_UNINTERRUPTIBLE);
	return schedule_timeout(timeout);
}

static inline long
schedule_timeout_killable(long timeout)
{

	set_current_state(TASK_KILLABLE);
	return schedule_timeout(timeout);
}

/* For linux_module.c.  */
int	linux_sched_init(void);
void	linux_sched_fini(void);

/*
 * For linux_kthread.c: make the task of a kthread before it runs (one
 * reference, the caller's), then attach it from the kthread.
 */
struct task_struct *linux_task_alloc(struct proc *);
void	linux_task_set(struct task_struct *);

/* The top of a process's address space (Linux's asm/processor.h).  */
#define	TASK_SIZE	((unsigned long)VM_MAXUSER_ADDRESS)

/* A reference to task's pid of the given kind (put_pid drops it).  */
static inline struct pid *
get_task_pid(struct task_struct *t, enum pid_type type)
{
	return get_pid(type == PIDTYPE_PID ? t->t_pid : task_tgid(t));
}

#include <linux/sched/signal.h>

#endif  /* _LINUX_SCHED_H_ */
