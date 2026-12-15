/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The C23 entry points of the wscanf family.  C23 (7.31.2.2) lets %i take
 * a 0b or 0B prefix, which changes what existing programs read ("0b1"
 * was 0, now 1); <wchar.h> binds the names to these in C23 mode, and the
 * classic names keep the old behaviour.
 */

#include <sys/cdefs.h>

#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>
#include "reentrant.h"
#include "setlocale_local.h"
#include "local.h"

int	__isoc23_wscanf(const wchar_t * __restrict, ...);
int	__isoc23_wscanf_l(locale_t, const wchar_t * __restrict, ...);
int	__isoc23_fwscanf(FILE * __restrict, const wchar_t * __restrict, ...);
int	__isoc23_fwscanf_l(FILE * __restrict, locale_t,
    const wchar_t * __restrict, ...);
int	__isoc23_swscanf(const wchar_t * __restrict,
    const wchar_t * __restrict, ...);
int	__isoc23_swscanf_l(const wchar_t * __restrict, locale_t,
    const wchar_t * __restrict, ...);
int	__isoc23_vwscanf(const wchar_t * __restrict, va_list);
int	__isoc23_vwscanf_l(locale_t, const wchar_t * __restrict, va_list);
int	__isoc23_vfwscanf(FILE * __restrict, const wchar_t * __restrict,
    va_list);
int	__isoc23_vfwscanf_l(FILE * __restrict, locale_t,
    const wchar_t * __restrict, va_list);
int	__isoc23_vswscanf(const wchar_t * __restrict,
    const wchar_t * __restrict, va_list);
int	__isoc23_vswscanf_l(const wchar_t * __restrict, locale_t,
    const wchar_t * __restrict, va_list);

int
__isoc23_vfwscanf_l(FILE * __restrict fp, locale_t loc,
    const wchar_t * __restrict fmt, va_list ap)
{
	return __vfwscanf_x(fp, loc, fmt, ap, 1);
}

int
__isoc23_vfwscanf(FILE * __restrict fp, const wchar_t * __restrict fmt,
    va_list ap)
{
	return __vfwscanf_x(fp, _current_locale(), fmt, ap, 1);
}

int
__isoc23_vwscanf_l(locale_t loc, const wchar_t * __restrict fmt, va_list ap)
{
	return __vfwscanf_x(stdin, loc, fmt, ap, 1);
}

int
__isoc23_vwscanf(const wchar_t * __restrict fmt, va_list ap)
{
	return __vfwscanf_x(stdin, _current_locale(), fmt, ap, 1);
}

int
__isoc23_vswscanf_l(const wchar_t * __restrict str, locale_t loc,
    const wchar_t * __restrict fmt, va_list ap)
{
	return __vswscanf_x(str, loc, fmt, ap, 1);
}

int
__isoc23_vswscanf(const wchar_t * __restrict str,
    const wchar_t * __restrict fmt, va_list ap)
{
	return __vswscanf_x(str, _current_locale(), fmt, ap, 1);
}

int
__isoc23_fwscanf_l(FILE * __restrict fp, locale_t loc,
    const wchar_t * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __vfwscanf_x(fp, loc, fmt, ap, 1);
	va_end(ap);
	return ret;
}

int
__isoc23_fwscanf(FILE * __restrict fp, const wchar_t * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __vfwscanf_x(fp, _current_locale(), fmt, ap, 1);
	va_end(ap);
	return ret;
}

int
__isoc23_wscanf_l(locale_t loc, const wchar_t * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __vfwscanf_x(stdin, loc, fmt, ap, 1);
	va_end(ap);
	return ret;
}

int
__isoc23_wscanf(const wchar_t * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __vfwscanf_x(stdin, _current_locale(), fmt, ap, 1);
	va_end(ap);
	return ret;
}

int
__isoc23_swscanf_l(const wchar_t * __restrict str, locale_t loc,
    const wchar_t * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __vswscanf_x(str, loc, fmt, ap, 1);
	va_end(ap);
	return ret;
}

int
__isoc23_swscanf(const wchar_t * __restrict str,
    const wchar_t * __restrict fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = __vswscanf_x(str, _current_locale(), fmt, ap, 1);
	va_end(ap);
	return ret;
}
