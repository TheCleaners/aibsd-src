/*-
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Run a command as the leader of a new session: setsid(2), then exec.
 */

#include <err.h>
#include <stdlib.h>
#include <unistd.h>

int
main(int argc, char **argv)
{

	if (argc < 2)
		errx(EXIT_FAILURE, "usage: h_sessleader command [arg ...]");
	if (setsid() == -1)
		err(EXIT_FAILURE, "setsid");
	execvp(argv[1], argv + 1);
	err(EXIT_FAILURE, "%s", argv[1]);
}
