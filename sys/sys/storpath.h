/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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

#ifndef _SYS_STORPATH_H_
#define _SYS_STORPATH_H_

/*
 * Storage reached over paths.
 *
 * A storage target is identified by what it is -- an NFS server and its
 * export, a disk's medium identifier -- and reached over one or more
 * paths: the network interfaces that reach the server, the buses that
 * reach the disk.  A path can be lost (its device detaches or resets)
 * and regained (a device with the same path identity comes back).  While
 * no path is usable the target's I/O is held, not failed, for the hold
 * time; 0 holds indefinitely, which is the default for a root file
 * system.  The owner of the target enforces the hold (an NFS hard mount
 * retries its RPCs by itself; a disk layer queues its requests) and
 * checks identities; this record keeps the state, the counts and the
 * one log line per event, so that every kind of storage reports path
 * events the same way.
 *
 * The owner serializes calls with its own lock.
 */

#ifdef _KERNEL

#include <sys/types.h>

struct storpath {
	const char	*sp_what;	/* the target, e.g. "root" */
	u_int		sp_up;		/* usable paths */
	u_int		sp_hold;	/* seconds to hold with no path; 0: forever */
	time_t		sp_lost_at;	/* time_uptime when the last path went */
	uint64_t	sp_nlost;	/* paths lost */
	uint64_t	sp_nregained;	/* paths regained */
	uint64_t	sp_nrefused;	/* returns refused (identity, ownership) */
};

void	storpath_init(struct storpath *, const char *, u_int, u_int);
void	storpath_lost(struct storpath *, const char *);
void	storpath_regained(struct storpath *, const char *, const char *);
void	storpath_refused(struct storpath *, const char *, const char *);
bool	storpath_held_too_long(const struct storpath *);

#endif	/* _KERNEL */

#endif	/* _SYS_STORPATH_H_ */
