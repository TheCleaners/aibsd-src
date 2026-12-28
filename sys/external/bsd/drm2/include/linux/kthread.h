/*	$NetBSD: kthread.h,v 1.4 2021/12/19 12:42:25 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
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

#ifndef _LINUX_KTHREAD_H_
#define _LINUX_KTHREAD_H_

#include <sys/kthread.h>	/* before kthread_create becomes Linux's */

#include <linux/mmu_context.h>
#include <linux/spinlock.h>

#include <drm/drm_wait_netbsd.h>

struct task_struct;

#define	__kthread_should_park	linux___kthread_should_park
/*
 * kthread(9) has a function of this name.  Code that wants that one
 * says #undef kthread_create after including this file.
 */
#define	kthread_create		linux_kthread_create
#define	kthread_park		linux_kthread_park
#define	kthread_parkme		linux_kthread_parkme
#define	kthread_run		linux_kthread_run
#define	kthread_run_wq		linux_kthread_run_wq
#define	kthread_should_park	linux_kthread_should_park
#define	kthread_should_stop	linux_kthread_should_stop
#define	kthread_stop		linux_kthread_stop
#define	kthread_unpark		linux_kthread_unpark

struct task_struct *kthread_run(int (*)(void *), void *, const char *, ...)
    __printflike(3, 4);
/*
 * kthread_create: like kthread_run, but the thread does not call its
 * function before the first wake_up_process.  If kthread_stop comes
 * first, the function is never called and kthread_stop returns -EINTR.
 */
struct task_struct *kthread_create(int (*)(void *), void *, const char *, ...)
    __printflike(3, 4);
/* Memory comes from any node; so does the thread's stack.  */
#define	kthread_create_on_node(fn, data, node, ...)			      \
	((void)(node), linux_kthread_create((fn), (data), __VA_ARGS__))
struct task_struct *kthread_run_wq(int (*)(void *), void *, const char *,
    spinlock_t *, drm_waitqueue_t *);

int kthread_stop(struct task_struct *);
int kthread_should_stop(void);

void kthread_park(struct task_struct *);
void kthread_unpark(struct task_struct *);
int __kthread_should_park(struct task_struct *);
int kthread_should_park(void);
void kthread_parkme(void);

int linux_kthread_init(void);
void linux_kthread_fini(void);

/*
 * kthread_worker: a thread running queued kthread_work items one at a
 * time, in order -- implemented as an ordered Linux workqueue.
 */

#include <linux/workqueue.h>

struct kthread_work;
typedef void kthread_work_func_t(struct kthread_work *);

struct kthread_work {
	struct work_struct	kw_work;
	kthread_work_func_t	*kw_func;
};

struct kthread_worker {
	struct workqueue_struct	*kw_wq;
	struct task_struct	*task;	/* Linux code reads it; always NULL */
	char			kw_name[32];
};

#define	kthread_init_work	linux_kthread_init_work
#define	kthread_run_worker	linux_kthread_run_worker
#define	kthread_create_worker	linux_kthread_run_worker
#define	kthread_destroy_worker	linux_kthread_destroy_worker

void	kthread_init_work(struct kthread_work *, kthread_work_func_t *);
struct kthread_worker *
	kthread_run_worker(unsigned, const char *, ...) __printflike(2, 3);
void	kthread_destroy_worker(struct kthread_worker *);

static inline bool
kthread_queue_work(struct kthread_worker *worker, struct kthread_work *work)
{
	return queue_work(worker->kw_wq, &work->kw_work);
}

static inline void
kthread_flush_worker(struct kthread_worker *worker)
{
	flush_workqueue(worker->kw_wq);
}

static inline bool
kthread_flush_work(struct kthread_work *work)
{
	return flush_work(&work->kw_work);
}

static inline bool
kthread_cancel_work_sync(struct kthread_work *work)
{
	return cancel_work_sync(&work->kw_work);
}

#endif  /* _LINUX_KTHREAD_H_ */
