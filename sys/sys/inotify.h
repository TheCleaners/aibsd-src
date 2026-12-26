/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
 * Copyright (c) 2025 Klara, Inc.
 */

#ifndef _SYS_INOTIFY_H_
#define	_SYS_INOTIFY_H_

#include <sys/cdefs.h>
#include <sys/stdint.h>
#include <sys/fcntl.h>

/* Flags for inotify_init1(). */
#define	IN_NONBLOCK	O_NONBLOCK
#define	IN_CLOEXEC	O_CLOEXEC

struct inotify_event {
	int		wd;		/* watch descriptor */
	uint32_t	mask;		/* event and flags */
	uint32_t	cookie;		/* the same in both events of a move */
	uint32_t	len;		/* bytes of name, padding included */
	char		name[];		/* name in the watched directory */
};

/* Events, set in the mask field. */
#define	IN_ACCESS		0x00000001
#define	IN_MODIFY		0x00000002
#define	IN_ATTRIB		0x00000004
#define	IN_CLOSE_WRITE		0x00000008
#define	IN_CLOSE_NOWRITE	0x00000010
#define	IN_CLOSE		(IN_CLOSE_WRITE | IN_CLOSE_NOWRITE)
#define	IN_OPEN			0x00000020
#define	IN_MOVED_FROM		0x00000040
#define	IN_MOVED_TO		0x00000080
#define	IN_MOVE			(IN_MOVED_FROM | IN_MOVED_TO)
#define	IN_CREATE		0x00000100
#define	IN_DELETE		0x00000200
#define	IN_DELETE_SELF		0x00000400
#define	IN_MOVE_SELF		0x00000800
#define	IN_ALL_EVENTS		0x00000fff

/* Flags for inotify_add_watch(), set in the mask. */
#define	IN_ONLYDIR		0x01000000
#define	IN_DONT_FOLLOW		0x02000000
#define	IN_EXCL_UNLINK		0x04000000
#define	IN_MASK_CREATE		0x10000000
#define	IN_MASK_ADD		0x20000000
#define	IN_ONESHOT		0x80000000
#define	_IN_ALL_FLAGS		(IN_ONLYDIR | IN_DONT_FOLLOW |		\
				 IN_EXCL_UNLINK | IN_MASK_CREATE |	\
				 IN_MASK_ADD | IN_ONESHOT)

/* Flags returned by the kernel. */
#define	IN_UNMOUNT		0x00002000
#define	IN_Q_OVERFLOW		0x00004000
#define	IN_IGNORED		0x00008000
#define	IN_ISDIR		0x40000000
#define	_IN_ALL_RETFLAGS	(IN_Q_OVERFLOW | IN_UNMOUNT | IN_IGNORED | \
				 IN_ISDIR)

/* The size of the name field for a name of namelen bytes. */
#define	_IN_NAMESIZE(namelen)						\
	((namelen) == 0 ? 0 :						\
	 (((namelen) + 1 + sizeof(uint32_t) - 1) & ~(sizeof(uint32_t) - 1)))

#ifdef _KERNEL

struct lwp;

/*
 * The system calls.  What happens to vnodes is reported by the
 * vn_inotify functions of <sys/vnode.h>.
 */
int	do_inotify_init(struct lwp *, int, register_t *);
int	do_inotify_add_watch(struct lwp *, int, const char *, uint32_t,
	    uint32_t, register_t *);
int	do_inotify_rm_watch(struct lwp *, int, int, register_t *);

#else /* !_KERNEL */

__BEGIN_DECLS
int	inotify_init(void);
int	inotify_init1(int);
int	inotify_add_watch(int, const char *, uint32_t);
int	inotify_rm_watch(int, int);
__END_DECLS

#endif /* !_KERNEL */

#endif /* !_SYS_INOTIFY_H_ */
