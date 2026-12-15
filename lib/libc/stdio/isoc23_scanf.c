/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The C23 entry points of the scanf family.  C23 (7.23.6.2) lets %i take
 * a 0b or 0B prefix, which changes what existing programs read ("0b1"
 * was 0, now 1); <stdio.h> binds the names to these in C23 mode, and the
 * classic names keep the old behaviour.
 */

#include <sys/cdefs.h>

#include <locale.h>
#include <stdarg.h>
#include <stdio.h>

#include "reentrant.h"
#include "setlocale_local.h"
#include "local.h"

int	__isoc23_scanf(const char * __restrict, ...) __scanflike(1, 2);
int	__isoc23_scanf_l(locale_t, const char * __restrict, ...) __scanflike(2,
    3);
int	__isoc23_fscanf(FILE * __restrict, const char * __restrict,
    ...) __scanflike(2, 3);
int	__isoc23_fscanf_l(FILE * __restrict, locale_t, const char * __restrict,
    ...) __scanflike(3, 4);
int	__isoc23_sscanf(const char * __restrict, const char * __restrict,
    ...) __scanflike(2, 3);
int	__isoc23_sscanf_l(const char * __restrict, locale_t,
    const char * __restrict, ...) __scanflike(3, 4);
int	__isoc23_vscanf(const char * __restrict, va_list) __scanflike(1, 0);
int	__isoc23_vscanf_l(locale_t, const char * __restrict,
    va_list) __scanflike(2, 0);
int	__isoc23_vfscanf(FILE * __restrict, const char * __restrict,
    va_list) __scanflike(2, 0);
int	__isoc23_vfscanf_l(FILE * __restrict, locale_t,
    const char * __restrict, va_list) __scanflike(3, 0);
int	__isoc23_vsscanf(const char * __restrict, const char * __restrict,
    va_list) __scanflike(2, 0);
int	__isoc23_vsscanf_l(const char * __restrict, locale_t,
    const char * __restrict, va_list) __scanflike(3, 0);

int
__isoc23_vfscanf_l(FILE * __restrict fp, locale_t loc,
    const char * __restrict fmt, va_list ap)
{
	return __svfscanf_x(fp, loc, fmt, ap, 1);
}

int
__isoc23_vfscanf(FILE * __restrict fp, const char * __restrict fmt, va_list ap)
{
	return __svfscanf_x(fp, _current_locale(), fmt, ap, 1);
}

int
__isoc23_vscanf_l(locale_t loc, const char * __restrict fmt, va_list ap)
{
	return __svfscanf_x(stdin, loc, fmt, ap, 1);
}

int
__isoc23_vscanf(const char * __restrict fmt, va_list ap)
{
	return __svfscanf_x(stdin, _current_locale(), fmt, ap, 1);
}

int
__isoc23_vsscanf_l(const char * __restrict str, locale_t loc,
    const char * __restrict fmt, va_list ap)
{
	return __vsscanf_x(str, loc, fmt, ap, 1);
}

int
__isoc23_vsscanf(const char * __restrict str, const char * __restrict fmt,
    va_list ap)
{
	return __vsscanf_x(str, _current_locale(), fmt, ap, 1);
}

int
__isoc23_fscanf_l(FILE * __restrict fp, locale_t loc,
    const char * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __svfscanf_x(fp, loc, fmt, ap, 1);
	va_end(ap);
	return ret;
}

int
__isoc23_fscanf(FILE * __restrict fp, const char * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __svfscanf_x(fp, _current_locale(), fmt, ap, 1);
	va_end(ap);
	return ret;
}

int
__isoc23_scanf_l(locale_t loc, const char * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __svfscanf_x(stdin, loc, fmt, ap, 1);
	va_end(ap);
	return ret;
}

int
__isoc23_scanf(const char * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __svfscanf_x(stdin, _current_locale(), fmt, ap, 1);
	va_end(ap);
	return ret;
}

int
__isoc23_sscanf_l(const char * __restrict str, locale_t loc,
    const char * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __vsscanf_x(str, loc, fmt, ap, 1);
	va_end(ap);
	return ret;
}

int
__isoc23_sscanf(const char * __restrict str, const char * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __vsscanf_x(str, _current_locale(), fmt, ap, 1);
	va_end(ap);
	return ret;
}
