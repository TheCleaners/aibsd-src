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

#include "kuserpage_private.h"

int ____gettimeofday50(struct timeval *, void *);

int
gettimeofday(struct timeval *__restrict tp, void *__restrict tzp)
{
	struct bintime bt;

	/* The kernel knows of no time zone, but would clear *tzp. */
	if (tp != NULL && tzp == NULL && __kuserclock(&bt, true)) {
		bintime2timeval(&bt, tp);
		return 0;
	}
	return ____gettimeofday50(tp, tzp);
}
