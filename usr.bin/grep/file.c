/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors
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
 * Reading.  A part of the file is in memory at a time: whole lines, which
 * are searched together, and at the end the start of a line, which goes to
 * the front of the buffer before more is read.  The buffer grows when a
 * line, with what has to be kept before it, does not fit.
 */

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "grep.h"

#define	BUFFER	((size_t)128 * 1024)

extern char **environ;

/* One file is open at a time, so they all use this. */
static char	*buffer;
static size_t	 bufsize;

/*
 * Replace the file by what gzip(1) makes of it, which knows several
 * formats and copies what is in none of them.
 */
static int
decompress(struct file *f)
{
	static const char *const paths[] = {
		"/usr/bin/gzip", "/rescue/gzip"
	};
	static char name[] = "gzip", flags[] = "-cdfq";
	char *const args[] = { name, flags, NULL };
	posix_spawn_file_actions_t fa;
	size_t i;
	int error, p[2];

	if (pipe(p) == -1)
		return errno;
	if ((error = posix_spawn_file_actions_init(&fa)) != 0)
		goto out;
	if (f->fd != STDIN_FILENO &&
	    ((error = posix_spawn_file_actions_adddup2(&fa, f->fd,
	    STDIN_FILENO)) != 0 ||
	    (error = posix_spawn_file_actions_addclose(&fa, f->fd)) != 0))
		goto destroy;
	if ((error = posix_spawn_file_actions_adddup2(&fa, p[1],
	    STDOUT_FILENO)) != 0 ||
	    (error = posix_spawn_file_actions_addclose(&fa, p[0])) != 0 ||
	    (error = posix_spawn_file_actions_addclose(&fa, p[1])) != 0)
		goto destroy;
	for (i = 0; i < __arraycount(paths); i++) {
		error = posix_spawn(&f->child, paths[i], &fa, NULL, args,
		    environ);
		if (error != ENOENT)
			break;
	}
destroy:
	posix_spawn_file_actions_destroy(&fa);
out:
	close(p[1]);
	if (error != 0) {
		f->child = 0;
		close(p[0]);
		return error;
	}
	if (f->fd != STDIN_FILENO)
		close(f->fd);
	f->fd = p[0];
	f->regular = false;
	return 0;
}

/*
 * Open a file, or the standard input if path is NULL.  Returns 0, an error
 * number, or one of the GREP_* below zero.
 */
int
grep_open(struct file *f, const char *path)
{
	static struct stat out;
	static int outknown;
	struct stat st;
	int error;

	memset(f, 0, sizeof(*f));
	f->fd = STDIN_FILENO;
	if (path != NULL) {
		/* Opening alone can wait for a writer, or wind a tape. */
		if (devbehave == DEV_SKIP && stat(path, &st) == 0 &&
		    !S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode))
			return GREP_LEAVEOUT;
		if ((f->fd = open(path, O_RDONLY | O_CLOEXEC)) == -1)
			return errno;
	}
	if (fstat(f->fd, &st) == -1) {
		error = errno;
		goto bad;
	}
	if (S_ISDIR(st.st_mode)) {
		error = dirbehave == DIR_READ ? EISDIR : GREP_LEAVEOUT;
		goto bad;
	}
	if ((f->regular = S_ISREG(st.st_mode))) {
		f->size = st.st_size;
		if (path == NULL &&
		    (f->start = lseek(f->fd, 0, SEEK_CUR)) == -1)
			f->start = 0;
		if (outknown == 0)
			outknown = fstat(STDOUT_FILENO, &out) == 0 &&
			    S_ISREG(out.st_mode) ? 1 : -1;
		/* Reading what is written here may have no end. */
		if (outknown == 1 && printing && st.st_dev == out.st_dev &&
		    st.st_ino == out.st_ino &&
		    (path != NULL || st.st_size > f->start)) {
			error = GREP_ISOUTPUT;
			goto bad;
		}
	}
	if (zflag && (error = decompress(f)) != 0)
		goto bad;
	if (buffer == NULL)
		buffer = grep_malloc(bufsize = BUFFER);
	f->buf = buffer;
	return 0;
bad:
	if (path != NULL)
		close(f->fd);
	return error;
}

/* Is there room to read into, without grep_drop()? */
bool
grep_room(const struct file *f)
{

	return bufsize - f->len > bufsize / 4;
}

/* Forget what is before the offset keep, and make room after the rest. */
void
grep_drop(struct file *f, off_t keep)
{
	const size_t n = (size_t)(keep - f->base);

	f->len -= n;
	memmove(buffer, buffer + n, f->len);
	f->base = keep;
	if (f->len > bufsize / 2) {
		if (bufsize > SIZE_MAX / 4)
			errc(2, ENOMEM, NULL);
		buffer = grep_realloc(buffer, bufsize *= 2);
	}
	f->buf = buffer;
}

/*
 * Read more.  At the end of the file, what is in memory gets the end of a
 * line if it lacks one.  Returns 0 or an error number.
 */
int
grep_read(struct file *f)
{
	struct pollfd pfd;
	char *p;
	ssize_t n;

	/* One byte is for the end of the last line. */
	while (!f->eof && bufsize - f->len > 1) {
		/* Show what there is before waiting for more. */
		if (!f->regular && unflushed) {
			pfd.fd = f->fd;
			pfd.events = POLLIN;
			if (poll(&pfd, 1, 0) == 0) {
				fflush(stdout);
				unflushed = false;
			}
		}
		p = buffer + f->len;
		n = read(f->fd, p, bufsize - f->len - 1);
		if (n == -1) {
			if (errno == EINTR)
				continue;
			return errno;
		}
		if (n == 0)
			f->eof = true;
		f->len += (size_t)n;
		if (!f->binary && binbehave != BINFILE_TEXT &&
		    fileeol != '\0' && memchr(p, '\0', (size_t)n) != NULL)
			f->binary = true;
		if (!f->regular)
			break;
		/* This saves a read(2) for most files. */
		if (f->size > 0 &&
		    f->start + f->base + (off_t)f->len == f->size)
			f->eof = true;
	}
	if (f->eof && f->len != 0 && buffer[f->len - 1] != fileeol) {
		buffer[f->len++] = fileeol;
		f->added = true;
	}
	return 0;
}

/*
 * Close the file.  What was not searched, from the offset done on, is left
 * on the standard input for who reads that next.  Returns false if gzip(1)
 * had something to complain about.
 */
bool
grep_close(struct file *f, off_t done)
{
	int status;

	if (f->child != 0) {
		close(f->fd);
		while (waitpid(f->child, &status, 0) == -1)
			if (errno != EINTR)
				return false;
		/* If it was cut short, it cannot help it. */
		return !f->eof || (WIFEXITED(status) &&
		    WEXITSTATUS(status) == 0);
	}
	if (f->fd != STDIN_FILENO)
		close(f->fd);
	else if (f->regular && !(f->eof && done == f->base + (off_t)f->len))
		(void)lseek(f->fd, f->start + done, SEEK_SET);
	return true;
}
