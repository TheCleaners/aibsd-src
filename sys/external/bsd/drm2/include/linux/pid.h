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

#ifndef	_LINUX_PID_H_
#define	_LINUX_PID_H_

/*
 * Process identities that can outlive the process: a struct pid is
 * refcounted, and pid_task() answers NULL once the process has exited.
 * See linux_task.c.
 */

#include <sys/types.h>
#include <sys/atomic.h>

#include <linux/rcupdate.h>

struct task_struct;

enum pid_type {
	PIDTYPE_PID,
	PIDTYPE_TGID,
	PIDTYPE_PGID,
	PIDTYPE_SID,
	PIDTYPE_MAX,
};

struct pid {
	volatile unsigned		count;
	pid_t				nr;
	struct task_struct __rcu	*task;	/* NULL after exit */
	bool				p_static; /* never freed */
	struct rcu_head			rcu;
};

#define	pid_task		linux_pid_task
#define	put_pid			linux_put_pid
#define	find_get_pid		linux_find_get_pid
#define	get_pid_task		linux_get_pid_task

struct task_struct *
	pid_task(struct pid *, enum pid_type);
void	put_pid(struct pid *);
struct pid *
	find_get_pid(pid_t);
struct task_struct *
	get_pid_task(struct pid *, enum pid_type);

static inline struct pid *
get_pid(struct pid *pid)
{

	if (pid != NULL)
		atomic_inc_uint(&pid->count);
	return pid;
}

static inline pid_t
pid_nr(struct pid *pid)
{

	return pid != NULL ? pid->nr : 0;
}

/* No pid namespaces.  */
struct pid_namespace;

static inline pid_t
pid_vnr(struct pid *pid)
{

	return pid_nr(pid);
}

#endif	/* _LINUX_PID_H_ */
