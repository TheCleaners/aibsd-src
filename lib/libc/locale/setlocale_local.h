/* $NetBSD: setlocale_local.h,v 1.18 2024/06/08 21:35:18 joerg Exp $ */

/*-
 * Copyright (c)2008 Citrus Project,
 * All rights reserved.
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

#ifndef _SETLOCALE_LOCAL_H_
#define _SETLOCALE_LOCAL_H_

#include <sys/ctype_bits.h>
#include <sys/queue.h>
#include <locale.h>

#include "ctype_local.h"

#define _LOCALENAME_LEN_MAX 33

#define _C_LOCALE		"C"
#define _POSIX_LOCALE		"POSIX"

extern const char		*_PathLocale;
#define _LOCALE_ALIAS_NAME	"locale.alias"

typedef void *_locale_part_t;

struct _locale_cache_t {
	SLIST_ENTRY(_locale_cache_t) cache_link;
	const char *monetary_name;
	const char *numeric_name;
	const char *message_name;
	struct lconv ldata;
	const char * errlist_prefix;
	const char * const *errlist;
	const char * const **errlistp;
};

struct _locale {
	const struct _locale_cache_t *cache;
	char query[_LOCALENAME_LEN_MAX * (_LC_LAST - 1)];
	const char *part_name[_LC_LAST];
	_locale_part_t part_impl[_LC_LAST];
};

typedef const char *(*_locale_set_t)(const char * __restrict,
    struct _locale * __restrict);

__BEGIN_DECLS
_locale_set_t		_find_category(int);
const char		*_get_locale_env(const char *);
char			*__setlocale(int, const char *);

const char *_generic_LC_ALL_setlocale(
    const char * __restrict, struct _locale * __restrict);
const char *_dummy_LC_COLLATE_setlocale(
    const char * __restrict, struct _locale * __restrict);
const char *_citrus_LC_CTYPE_setlocale(
    const char * __restrict, struct _locale * __restrict);
const char *_citrus_LC_MONETARY_setlocale(
    const char * __restrict, struct _locale * __restrict);
const char *_citrus_LC_NUMERIC_setlocale(
    const char * __restrict, struct _locale * __restrict);
const char *_citrus_LC_TIME_setlocale(
    const char * __restrict, struct _locale * __restrict);
const char *_citrus_LC_MESSAGES_setlocale(
    const char * __restrict, struct _locale * __restrict);

int _setlocale_cache(locale_t, struct _locale_cache_t *);
__dso_hidden void _locale_composite(const struct _locale *, char *, size_t);
__END_DECLS

#ifdef _LIBC
extern __dso_hidden const struct _locale_cache_t _C_cache;

/*
 * The locale uselocale(3) installed in this thread, or NULL for the
 * global locale.  libc is always loaded with the program, so its
 * thread-local data is in the static TLS block.
 */
extern __dso_hidden __thread struct _locale *_lc_thread_locale
    __attribute__((__tls_model__("initial-exec")));

/*
 * The calling thread's own locale, or NULL.  Thread-local storage is
 * read only once some thread has called uselocale(3): a program that
 * never does reads none, as before per-thread locales, and keeps
 * working with a thread pointer of its own (_lwp_setprivate(2)).
 */
static __inline struct _locale *
_thread_locale(void)
{

	return __lc_thread_locales() != 0 ? _lc_thread_locale : NULL;
}

static __inline struct _locale *
_current_locale(void)
{
	struct _locale *loc = _thread_locale();

	return loc != NULL ? loc : &_lc_global_locale;
}

/*
 * MB_CUR_MAX of the global locale.  The exported __mb_cur_max is
 * kept at least as large as any locale a thread has installed with
 * uselocale(3): programs compiled before per-thread locales read it
 * directly in every thread, and size buffers by it.
 */
extern __dso_hidden size_t _mb_cur_max_global;
void	_mb_cur_max_set_global(size_t) __dso_hidden;
void	_mb_cur_max_thread(size_t) __dso_hidden;
#endif

extern size_t __mb_len_max_runtime;

#endif /*_SETLOCALE_LOCAL_H_*/
