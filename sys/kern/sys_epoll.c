/*	$NetBSD: sys_epoll.c,v 1.6 2026/10/22 20:48:20 andvar Exp $	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2007 Roman Divacky
 * Copyright (c) 2014 Dmitry Chagin <dchagin@FreeBSD.org>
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */
#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: sys_epoll.c,v 1.6 2026/10/22 20:48:20 andvar Exp $");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/epoll.h>
#include <sys/errno.h>
#include <sys/event.h>
#include <sys/eventvar.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/kmem.h>
#include <sys/proc.h>
#include <sys/sdt.h>
#include <sys/signal.h>
#include <sys/signalvar.h>
#include <sys/systm.h>
#include <sys/vnode.h>

#include <sys/syscallargs.h>

/*
 * The system calls.  The queue itself, a kqueue with items of its own
 * kind, is in kern_event.c.
 */

#define	EPOLL_EVSUP	(EPOLLET | EPOLLONESHOT | EPOLLHUP | EPOLLERR | \
			 EPOLLPRI | EPOLLIN | EPOLLRDNORM | EPOLLRDBAND | \
			 EPOLLOUT | EPOLLWRNORM | EPOLLWRBAND | EPOLLRDHUP)

/*
 * epoll_create1(2).  Parse the flags and then create a queue.
 */
int
sys_epoll_create1(struct lwp *l, const struct sys_epoll_create1_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) flags;
	} */

	if ((SCARG(uap, flags) & ~(EPOLL_CLOEXEC)) != 0)
		return SET_ERROR(EINVAL);

	return kqueue_create(l,
	    (SCARG(uap, flags) & EPOLL_CLOEXEC) != 0 ? O_CLOEXEC : 0,
	    true, retval);
}

/*
 * Get the file of an epoll queue, with a reference to the descriptor.
 */
static int
epoll_getfile(int epfd, file_t **fpp)
{
	file_t *fp;

	if ((fp = fd_getfile(epfd)) == NULL)
		return SET_ERROR(EBADF);
	if (fp->f_type != DTYPE_KQUEUE || !fp->f_kqueue->kq_epoll) {
		fd_putfile(epfd);
		return SET_ERROR(EINVAL);
	}
	*fpp = fp;
	return 0;
}

/*
 * epoll_ctl(2).  event is in kernel memory, or NULL for EPOLL_CTL_DEL.
 */
int
epoll_ctl_common(struct lwp *l, register_t *retval, int epfd, int op, int fd,
    struct epoll_event *event)
{
	file_t *epfp, *fp;
	int error;

	if ((error = epoll_getfile(epfd, &epfp)) != 0)
		return error;

	if ((fp = fd_getfile(fd)) == NULL) {
		error = SET_ERROR(EBADF);
		goto out;
	}
	if (fp == epfp) {
		/* Linux disallows spying on himself */
		error = SET_ERROR(EINVAL);
	} else if (fp->f_type == DTYPE_VNODE) {
		switch (fp->f_vnode->v_type) {
		case VREG:
		case VDIR:
		case VBLK:
		case VLNK:
			error = SET_ERROR(EPERM);
			break;
		default:
			break;
		}
	}
	fd_putfile(fd);
	if (error != 0)
		goto out;

	switch (op) {
	case EPOLL_CTL_ADD:
	case EPOLL_CTL_MOD:
		if ((event->events & ~EPOLL_EVSUP) != 0) {
			error = SET_ERROR(EINVAL);
			break;
		}
		if (op == EPOLL_CTL_ADD)
			error = kqueue_epoll_add(epfp->f_kqueue, fd, event);
		else
			error = kqueue_epoll_mod(epfp->f_kqueue, fd, event);
		break;

	case EPOLL_CTL_DEL:
		error = kqueue_epoll_del(epfp->f_kqueue, fd);
		break;

	default:
		error = SET_ERROR(EINVAL);
		break;
	}
out:
	fd_putfile(epfd);
	return error;
}

/*
 * epoll_ctl(2).  Copyin event if necessary and then call
 * epoll_ctl_common().
 */
int
sys_epoll_ctl(struct lwp *l, const struct sys_epoll_ctl_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) epfd;
		syscallarg(int) op;
		syscallarg(int) fd;
		syscallarg(struct epoll_event *) event;
	} */
	struct epoll_event ee;
	struct epoll_event *eep;
	int error;

	if (SCARG(uap, op) != EPOLL_CTL_DEL) {
		error = copyin(SCARG(uap, event), &ee, sizeof(ee));
		if (error != 0)
			return error;

		eep = &ee;
	} else
		eep = NULL;

	return epoll_ctl_common(l, retval, SCARG(uap, epfd), SCARG(uap, op),
	    SCARG(uap, fd), eep);
}

/*
 * How many results one call returns at most, if the program has room for
 * maxevents: more of them wait for the next call.  The callers of
 * epoll_wait_common() allocate as much.  0 if maxevents is not valid.
 */
int
epoll_wait_count(int maxevents)
{

	if (maxevents <= 0 || maxevents > EPOLL_MAX_EVENTS)
		return 0;
	return MIN(maxevents, EPOLL_WAIT_MAX);
}

/*
 * Wait for events on the epoll file descriptor.  All of the epoll_*wait*
 * syscalls end up here.
 *
 * events, tsp, and nssp must point to kernel memory (or be NULL).
 */
int
epoll_wait_common(struct lwp *l, register_t *retval, int epfd,
    struct epoll_event *events, int maxevents, struct timespec *tsp,
    const sigset_t *nssp)
{
	file_t *epfp;
	int error, count;

	KASSERT(maxevents > 0);
	KASSERT(maxevents <= EPOLL_WAIT_MAX);

	if ((error = epoll_getfile(epfd, &epfp)) != 0)
		return error;

	if (nssp != NULL)
		sigsuspendsetup(l, nssp);

	error = kqueue_epoll_wait(epfp, epfd, events, maxevents, tsp, &count);

	if (nssp != NULL)
		sigsuspendteardown(l);

	fd_putfile(epfd);
	*retval = count;
	return error;
}

/*
 * epoll_pwait2(2).
 */
int
sys_epoll_pwait2(struct lwp *l, const struct sys_epoll_pwait2_args *uap,
    register_t *retval)
{
	/* {
		syscallarg(int) epfd;
		syscallarg(struct epoll_event *) events;
		syscallarg(int) maxevents;
		syscallarg(struct timespec *) timeout;
		syscallarg(sigset_t *) sigmask;
	} */
	struct epoll_event *events;
	struct timespec ts, *tsp;
	sigset_t ss, *ssp;
	int error;
	const int maxevents = epoll_wait_count(SCARG(uap, maxevents));

	if (maxevents == 0)
		return SET_ERROR(EINVAL);

	if (SCARG(uap, timeout) != NULL) {
		error = copyin(SCARG(uap, timeout), &ts, sizeof(ts));
		if (error != 0)
			return error;

		tsp = &ts;
	} else
		tsp = NULL;

	if (SCARG(uap, sigmask) != NULL) {
		error = copyin(SCARG(uap, sigmask), &ss, sizeof(ss));
		if (error != 0)
			return error;

		ssp = &ss;
	} else
		ssp = NULL;

	events = kmem_alloc(maxevents * sizeof(*events), KM_SLEEP);

	error = epoll_wait_common(l, retval, SCARG(uap, epfd), events,
	    maxevents, tsp, ssp);
	if (error == 0 && *retval != 0)
		error = copyout(events, SCARG(uap, events),
		    *retval * sizeof(*events));

	kmem_free(events, maxevents * sizeof(*events));
	return error;
}
