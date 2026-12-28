/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/* Error numbers, and what to do about what isn't there. */

#include "glibc.h"

#include <sys/param.h>

#include <err.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

_Thread_local int gl_errno;

/* From sys/compat/linux; its numbers are negative. */
extern const int native_to_linux_errno[];

int
gl_from_errno(int e)
{

	if (e < 0 || e > ELAST)
		return LINUX_EINVAL;
	/* Only said of what is not the expected type of file. */
	if (e == EFTYPE)
		return LINUX_ELOOP;
	if (e == ENOATTR)
		return LINUX_ENODATA;
	return -native_to_linux_errno[e];
}

/* Returns -1 for what has no counterpart. */
int
gl_to_errno(int e)
{

	switch (e) {
	case 0:
		return 0;
	case LINUX_ENOSYS:
		return ENOSYS;
	case LINUX_ENODATA:
		return ENODATA;
	}
	for (int i = 1; i <= ELAST; i++) {
		if (native_to_linux_errno[i] == -e)
			return i;
	}
	return -1;
}

GLIBC(int *, __errno_location, (void))
{

	return &gl_errno;
}

GLIBC(char *, strerror, (int e))
{
	static _Thread_local char buf[40];
	const int n = gl_to_errno(e);

	if (n >= 0)
		return strerror(n);
	snprintf(buf, sizeof(buf), "Unknown error %d", e);
	return buf;
}

/* The one that may return a string of its own. */
GLIBC(char *, strerror_r, (int e, char *buf, size_t len))
{

	strlcpy(buf, gl_strerror(e), len);
	return buf;
}

GLIBC(int, __xpg_strerror_r, (int e, char *buf, size_t len))
{

	if (strlcpy(buf, gl_strerror(e), len) >= len)
		return LINUX_ERANGE;
	return gl_to_errno(e) < 0 ? LINUX_EINVAL : 0;
}

GLIBC(void, perror, (const char *s))
{

	if (s != NULL && *s != '\0')
		fprintf(stderr, "%s: ", s);
	fprintf(stderr, "%s\n", gl_strerror(gl_errno));
}

static void
vwarnc_(bool e, const char *fmt, va_list ap)
{
	const int err = gl_errno;
	char *mem;

	fprintf(stderr, "%s: ", getprogname());
	if (fmt != NULL) {
		vfprintf(stderr, gl_format(fmt, &mem), ap);
		free(mem);
	}
	if (e)
		fprintf(stderr, "%s%s", fmt != NULL ? ": " : "",
		    gl_strerror(err));
	fputc('\n', stderr);
}

GLIBC(void, warnx, (const char *fmt, ...))
{
	va_list ap;

	va_start(ap, fmt);
	vwarnc_(false, fmt, ap);
	va_end(ap);
}

GLIBC(void, warn, (const char *fmt, ...))
{
	va_list ap;

	va_start(ap, fmt);
	vwarnc_(true, fmt, ap);
	va_end(ap);
}

static void
vmissing(const char *fmt, va_list ap)
{
	char buf[256];
	int n;

	n = snprintf(buf, sizeof(buf), "%s: glibc(7): ", getprogname());
	if (n < 0 || (size_t)n >= sizeof(buf))
		n = 0;
	vsnprintf(buf + n, sizeof(buf) - (size_t)n - 1, fmt, ap);
	strlcat(buf, "\n", sizeof(buf));
	(void)write(STDERR_FILENO, buf, strlen(buf));
}

void
gl_missing(const char *fmt, ...)
{
	const int e = errno;
	va_list ap;

	va_start(ap, fmt);
	vmissing(fmt, ap);
	va_end(ap);
	errno = e;
}

void
gl_die(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vmissing(fmt, ap);
	va_end(ap);
	abort();
}

GLIBC(void, __assert_fail, (const char *expr, const char *file,
    unsigned int line, const char *func))
{

	fprintf(stderr, "%s: %s:%u: %s: Assertion `%s' failed.\n",
	    getprogname(), file, line, func != NULL ? func : "?", expr);
	abort();
}

/* "rest" gets the bits that are not in the table. */
unsigned int
gl_to_bits(const struct gl_bits *t, size_t n, unsigned int l,
    unsigned int *rest)
{
	unsigned int r = 0;

	for (; n > 0; t++, n--) {
		if ((l & t->l) == t->l) {
			r |= t->n;
			l &= ~t->l;
		}
	}
	if (rest != NULL)
		*rest = l;
	return r;
}

unsigned int
gl_from_bits(const struct gl_bits *t, size_t n, unsigned int f)
{
	unsigned int r = 0;

	for (; n > 0; t++, n--) {
		if (t->n != 0 && (f & t->n) == t->n)
			r |= t->l;
	}
	return r;
}
