/*	$NetBSD: linux_kthread.c,v 1.9 2021/12/19 12:43:05 riastradh Exp $	*/

/*-
 * Copyright (c) 2021 The NetBSD Foundation, Inc.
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

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: linux_kthread.c,v 1.9 2021/12/19 12:43:05 riastradh Exp $");

#include <sys/types.h>

#include <sys/condvar.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/lwp.h>
#include <sys/mutex.h>
#include <sys/specificdata.h>
#include <sys/stdarg.h>
#include <sys/systm.h>

#include <linux/err.h>
#include <linux/kthread.h>
#include <linux/sched.h>
#include <linux/sched.h>
#include <linux/spinlock.h>

#include <drm/drm_wait_netbsd.h>

#undef	kthread_create		/* kthread(9)'s */

/*
 * State of a thread made by kthread_run.  It holds a reference to the
 * thread's task (returned to the caller), dropped by kthread_stop, so
 * the task outlives the thread's exit until then.
 */
struct linux_kthread {
	struct task_struct *kt_task;
	kmutex_t	kt_lock;
	kcondvar_t	kt_cv;
	bool		kt_shouldstop:1;
	bool		kt_shouldpark:1;
	bool		kt_parked:1;
	bool		kt_exited:1;
	bool		kt_created:1;	/* kthread_create: wait for a wakeup */
	int		kt_ret;

	int		(*kt_func)(void *);
	void		*kt_cookie;
	spinlock_t	*kt_interlock;
	drm_waitqueue_t	*kt_wq;
	struct lwp	*kt_lwp;
};

int
linux_kthread_init(void)
{

	return 0;
}

void
linux_kthread_fini(void)
{
}

#define	linux_kthread()	_linux_kthread(__func__)
static struct linux_kthread *
_linux_kthread(const char *caller)
{
	struct linux_kthread *T;

	T = current->t_kthread;
	KASSERTMSG(T != NULL, "%s must be called from Linux kthread", caller);

	return T;
}

static void
linux_kthread_start(void *cookie)
{
	struct linux_kthread *T = cookie;
	int ret;

	linux_task_set(T->kt_task);

	/*
	 * kthread_create set the task's state before this thread ran, so
	 * a wakeup that came first is not lost: schedule returns at once.
	 */
	if (T->kt_created)
		schedule();
	if (T->kt_created && kthread_should_stop())
		ret = -EINTR;
	else
		ret = (*T->kt_func)(T->kt_cookie);

	/*
	 * Mark the thread exited, set the return value, and wake any
	 * waiting kthread_stop.
	 */
	mutex_enter(&T->kt_lock);
	T->kt_exited = true;
	T->kt_ret = ret;
	cv_broadcast(&T->kt_cv);
	mutex_exit(&T->kt_lock);

	/* Exit the (NetBSD) kthread.  */
	kthread_exit(0);
}

static struct linux_kthread *
kthread_alloc(int (*func)(void *), void *cookie, spinlock_t *interlock,
    drm_waitqueue_t *wq)
{
	struct linux_kthread *T;

	T = kmem_zalloc(sizeof(*T), KM_SLEEP);
	T->kt_task = linux_task_alloc(&proc0);
	T->kt_task->t_kthread = T;

	mutex_init(&T->kt_lock, MUTEX_DEFAULT, IPL_VM);
	cv_init(&T->kt_cv, "lnxkthrd");

	T->kt_shouldstop = false;
	T->kt_shouldpark = false;
	T->kt_parked = false;
	T->kt_exited = false;
	T->kt_ret = 0;

	T->kt_func = func;
	T->kt_cookie = cookie;
	T->kt_interlock = interlock;
	T->kt_wq = wq;

	return T;
}

static void
kthread_free(struct linux_kthread *T)
{

	T->kt_task->t_kthread = NULL;
	put_task_struct(T->kt_task);
	cv_destroy(&T->kt_cv);
	mutex_destroy(&T->kt_lock);
	kmem_free(T, sizeof(*T));
}

static struct task_struct *
kthread_make(int (*func)(void *), void *cookie, const char *name,
    spinlock_t *interlock, drm_waitqueue_t *wq, bool created)
{
	struct linux_kthread *T;
	int error;

	T = kthread_alloc(func, cookie, interlock, wq);
	T->kt_created = created;
	if (created)
		T->kt_task->__state = TASK_UNINTERRUPTIBLE;
	error = kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL,
	    linux_kthread_start, T, &T->kt_lwp, "%s", name);
	if (error) {
		kthread_free(T);
		return ERR_PTR(-error); /* XXX errno NetBSD->Linux */
	}

	return T->kt_task;
}

/*
 * kthread_run_wq(func, cookie, name, interlock, wq)
 *
 *	The NetBSD form: func's thread sleeps on wq under interlock, which
 *	kthread_stop and kthread_park wake; kthread_parkme is called with
 *	interlock held.
 */
struct task_struct *
kthread_run_wq(int (*func)(void *), void *cookie, const char *name,
    spinlock_t *interlock, drm_waitqueue_t *wq)
{

	KASSERT(interlock != NULL && wq != NULL);
	return kthread_make(func, cookie, name, interlock, wq, false);
}

/*
 * kthread_run(func, cookie, fmt, ...)
 *
 *	Linux's form.  kthread_stop and kthread_park wake the thread with
 *	wake_up_process, which ends a schedule_timeout sleep; a thread
 *	blocked in wait_event notices on its next wakeup or timeout.
 */
struct task_struct *
kthread_run(int (*func)(void *), void *cookie, const char *fmt, ...)
{
	char name[MAXCOMLEN];
	va_list va;

	va_start(va, fmt);
	vsnprintf(name, sizeof(name), fmt, va);
	va_end(va);
	return kthread_make(func, cookie, name, NULL, NULL, false);
}

/*
 * kthread_create(func, cookie, fmt, ...)
 *
 *	As kthread_run, but func runs only after wake_up_process.
 */
struct task_struct *
linux_kthread_create(int (*func)(void *), void *cookie, const char *fmt, ...)
{
	char name[MAXCOMLEN];
	va_list va;

	va_start(va, fmt);
	vsnprintf(name, sizeof(name), fmt, va);
	va_end(va);
	return kthread_make(func, cookie, name, NULL, NULL, true);
}

int
kthread_stop(struct task_struct *task)
{
	struct linux_kthread *T = task->t_kthread;
	int ret;

	/* Lock order: interlock, then kthread lock.  */
	if (T->kt_interlock != NULL)
		spin_lock(T->kt_interlock);
	mutex_enter(&T->kt_lock);

	/*
	 * Notify the thread that it's stopping, and wake it if it's
	 * parked or sleeping on its own waitqueue, or (Linux form) in
	 * schedule_timeout.
	 */
	T->kt_shouldpark = false;
	T->kt_shouldstop = true;
	cv_broadcast(&T->kt_cv);
	if (T->kt_wq != NULL)
		DRM_SPIN_WAKEUP_ALL(T->kt_wq, T->kt_interlock);
	else
		wake_up_process(task);

	/* Release the interlock while we wait for thread to finish.  */
	if (T->kt_interlock != NULL)
		spin_unlock(T->kt_interlock);

	/* Wait for the thread to finish.  */
	while (!T->kt_exited)
		cv_wait(&T->kt_cv, &T->kt_lock);

	/* Grab the return code and release the lock -- we're done.  */
	ret = T->kt_ret;
	mutex_exit(&T->kt_lock);

	/* Free the (Linux) kthread.  */
	kthread_free(T);

	/* Return what the thread returned.  */
	return ret;
}

int
kthread_should_stop(void)
{
	struct linux_kthread *T = linux_kthread();
	bool shouldstop;

	mutex_enter(&T->kt_lock);
	shouldstop = T->kt_shouldstop;
	mutex_exit(&T->kt_lock);

	return shouldstop;
}

void
kthread_park(struct task_struct *task)
{
	struct linux_kthread *T = task->t_kthread;

	/* Lock order: interlock, then kthread lock.  */
	if (T->kt_interlock != NULL)
		spin_lock(T->kt_interlock);
	mutex_enter(&T->kt_lock);

	/* Caller must not ask to park if they've already asked to stop.  */
	KASSERT(!T->kt_shouldstop);

	/* Ask the thread to park.  */
	T->kt_shouldpark = true;

	/*
	 * Ensure the thread is not sleeping on its condvar.  After
	 * this point, we are done with the interlock, which we must
	 * not hold while we wait on the kthread condvar.
	 */
	if (T->kt_wq != NULL) {
		DRM_SPIN_WAKEUP_ALL(T->kt_wq, T->kt_interlock);
		spin_unlock(T->kt_interlock);
	} else {
		wake_up_process(task);
	}

	/*
	 * Wait until the thread has issued kthread_parkme, unless we
	 * are already the thread, which Linux allows and interprets to
	 * mean don't wait.
	 */
	if (T->kt_lwp != curlwp) {
		while (!T->kt_parked)
			cv_wait(&T->kt_cv, &T->kt_lock);
	}

	/* Release the kthread lock too.  */
	mutex_exit(&T->kt_lock);
}

void
kthread_unpark(struct task_struct *task)
{
	struct linux_kthread *T = task->t_kthread;

	mutex_enter(&T->kt_lock);
	T->kt_shouldpark = false;
	cv_broadcast(&T->kt_cv);
	mutex_exit(&T->kt_lock);
}

int
__kthread_should_park(struct task_struct *task)
{
	struct linux_kthread *T = task->t_kthread;
	bool shouldpark;

	mutex_enter(&T->kt_lock);
	shouldpark = T->kt_shouldpark;
	mutex_exit(&T->kt_lock);

	return shouldpark;
}

int
kthread_should_park(void)
{

	return __kthread_should_park(current);
}

void
kthread_parkme(void)
{
	struct linux_kthread *T = linux_kthread();

	/* NetBSD form: called with the interlock held (Linux's: none).  */
	if (T->kt_interlock != NULL) {
		assert_spin_locked(T->kt_interlock);
		spin_unlock(T->kt_interlock);
	}
	mutex_enter(&T->kt_lock);
	while (T->kt_shouldpark) {
		T->kt_parked = true;
		cv_broadcast(&T->kt_cv);
		cv_wait(&T->kt_cv, &T->kt_lock);
		T->kt_parked = false;
	}
	mutex_exit(&T->kt_lock);
	if (T->kt_interlock != NULL)
		spin_lock(T->kt_interlock);
}

/*
 * kthread_worker, as an ordered workqueue; see <linux/kthread.h>.
 */

static void
linux_kthread_work_trampoline(struct work_struct *work)
{
	struct kthread_work *kwork = container_of(work, struct kthread_work,
	    kw_work);

	(*kwork->kw_func)(kwork);
}

void
linux_kthread_init_work(struct kthread_work *kwork, kthread_work_func_t *func)
{

	INIT_WORK(&kwork->kw_work, &linux_kthread_work_trampoline);
	kwork->kw_func = func;
}

struct kthread_worker *
linux_kthread_run_worker(unsigned flags, const char *fmt, ...)
{
	struct kthread_worker *worker;
	va_list va;

	(void)flags;		/* only CPU-affinity flags exist */

	worker = kmem_zalloc(sizeof(*worker), KM_SLEEP);
	va_start(va, fmt);
	vsnprintf(worker->kw_name, sizeof(worker->kw_name), fmt, va);
	va_end(va);

	worker->kw_wq = alloc_ordered_workqueue("%s", 0, worker->kw_name);
	if (worker->kw_wq == NULL) {
		kmem_free(worker, sizeof(*worker));
		return ERR_PTR(-ENOMEM);
	}
	worker->task = NULL;

	return worker;
}

void
linux_kthread_destroy_worker(struct kthread_worker *worker)
{

	flush_workqueue(worker->kw_wq);
	destroy_workqueue(worker->kw_wq);
	kmem_free(worker, sizeof(*worker));
}
