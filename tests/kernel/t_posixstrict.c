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
 * Programs built for this release get POSIX rules that older binaries,
 * built without them, are spared: the version in their NetBSD note
 * decides at exec time, and fork passes the choice on.
 */

#include <sys/stat.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "h_macros.h"

#define	OLD_VERSION	1100000000	/* 11.0 */

static void
helper_path(const atf_tc_t *tc, char *buf, size_t len)
{

	snprintf(buf, len, "%s/h_posixstrict",
	    atf_tc_get_config_var(tc, "srcdir"));
}

/* Run prog and return its output. */
static void
run(const char *prog, char *out, size_t len)
{
	int pfd[2], status;
	ssize_t n;
	size_t got = 0;
	pid_t pid;

	RL(pipe(pfd));
	RL(pid = fork());
	if (pid == 0) {
		dup2(pfd[1], STDOUT_FILENO);
		execl(prog, "h_posixstrict", (char *)NULL);
		_exit(127);
	}
	close(pfd[1]);
	while (got < len - 1 &&
	    (n = read(pfd[0], out + got, len - 1 - got)) > 0)
		got += n;
	out[got] = '\0';
	close(pfd[0]);
	RL(waitpid(pid, &status, 0));
	ATF_REQUIRE_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "helper failed: status %#x", status);
}

/*
 * Copy the helper with the version in its NetBSD ident note set to
 * OLD_VERSION: namesz 7, descsz 4, type 1, "NetBSD\0" padded to 8.
 */
static void
copy_as_old(const char *from, const char *to)
{
	static const unsigned char hdr[] = {
		7, 0, 0, 0, 4, 0, 0, 0, 1, 0, 0, 0,
		'N', 'e', 't', 'B', 'S', 'D', 0, 0,
	};
	static const unsigned char hdr_be[] = {
		0, 0, 0, 7, 0, 0, 0, 4, 0, 0, 0, 1,
		'N', 'e', 't', 'B', 'S', 'D', 0, 0,
	};
	struct stat st;
	unsigned char *buf;
	uint32_t v = OLD_VERSION;
	size_t i, found = 0;
	int fd;

	RL(fd = open(from, O_RDONLY));
	RL(fstat(fd, &st));
	ATF_REQUIRE((buf = malloc(st.st_size)) != NULL);
	ATF_REQUIRE_EQ(read(fd, buf, st.st_size), st.st_size);
	close(fd);

	for (i = 0; i + sizeof(hdr) + 4 <= (size_t)st.st_size; i++) {
		if (memcmp(buf + i, hdr, sizeof(hdr)) == 0) {
			memcpy(buf + i + sizeof(hdr), &v, 4);
			found++;
		} else if (memcmp(buf + i, hdr_be, sizeof(hdr_be)) == 0) {
			unsigned char *d = buf + i + sizeof(hdr_be);
			d[0] = v >> 24; d[1] = v >> 16; d[2] = v >> 8; d[3] = v;
			found++;
		}
	}
	ATF_REQUIRE_EQ_MSG(found, 1, "%zu ident notes", found);

	RL(fd = open(to, O_WRONLY|O_CREAT|O_TRUNC, 0755));
	ATF_REQUIRE_EQ(write(fd, buf, st.st_size), st.st_size);
	close(fd);
	free(buf);
}

ATF_TC(current_binary_strict);
ATF_TC_HEAD(current_binary_strict, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A program built now gets the POSIX rules for mmap, select "
	    "and poll");
}
ATF_TC_BODY(current_binary_strict, tc)
{
	char prog[PATH_MAX], out[256];

	helper_path(tc, prog, sizeof(prog));
	run(prog, out, sizeof(out));
	ATF_CHECK_STREQ(out, "mmap strict\nselect strict\npoll strict\n");
}

ATF_TC(old_binary_lenient);
ATF_TC_HEAD(old_binary_lenient, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A program whose NetBSD note predates the rules keeps the old "
	    "leniencies");
}
ATF_TC_BODY(old_binary_lenient, tc)
{
	char prog[PATH_MAX], out[256];

	helper_path(tc, prog, sizeof(prog));
	copy_as_old(prog, "h_old");
	run("./h_old", out, sizeof(out));
	ATF_CHECK_STREQ(out, "mmap lenient\nselect lenient\npoll lenient\n");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, current_binary_strict);
	ATF_TP_ADD_TC(tp, old_binary_lenient);
	return atf_no_error();
}
