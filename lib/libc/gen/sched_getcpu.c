/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
__RCSID("$NetBSD$");
#endif /* LIBC_SCCS and not lint */

#include "namespace.h"

#include <sys/types.h>
#include <sys/lwpctl.h>

#include <lwp.h>
#include <sched.h>

#include "extern.h"

/* Where the kernel keeps the number of the CPU, for each thread. */
static __thread struct lwpctl *curctl;

/* The child of fork(2) does not have that page. */
static void
getcpu_child(void)
{

	curctl = NULL;
}

int
sched_getcpu(void)
{
	struct lwpctl *ctl = curctl;

	if (__predict_false(ctl == NULL)) {
		__libc_fork_child_getcpu(getcpu_child);
		if (_lwp_ctl(LWPCTL_FEATURE_CURCPU, &ctl) == -1)
			return -1;
		curctl = ctl;
	}
	return ctl->lc_curcpu;
}
