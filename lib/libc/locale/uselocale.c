/*	$NetBSD$	*/

/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/cdefs.h>

#include "namespace.h"

#include <sys/ctype_bits.h>
#include <locale.h>
#include <stdlib.h>

#include "runetype_local.h"
#include "setlocale_local.h"

#ifdef __weak_alias
__weak_alias(uselocale, _uselocale)
#endif

__thread struct _locale *_lc_thread_locale
    __attribute__((__tls_model__("initial-exec")));

/*
 * Nonzero once some thread has installed a locale of its own.  Until
 * then the <ctype.h> macros and MB_CUR_MAX read the global tables
 * directly; afterwards they ask the functions below, which follow the
 * calling thread.  Never reset: a thread may hold its locale forever.
 */
int _lc_thread_locales;

#define	RUNE_LOCALE(loc)	((_RuneLocale *)(loc)->part_impl[LC_CTYPE])

/*
 * Make newloc the calling thread's current locale: LC_GLOBAL_LOCALE
 * returns the thread to the global locale, (locale_t)0 only queries.
 * Returns the locale that was current, LC_GLOBAL_LOCALE if none was
 * installed.
 */
locale_t
uselocale(locale_t newloc)
{
	struct _locale *old = _thread_locale();

	if (newloc == LC_GLOBAL_LOCALE)
		_lc_thread_locale = NULL;
	else if (newloc != NULL) {
		/*
		 * Relaxed is enough: only this thread has a locale of its
		 * own, and it sees its own store.  Other threads may see
		 * either value, and both are right for them.
		 */
		if (__atomic_load_n(&_lc_thread_locales, __ATOMIC_RELAXED) == 0)
			__atomic_store_n(&_lc_thread_locales, 1,
			    __ATOMIC_RELAXED);
		_mb_cur_max_thread(_mb_cur_max_l(newloc));
		_lc_thread_locale = newloc;
	}
	return old != NULL ? old : LC_GLOBAL_LOCALE;
}

const unsigned short *
_ctype_tab_cur(void)
{
	struct _locale *loc = _thread_locale();

	return loc != NULL ? RUNE_LOCALE(loc)->rl_ctype_tab : _ctype_tab_;
}

const short *
_tolower_tab_cur(void)
{
	struct _locale *loc = _thread_locale();

	return loc != NULL ? RUNE_LOCALE(loc)->rl_tolower_tab : _tolower_tab_;
}

const short *
_toupper_tab_cur(void)
{
	struct _locale *loc = _thread_locale();

	return loc != NULL ? RUNE_LOCALE(loc)->rl_toupper_tab : _toupper_tab_;
}

size_t
_mb_cur_max_cur(void)
{
	struct _locale *loc = _thread_locale();

	return loc != NULL ? _mb_cur_max_l(loc) : _mb_cur_max_global;
}
