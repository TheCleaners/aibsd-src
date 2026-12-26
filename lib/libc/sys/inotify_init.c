/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/inotify.h>

int
inotify_init(void)
{

	return inotify_init1(0);
}
