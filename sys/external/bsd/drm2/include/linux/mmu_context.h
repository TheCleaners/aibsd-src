/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _LINUX_MMU_CONTEXT_H_
#define _LINUX_MMU_CONTEXT_H_

#include <sys/systm.h>

#include <linux/mm_types.h>
#include <linux/sched.h>

/*
 * A kernel thread that reads and writes a process's memory: from
 * kthread_use_mm to kthread_unuse_mm, copy_from_user, get_user and the
 * like go to mm (linux_kthread_copyin).  The caller has a reference.
 */
static inline void
kthread_use_mm(struct mm_struct *mm)
{
	struct task_struct *t = current;

	KASSERT(curlwp->l_flag & LW_SYSTEM);
	KASSERT(t->t_use_mm == NULL);
	t->t_use_mm = t->mm = mm;
}

static inline void
kthread_unuse_mm(struct mm_struct *mm __diagused)
{
	struct task_struct *t = current;

	KASSERT(t->t_use_mm == mm);
	t->t_use_mm = t->mm = NULL;
}

#endif	/* _LINUX_MMU_CONTEXT_H_ */
