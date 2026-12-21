/*-
 * Copyright (c) 2026 The aiBSD contributors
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

/*
 * Report which of the POSIX rules the kernel applies to this program:
 * one line per rule, "strict" or "lenient".
 */

#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/select.h>

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>

int
main(void)
{
	fd_set *set;
	void *p;
	int n;

	/* mmap() with neither MAP_SHARED nor MAP_PRIVATE */
	p = mmap(NULL, 4096, PROT_READ, MAP_ANON, -1, 0);
	if (p == MAP_FAILED && errno == EINVAL)
		printf("mmap strict\n");
	else if (p != MAP_FAILED)
		printf("mmap lenient\n");
	else
		printf("mmap error %d\n", errno);

	/* select() with nfds above FD_SETSIZE, on empty sets */
	set = calloc(2, sizeof(fd_set));
	if (set == NULL)
		return 1;
	n = select(FD_SETSIZE + 1, set, NULL, NULL,
	    &(struct timeval){ 0, 0 });
	if (n == -1 && errno == EINVAL)
		printf("select strict\n");
	else if (n == 0)
		printf("select lenient\n");
	else
		printf("select error %d\n", n == -1 ? errno : 0);
	free(set);

	/* poll() with nfds above the soft descriptor limit */
	{
		struct pollfd pfd[2] = { { .fd = -1 }, { .fd = -1 } };
		struct rlimit rl;

		if (getrlimit(RLIMIT_NOFILE, &rl) == -1)
			return 1;
		rl.rlim_cur = 1;
		if (setrlimit(RLIMIT_NOFILE, &rl) == -1)
			return 1;
		n = poll(pfd, 2, 0);
		if (n == -1 && errno == EINVAL)
			printf("poll strict\n");
		else if (n == 0)
			printf("poll lenient\n");
		else
			printf("poll error %d\n", n == -1 ? errno : 0);
	}
	return 0;
}
