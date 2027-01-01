/*-
 * Copyright (c) 2027 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Creating files from a Linux program when the current directory also
 * exists below the emulation root.  The file "there" exists only below the
 * real root, "new" nowhere.  The names are absolute: relative ones never
 * go to the emulation root.
 * Exits with the line of the first check that fails, modulo 256.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include "h_linux.h"

#include <compat/linux/linux_syscall.h>
#include <compat/linux/common/linux_errno.h>
#include <compat/linux/common/linux_fcntl.h>

#define	CHECK(x)	do {						\
	if (!(x))							\
		exit(__LINE__ % 256 == 0 ? 255 : __LINE__ % 256);	\
} while (0)

#define	getcwd(b, n)	(int)syscall(LINUX_SYS___getcwd, (register_t)(b), \
			    (register_t)(n))

static char path[1100];

static const char *
below(const char *dir, const char *name)
{
	char *p = path;

	while (*dir != '\0')
		*p++ = *dir++;
	*p++ = '/';
	while (*name != '\0')
		*p++ = *name++;
	*p = '\0';
	return path;
}

static void
put(const char *name, const char *text)
{
	int fd;

	CHECK((fd = open(name,
	    LINUX_O_WRONLY | LINUX_O_CREAT | LINUX_O_TRUNC, 0644)) != -1);
	CHECK(write(fd, text, strlen(text)) == (ssize_t)strlen(text));
	CHECK(close(fd) == 0);
}

void
_start(void)
{
	static char dir[1024];

	CHECK(getcwd(dir, sizeof(dir)) != -1);
	put(below(dir, "there"), "linux\n");
	put(below(dir, "new"), "linux\n");

	/* A directory is one, with O_CREAT too: no file appears. */
	CHECK(open(below(dir, "dir"), LINUX_O_WRONLY | LINUX_O_CREAT, 0644) ==
	    -1 && errno == LINUX_EISDIR);

	/* A symbolic link below the real root leads where it says. */
	put(below(dir, "dangling"), "linux\n");

	CHECK(open(below(dir, "loop"), LINUX_O_WRONLY | LINUX_O_CREAT, 0644) ==
	    -1 && errno == LINUX_ELOOP);
	exit(0);
}
