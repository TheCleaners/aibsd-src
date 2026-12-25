/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
__RCSID("$NetBSD$");
#endif /* LIBC_SCCS and not lint */

#include "namespace.h"
#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int status;

static void
check_stdout(void)
{
	int error;

	if (fileno(stdout) == -1)	/* the program has closed it */
		return;

	/* A write that failed earlier has left its mark, but no errno. */
	error = ferror(stdout);
	if (fflush(stdout) != 0)
		warn("stdout");
	else if (error)
		warnx("stdout: not all output could be written");
	else
		return;

	/* A handler can't change the status that exit() was called with. */
	(void)fflush(NULL);
	_exit(status);
}

void
err_stdout(int eval)
{

	status = eval;
	if (atexit(check_stdout) != 0)
		err(eval, "atexit");
}
