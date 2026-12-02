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

#ifndef _UAPI_LINUX_SYNC_FILE_H_
#define _UAPI_LINUX_SYNC_FILE_H_

/*
 * The sync file ioctls, for kernel and user space: the same names,
 * layouts and command numbers' parts as Linux's <linux/sync_file.h>,
 * encoded by this system's _IOW/_IOWR.
 */

#include <sys/types.h>
#include <sys/ioccom.h>

/*
 * SYNC_IOC_MERGE: a new sync file whose fence signals when both this
 * file's and fd2's have; its descriptor is returned in fence.
 */
struct sync_merge_data {
	char		name[32];
	int32_t		fd2;
	int32_t		fence;
	uint32_t	flags;		/* none defined; must be 0 */
	uint32_t	pad;		/* must be 0 */
};

/* One fence of a sync file.  status: 1 signalled, 0 active, < 0 error. */
struct sync_fence_info {
	char		obj_name[32];		/* its timeline */
	char		driver_name[32];
	int32_t		status;
	uint32_t	flags;
	uint64_t	timestamp_ns;		/* when signalled, else 0 */
};

/*
 * SYNC_IOC_FILE_INFO: the file's name and status, and the number of
 * fences in it.  With num_fences 0 only that number is returned;
 * otherwise sync_fence_info holds the address of an array of
 * num_fences struct sync_fence_info to fill.
 */
struct sync_file_info {
	char		name[32];
	int32_t		status;
	uint32_t	flags;		/* must be 0 */
	uint32_t	num_fences;
	uint32_t	pad;		/* must be 0 */
	uint64_t	sync_fence_info;
};

/*
 * SYNC_IOC_SET_DEADLINE: a hint that the fence is wanted by deadline_ns
 * (CLOCK_MONOTONIC, as vblank timestamps).
 */
struct sync_set_deadline {
	uint64_t	deadline_ns;
	uint64_t	pad;		/* must be 0 */
};

#define	SYNC_IOC_MAGIC		'>'

/* Numbers 0, 1 and 2 belonged to an older interface and stay unused.  */
#define	SYNC_IOC_MERGE		_IOWR(SYNC_IOC_MAGIC, 3, struct sync_merge_data)
#define	SYNC_IOC_FILE_INFO	_IOWR(SYNC_IOC_MAGIC, 4, struct sync_file_info)
#define	SYNC_IOC_SET_DEADLINE	_IOW(SYNC_IOC_MAGIC, 5, struct sync_set_deadline)

#endif	/* _UAPI_LINUX_SYNC_FILE_H_ */
