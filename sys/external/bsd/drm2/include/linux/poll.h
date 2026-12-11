/*	$NetBSD: poll.h,v 1.5 2021/12/19 11:32:25 riastradh Exp $	*/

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

#ifndef _LINUX_POLL_H_
#define _LINUX_POLL_H_

/*
 * poll(2) for Linux files.  A file's poll method calls poll_wait() for
 * each wait queue it may become ready on, and returns the events ready
 * now.  Here poll_wait attaches the file's selinfo to the queue (whose
 * wakeups then selnotify it, see <linux/wait.h>) and records the
 * polling thread.  See linux_kfile.c.
 */

#include <sys/poll.h>
#include <sys/stdbool.h>

#include <linux/file_netbsd.h>

#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/wait.h>

#define	EPOLLIN		POLLIN
#define	EPOLLPRI	POLLPRI
#define	EPOLLOUT	POLLOUT
#define	EPOLLERR	POLLERR
#define	EPOLLHUP	POLLHUP
#define	EPOLLNVAL	POLLNVAL
#define	EPOLLRDNORM	POLLRDNORM
#define	EPOLLRDBAND	POLLRDBAND
#define	EPOLLWRNORM	POLLWRNORM
#define	EPOLLWRBAND	POLLWRBAND

typedef struct poll_table_struct {
	int		pt_events;	/* requested */
	bool		pt_kqueue;	/* attaching a knote, not polling */
} poll_table;

#define	poll_wait	linux_poll_wait

void	poll_wait(struct file *, wait_queue_head_t *, poll_table *);

static inline bool
poll_does_not_wait(const poll_table *p)
{

	return p == NULL;
}

#endif  /* _LINUX_POLL_H_ */
