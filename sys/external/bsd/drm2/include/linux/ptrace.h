/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _LINUX_PTRACE_H_
#define _LINUX_PTRACE_H_

#include <linux/sched.h>

/*
 * The thread that traces t, or NULL.  Called where one may not sleep, and
 * NetBSD's answer needs proc_lock: always NULL, so that nobody is taken for
 * the debugger of another process.
 */
static inline struct task_struct *
ptrace_parent(struct task_struct *t __unused)
{

	return NULL;
}

#endif	/* _LINUX_PTRACE_H_ */
