/*	$NetBSD: signal.h,v 1.4 2021/12/19 11:49:12 riastradh Exp $	*/

/*-
 * Copyright (c) 2020 The NetBSD Foundation, Inc.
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

#ifndef	_LINUX_SCHED_SIGNAL_H_
#define	_LINUX_SCHED_SIGNAL_H_

#include <linux/rculist.h>
#include <linux/sched.h>

/* Signals pending for task p, which must be the caller.  */
static inline bool
signal_pending(struct task_struct *p)
{

	KASSERT(p == current);
	return linux_exit_pending() ||
	    (__predict_false(curlwp->l_flag & LW_PENDSIG) &&
	    sigispending(curlwp, 0));
}

static inline bool
fatal_signal_pending(struct task_struct *p)
{

	KASSERT(p == current);
	return linux_exit_pending() ||
	    (__predict_false(curlwp->l_flag & LW_PENDSIG) &&
	    sigispending(curlwp, SIGKILL));
}

/*
 * Send a signal to t's process, from the kernel.  Any thread context; if
 * the caller may not sleep, it is sent soon.
 */
#define	send_sig	linux_send_sig
int	send_sig(int, struct task_struct *, int);

#endif	/* _LINUX_SCHED_SIGNAL_H_ */
