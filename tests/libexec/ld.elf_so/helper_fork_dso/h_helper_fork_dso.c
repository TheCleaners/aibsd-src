/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <unistd.h>

pid_t	fork_init_pid = -1;	/* what fork returned in the constructor */
pid_t	*fork_fini_pidp;	/* if set, the destructor forks, too */

static void __attribute__((__constructor__))
init(void)
{

	fork_init_pid = fork();
}

static void __attribute__((__destructor__))
fini(void)
{

	if (fork_fini_pidp != NULL)
		*fork_fini_pidp = fork();
}
