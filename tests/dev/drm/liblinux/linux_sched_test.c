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
 * Kernel-side tests of the drm2 Linux tasks (linux_task.c) and the
 * kthreads built on them (linux_kthread.c); see drm_linux_tests.h.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/kthread.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/systm.h>

#include <linux/completion.h>
#include <linux/freezer.h>
#include <linux/kthread.h>
#include <linux/pid.h>
#include <linux/rcupdate.h>
#include <linux/wait_bit.h>
#include <linux/rwsem.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/spinlock.h>

#include <drm/drm_wait_netbsd.h>

#include <rump/rump.h>
#include <rump-sys/kern_if.h>

#include "drm_linux_tests.h"

/* The tests make plain threads with kthread(9). */
#undef	kthread_create

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

/* `current' describes the calling thread and is stable for it.  */
const char *
drm_linux_test_task_current(void)
{
	struct task_struct *t;
	struct pid *pid;

	drm_linux_test_setup();
	t = current;
	CHECK(t != NULL);
	CHECK(current == t);
	CHECK(t->t_lwp == curlwp);
	CHECK(t->pid == curlwp->l_lid);
	CHECK(task_pid_nr(t) == curlwp->l_lid);
	CHECK(t->tgid == curproc->p_pid);
	CHECK((t->flags & PF_EXITING) == 0);
	CHECK(t->group_leader != NULL && t->group_leader != t);
	CHECK(t->group_leader->group_leader == t->group_leader);
	CHECK(same_thread_group(t, t->group_leader));

	pid = task_tgid(t);
	CHECK(pid != NULL);
	CHECK(pid_nr(pid) == curproc->p_pid);
	CHECK(t->group_leader->pid == curproc->p_pid);
	rcu_read_lock();
	CHECK(pid_task(pid, PIDTYPE_TGID) == t->group_leader);
	rcu_read_unlock();
	CHECK(get_pid(pid) == pid);
	put_pid(pid);
	put_pid(NULL);
	return NULL;
}

/*
 * Kthreads: their own tasks, named after the thread, PF_KTHREAD; the
 * placeholder for a first `current' in atomic context.
 */
struct kthrec {
	struct task_struct	*atomic;	/* first current, atomic */
	struct task_struct	*task;		/* then */
	char			comm[TASK_COMM_LEN];
	unsigned		flags;
	pid_t			pid, tgid;
};

static void
kthrec_main(void *cookie)
{
	struct kthrec *r = cookie;

	/*
	 * Atomic context.  (Not a spin mutex: a rump kernel's mutexes are
	 * host mutexes, so it does not count spin mutexes held.)
	 */
	kpreempt_disable();
	r->atomic = current;
	kpreempt_enable();
	r->task = current;
	strlcpy(r->comm, r->task->comm, sizeof(r->comm));
	r->flags = r->task->flags;
	r->pid = r->task->pid;
	r->tgid = r->task->tgid;
	kthread_exit(0);
}

struct runrec {
	spinlock_t		lock;
	drm_waitqueue_t		wq;
	struct task_struct	*self;
	volatile unsigned	started;
};

static int
runrec_main(void *cookie)
{
	struct runrec *r = cookie;

	int ret;

	r->self = current;
	atomic_store_release(&r->started, 1);
	spin_lock(&r->lock);
	DRM_SPIN_WAIT_NOINTR_UNTIL(ret, &r->wq, &r->lock,
	    kthread_should_stop());
	spin_unlock(&r->lock);
	return ret == 0 ? 42 : -1;
}

const char *
drm_linux_test_task_kthread(void)
{
	struct kthrec r;
	struct runrec rr;
	struct task_struct *t;
	struct lwp *l;

	drm_linux_test_setup();

	memset(&r, 0, sizeof(r));
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
		kthrec_main, &r, &l, "tasktest") == 0);
	CHECK(kthread_join(l) == 0);
	/* First use in atomic context: the placeholder.  */
	CHECK(r.atomic != NULL && r.atomic != r.task);
	CHECK(strcmp(r.atomic->comm, "?") == 0);
	/* Then its own task.  */
	CHECK(r.task != current);
	CHECK(strcmp(r.comm, "tasktest") == 0);
	CHECK(r.flags & PF_KTHREAD);
	/*
	 * Drivers tell threads apart by pid, and take 0 for an interrupt:
	 * kernel threads must not all have the number of their process.
	 */
	CHECK(r.pid != 0);
	CHECK(r.tgid == 0);

	/* kthread_run: the task outlives the thread until kthread_stop.  */
	memset(&rr, 0, sizeof(rr));
	spin_lock_init(&rr.lock);
	DRM_INIT_WAITQUEUE(&rr.wq, "tasktest");
	t = kthread_run_wq(runrec_main, &rr, "lnxtest", &rr.lock, &rr.wq);
	CHECK(!IS_ERR(t));
	while (!atomic_load_acquire(&rr.started))
		kpause("tasktest", false, 1, NULL);
	CHECK(rr.self == t);
	CHECK(strcmp(t->comm, "lnxtest") == 0);
	CHECK(t->flags & PF_KTHREAD);
	CHECK(t->pid != 0 && t->pid != current->pid);
	CHECK(t->tgid == 0);
	CHECK(kthread_stop(t) == 42);
	DRM_DESTROY_WAITQUEUE(&rr.wq);
	spin_lock_destroy(&rr.lock);
	return NULL;
}

/*
 * A pid outlives its process: after exit, pid_task() answers NULL and
 * the pid stays usable until the last put_pid.
 */
/*
 * The calling thread's lwp, asked of rump each time: this test switches
 * lwps, and rump's __thread curlwp is __attribute__((const)), so the
 * compiler may reuse an earlier value of curlwp within a function.
 */
static struct lwp *
lwp_now(void)
{

	return rump_lwproc_curlwp();
}

/* The body runs in a kthread: the test's own (implicit) lwp cannot be
 * switched back to after rump_lwproc_rfork.  */
static const char *
task_pid_body(void)
{
	struct lwp *orig = lwp_now();
	struct task_struct *t;
	struct pid *pid;
	pid_t nr;

	CHECK(orig != NULL);
	CHECK(rump_lwproc_rfork(RUMP_RFCFDG) == 0);
	CHECK(lwp_now() != orig);
	t = current;
	CHECK(t->t_lwp == lwp_now());
	CHECK(t->pid == lwp_now()->l_lid);
	CHECK(t->pid != orig->l_lid);
	CHECK(t->tgid == lwp_now()->l_proc->p_pid);
	CHECK(t->tgid != orig->l_proc->p_pid);
	pid = get_pid(task_tgid(t));
	nr = pid_nr(pid);
	CHECK(nr == t->tgid);
	rcu_read_lock();
	CHECK(pid_task(pid, PIDTYPE_TGID) == t->group_leader);
	rcu_read_unlock();

	/* The process exits.  */
	rump_lwproc_releaselwp();
	rump_lwproc_switch(orig);
	CHECK(lwp_now() == orig);

	CHECK(pid_nr(pid) == nr);
	rcu_read_lock();
	CHECK(pid_task(pid, PIDTYPE_TGID) == NULL);
	rcu_read_unlock();
	put_pid(pid);
	return NULL;
}

static void
task_pid_thread(void *cookie)
{
	const char **msgp = cookie;

	*msgp = task_pid_body();
	kthread_exit(0);
}

const char *
drm_linux_test_task_pid(void)
{
	const char *msg = "not run";
	struct lwp *l;

	drm_linux_test_setup();
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
		task_pid_thread, &msg, &l, "taskpid") == 0);
	CHECK(kthread_join(l) == 0);
	return msg;
}

/*
 * Sleeping Linux's way: set_current_state, check, schedule; a waker
 * sets the condition and calls wake_up_process.
 */
struct pingpong {
	struct task_struct	*task[2];
	volatile unsigned	turn;		/* whose move */
	volatile unsigned	ids;		/* to number the threads */
	volatile unsigned	ready;		/* threads with task[] set */
	unsigned		rounds;
	unsigned		timeouts;
};

static void
pingpong_main(void *cookie)
{
	struct pingpong *pp = cookie;
	unsigned me = atomic_inc_uint_nv(&pp->ids) - 1, i;

	/*
	 * Publish our task, with a reference -- the other thread may wake
	 * us after we have exited -- before saying we are ready.
	 */
	pp->task[me] = get_task_struct(current);
	membar_release();
	atomic_inc_uint(&pp->ready);
	while (atomic_load_acquire(&pp->ready) < 2)
		kpause("ppstart", false, 1, NULL);

	for (i = 0; i < pp->rounds; i++) {
		for (;;) {
			set_current_state(TASK_UNINTERRUPTIBLE);
			if (atomic_load_acquire(&pp->turn) == me)
				break;
			/* A lost wakeup would show up as a timeout.  */
			if (schedule_timeout(hz) == 0)
				atomic_inc_uint(&pp->timeouts);
		}
		__set_current_state(TASK_RUNNING);
		atomic_store_release(&pp->turn, !me);
		(void)wake_up_process(pp->task[!me]);
	}
	kthread_exit(0);
}

const char *
drm_linux_test_task_sleep(void)
{
	static struct pingpong pp;
	struct task_struct *t;
	struct lwp *l[2];
	long left;
	int i;

	drm_linux_test_setup();
	t = current;
	CHECK(t->__state == TASK_RUNNING);

	/* Woken before sleeping: schedule_timeout returns at once.  */
	set_current_state(TASK_UNINTERRUPTIBLE);
	CHECK(wake_up_process(t) == 1);
	CHECK(t->__state == TASK_RUNNING);
	CHECK(schedule_timeout(10 * hz) == 10 * hz);

	/* Nobody wakes us: a timeout, then running.  */
	set_current_state(TASK_UNINTERRUPTIBLE);
	left = schedule_timeout(1);
	CHECK(left == 0);
	CHECK(t->__state == TASK_RUNNING);

	/* Waking a running task does nothing.  */
	CHECK(wake_up_process(t) == 0);

	/* Two threads handing a token back and forth, 2000 times.  */
	memset(&pp, 0, sizeof(pp));
	pp.rounds = 1000;
	for (i = 0; i < 2; i++)
		CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN,
			NULL, pingpong_main, &pp, &l[i], "pingpong") == 0);
	for (i = 0; i < 2; i++)
		CHECK(kthread_join(l[i]) == 0);
	for (i = 0; i < 2; i++)
		put_task_struct(pp.task[i]);
	CHECK(pp.timeouts == 0);
	return NULL;
}

/*
 * A thread whose process exits sees a fatal signal: its interruptible
 * sleeps do not sleep any more, and a loop like amdkfd's wait for
 * events must end instead of spinning.
 */
static const char *exit_pending_failed;

static const char *
exit_pending_body(void)
{
	struct lwp *l = curlwp;
	const int flags[] = { LW_WEXIT, LW_WCORE };
	unsigned i, n;

	CHECK(!signal_pending(current));
	CHECK(!fatal_signal_pending(current));
	CHECK(!signal_pending_state(TASK_INTERRUPTIBLE, current));
	for (i = 0; i < __arraycount(flags); i++) {
		bool any, fatal, intr, unintr;

		lwp_lock(l);
		l->l_flag |= flags[i];
		lwp_unlock(l);
		any = signal_pending(current);
		fatal = fatal_signal_pending(current);
		intr = signal_pending_state(TASK_INTERRUPTIBLE, current);
		unintr = signal_pending_state(TASK_UNINTERRUPTIBLE, current);
		for (n = 0; n < 3 && !signal_pending(current); n++) {
			set_current_state(TASK_INTERRUPTIBLE);
			schedule_timeout(1);
		}
		lwp_lock(l);
		l->l_flag &= ~flags[i];
		lwp_unlock(l);
		CHECK(any);
		CHECK(fatal);
		CHECK(intr);
		CHECK(!unintr);
		CHECK(n == 0);
	}
	CHECK(!signal_pending(current));
	return NULL;
}

static void
exit_pending_main(void *cookie __unused)
{

	exit_pending_failed = exit_pending_body();
	kthread_exit(0);
}

const char *
drm_linux_test_task_exit_pending(void)
{
	struct lwp *l;

	drm_linux_test_setup();

	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
		exit_pending_main, NULL, &l, "exitpend") == 0);
	CHECK(kthread_join(l) == 0);
	return exit_pending_failed;
}

/*
 * waitqueue_active tells whether somebody waits: an entry queued by
 * hand, a sleeper in wait_event, nobody.  amdkfd forgets an event that
 * is set while the answer is yes.
 */
struct wait_active {
	wait_queue_head_t	wq;
	unsigned		go;
};

static void
wait_active_main(void *cookie)
{
	struct wait_active *wa = cookie;

	wait_event(wa->wq, atomic_load_acquire(&wa->go) != 0);
	kthread_exit(0);
}

const char *
drm_linux_test_task_wait_active(void)
{
	struct wait_active wa;
	wait_queue_entry_t e;
	struct lwp *l;
	unsigned i;

	drm_linux_test_setup();

	memset(&wa, 0, sizeof(wa));
	init_waitqueue_head(&wa.wq);
	CHECK(!waitqueue_active(&wa.wq));
	CHECK(!wq_has_sleeper(&wa.wq));
	wake_up_all(&wa.wq);
	CHECK(!waitqueue_active(&wa.wq));

	init_wait(&e);
	add_wait_queue(&wa.wq, &e);
	CHECK(waitqueue_active(&wa.wq));
	CHECK(wq_has_sleeper(&wa.wq));
	remove_wait_queue(&wa.wq, &e);
	CHECK(!waitqueue_active(&wa.wq));

	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
		wait_active_main, &wa, &l, "waitact") == 0);
	for (i = 0; i < 10 * hz && !waitqueue_active(&wa.wq); i++)
		kpause("waitact", false, 1, NULL);
	CHECK(waitqueue_active(&wa.wq));
	atomic_store_release(&wa.go, 1);
	wake_up_all(&wa.wq);
	CHECK(kthread_join(l) == 0);
	CHECK(!waitqueue_active(&wa.wq));

	cv_destroy(&wa.wq.cv);
	spin_lock_destroy(&wa.wq.lock);
	return NULL;
}

/*
 * Sleepers of wait_event woken without wake_up: the waker makes the
 * condition true, then calls the function of each entry on the queue
 * itself, as i915_sw_fence does.
 */
#define	WALK_ROUNDS	500

static struct wait_walk {
	wait_queue_head_t	wq;
	volatile unsigned	round;		/* the waker's */
	volatile unsigned	seen;		/* the sleeper's */
	unsigned		timeouts;
} ww;

static void
wait_walk_main(void *cookie __unused)
{
	unsigned i;

	for (i = 1; i <= WALK_ROUNDS && ww.timeouts == 0; i++) {
		/* Asleep until the timeout, the condition true by then: 1.  */
		if (wait_event_timeout(ww.wq,
			atomic_load_acquire(&ww.round) >= i, 4 * hz) < hz)
			ww.timeouts++;
		atomic_store_release(&ww.seen, i);
	}
	kthread_exit(0);
}

static void
wait_walk_wake(wait_queue_head_t *wq)
{
	wait_queue_entry_t *e, *next;
	unsigned long flags;

	spin_lock_irqsave(&wq->lock, flags);
	list_for_each_entry_safe(e, next, &wq->head, entry)
		(*e->func)(e, TASK_NORMAL, 0, NULL);
	spin_unlock_irqrestore(&wq->lock, flags);
}

const char *
drm_linux_test_task_wait_walk(void)
{
	struct lwp *l;
	unsigned i, n;

	drm_linux_test_setup();
	memset(&ww, 0, sizeof(ww));
	init_waitqueue_head(&ww.wq);
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN,
		NULL, wait_walk_main, NULL, &l, "waitwalk") == 0);
	for (i = 1; i <= WALK_ROUNDS && ww.timeouts == 0; i++) {
		/* At times the sleeper is surely asleep, mostly it races.  */
		if (i % 16 == 0)
			kpause("walk", false, 1, NULL);
		atomic_store_release(&ww.round, i);
		wait_walk_wake(&ww.wq);
		for (n = 0; atomic_load_acquire(&ww.seen) < i; n++) {
			if (n > 100)
				kpause("walkack", false, 1, NULL);
			else
				preempt();
		}
	}
	CHECK(kthread_join(l) == 0);
	CHECK(ww.timeouts == 0);
	/* Nobody is left on the queue, after a timeout either.  */
	CHECK(list_empty(&ww.wq.head));
	CHECK(wait_event_timeout(ww.wq, false, 1) == 0);
	CHECK(list_empty(&ww.wq.head));
	return NULL;
}

/*
 * kthread_create: the function is not called before wake_up_process,
 * nor at all if kthread_stop comes first.  A wakeup right after the
 * creation, before the thread has run, counts.
 */
struct createrec {
	unsigned		ran;
	struct task_struct	*self;
	struct completion	done;
};

static int
createrec_main(void *cookie)
{
	struct createrec *r = cookie;

	r->self = current;
	atomic_store_release(&r->ran, 1);
	complete(&r->done);
	while (!kthread_should_stop())
		schedule_timeout_interruptible(1);
	return 17;
}

const char *
drm_linux_test_task_kthread_create(void)
{
	struct createrec r;
	struct task_struct *t;
	unsigned i;

	drm_linux_test_setup();

	memset(&r, 0, sizeof(r));
	init_completion(&r.done);

	/* Not before the wakeup.  */
	t = linux_kthread_create(createrec_main, &r, "lnxcreate%d", 1);
	CHECK(!IS_ERR(t));
	kpause("notyet", false, MAX(1, mstohz(50)), NULL);
	CHECK(!atomic_load_acquire(&r.ran));
	CHECK(!completion_done(&r.done));
	CHECK(wake_up_process(t) == 1);
	wait_for_completion(&r.done);
	CHECK(r.self == t);
	CHECK(strcmp(t->comm, "lnxcreate1") == 0);
	CHECK(t->flags & PF_NOFREEZE);
	CHECK(kthread_stop(t) == 17);

	/* Never woken: never called.  */
	r.ran = 0;
	t = kthread_create_on_node(createrec_main, &r, NUMA_NO_NODE,
	    "lnxcreate");
	CHECK(!IS_ERR(t));
	CHECK(kthread_stop(t) == -EINTR);
	CHECK(!r.ran);

	/* An early wakeup is not lost.  */
	for (i = 0; i < 200; i++) {
		t = linux_kthread_create(createrec_main, &r, "lnxcreate");
		CHECK(!IS_ERR(t));
		CHECK(wake_up_process(t) == 1);
		CHECK(wait_for_completion_timeout(&r.done, 10*hz) != 0);
		CHECK(kthread_stop(t) == 17);
	}
	CHECK(!try_to_freeze());
	destroy_completion(&r.done);
	return NULL;
}

/* completion_done, and a completion that lives on the stack.  */
const char *
drm_linux_test_task_completion(void)
{
	unsigned i;

	drm_linux_test_setup();

	for (i = 0; i < 2; i++) {
		DECLARE_COMPLETION_ONSTACK(c);

		CHECK(!completion_done(&c));
		complete(&c);
		complete(&c);
		/* Asking takes nothing away; waiting does.  */
		CHECK(completion_done(&c));
		CHECK(completion_done(&c));
		wait_for_completion(&c);
		CHECK(completion_done(&c));
		wait_for_completion(&c);
		CHECK(!completion_done(&c));
		complete_all(&c);
		wait_for_completion(&c);
		CHECK(completion_done(&c));
	}
	return NULL;
}

/*
 * down_write_trylock fails against a reader, a writer, and a writer
 * that waits.
 */
struct rwsemrec {
	struct rw_semaphore	sem;
	unsigned		got;
	bool			trywhileheld;
};

static void
rwsem_writer(void *cookie)
{
	struct rwsemrec *r = cookie;

	r->trywhileheld = down_write_trylock(&r->sem);
	down_write(&r->sem);
	atomic_store_release(&r->got, 1);
	up_write(&r->sem);
	kthread_exit(0);
}

const char *
drm_linux_test_task_rwsem(void)
{
	struct rwsemrec r;
	struct lwp *l;

	drm_linux_test_setup();

	memset(&r, 0, sizeof(r));
	init_rwsem(&r.sem);
	CHECK(!rwsem_is_locked(&r.sem));
	CHECK(down_write_trylock(&r.sem));
	CHECK(rwsem_is_locked(&r.sem));
	CHECK(!down_read_trylock(&r.sem));
	downgrade_write(&r.sem);
	CHECK(rwsem_is_locked(&r.sem));

	/* A reader holds it, and soon a writer waits.  */
	CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
		rwsem_writer, &r, &l, "rwsemtest") == 0);
	while (!rwsem_is_contended(&r.sem))
		kpause("rwsemtst", false, 1, NULL);
	CHECK(!r.trywhileheld);
	CHECK(!down_write_trylock(&r.sem));
	CHECK(!atomic_load_acquire(&r.got));
	up_read(&r.sem);
	CHECK(kthread_join(l) == 0);
	CHECK(r.got);

	CHECK(!rwsem_is_locked(&r.sem));
	CHECK(down_write_trylock(&r.sem));
	up_write(&r.sem);
	destroy_rwsem(&r.sem);
	return NULL;
}

/*
 * Bits as locks: threads share four in one word, and add to a counter
 * for each with the bit held.
 */
#define	NBITLOCKS	4
#define	BITROUNDS	20000

static struct bit_locks {
	unsigned long		word;
	volatile unsigned	count[NBITLOCKS];
	volatile unsigned	bad;
} bl;

static int
bit_lock_thread(void *cookie)
{
	unsigned i, b, c;

	for (i = 0; i < BITROUNDS; i++) {
		b = (i + (uintptr_t)cookie) % NBITLOCKS;
		if (wait_on_bit_lock(&bl.word, b, TASK_UNINTERRUPTIBLE) != 0 ||
		    !test_bit(b, &bl.word))
			bl.bad++;
		c = bl.count[b];
		if (i % 64 == 0)
			yield();
		bl.count[b] = c + 1;
		clear_bit_unlock(b, &bl.word);
		smp_mb__after_atomic();
		wake_up_bit(&bl.word, b);
	}
	while (!kthread_should_stop())
		kpause("bitstop", false, 1, NULL);
	return 0;
}

const char *
drm_linux_test_task_bit_lock(void)
{
	struct task_struct *t[4];
	unsigned i, sum = 0;

	drm_linux_test_setup();
	linux_wait_bit_init();
	memset(&bl, 0, sizeof(bl));

	/* A free lock is taken without waiting. */
	CHECK(wait_on_bit_lock(&bl.word, 2, TASK_UNINTERRUPTIBLE) == 0);
	CHECK(bl.word == 1UL << 2);
	bl.word = 0;

	for (i = 0; i < __arraycount(t); i++) {
		t[i] = kthread_run(bit_lock_thread, (void *)(uintptr_t)i,
		    "bitlock%u", i);
		CHECK(!IS_ERR(t[i]));
	}
	/* kthread_stop waits for the rounds: the loop asks only after them. */
	for (i = 0; i < __arraycount(t); i++)
		kthread_stop(t[i]);
	for (i = 0; i < NBITLOCKS; i++)
		sum += bl.count[i];
	CHECK(bl.bad == 0);
	CHECK(bl.word == 0);
	CHECK(sum == __arraycount(t) * BITROUNDS);
	linux_wait_bit_fini();
	return NULL;
}
