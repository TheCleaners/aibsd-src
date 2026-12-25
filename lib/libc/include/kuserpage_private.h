/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _LIBC_KUSERPAGE_PRIVATE_H_
#define	_LIBC_KUSERPAGE_PRIVATE_H_

#include <sys/types.h>
#include <sys/kuserpage.h>

#include <stdbool.h>

struct bintime;

/* The page shared with the kernel, or NULL. */
const struct kuserpage *__kuserpage(void) __dso_hidden;

/* The time since boot or, if "realtime", of day.  Else ask the kernel. */
bool	__kuserclock(struct bintime *, bool) __dso_hidden;

#endif	/* !_LIBC_KUSERPAGE_PRIVATE_H_ */
