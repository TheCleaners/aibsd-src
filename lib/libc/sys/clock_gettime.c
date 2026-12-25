/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
__RCSID("$NetBSD$");
#endif /* LIBC_SCCS and not lint */

#include "namespace.h"

#include <sys/types.h>
#include <sys/time.h>

#include <time.h>

#include "kuserpage_private.h"

int ____clock_gettime50(clockid_t, struct timespec *);

int
clock_gettime(clockid_t clock_id, struct timespec *tp)
{
	struct bintime bt;

	if ((clock_id == CLOCK_REALTIME || clock_id == CLOCK_MONOTONIC) &&
	    __kuserclock(&bt, clock_id == CLOCK_REALTIME)) {
		bintime2timespec(&bt, tp);
		return 0;
	}
	return ____clock_gettime50(clock_id, tp);
}
