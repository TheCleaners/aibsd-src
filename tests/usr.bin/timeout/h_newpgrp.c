/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A command that leaves the process group it was started in, as a
 * server does, and then waits to be told to end.  It ends by itself
 * after a while, so that a failed test leaves nothing behind.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <err.h>
#include <stdlib.h>
#include <unistd.h>

int
main(void)
{

	if (setpgid(0, 0) == -1)
		err(EXIT_FAILURE, "setpgid");
	alarm(60);
	for (;;)
		pause();
}
