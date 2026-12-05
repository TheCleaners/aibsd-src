/*	$NetBSD: __mb_cur_max.c,v 1.3 2024/01/20 14:52:47 christos Exp $	*/

/*-
 * Copyright (c)1999 Citrus Project,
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

#include <sys/cdefs.h>
#if defined(LIBC_SCCS) && !defined(lint)
__RCSID("$NetBSD: __mb_cur_max.c,v 1.3 2024/01/20 14:52:47 christos Exp $");
#endif /* LIBC_SCCS and not lint */

#include <sys/types.h>
#include <limits.h>
#include <stdlib.h>
#include "setlocale_local.h"

/*
 * __mb_cur_max is what MB_CUR_MAX read before per-thread locales, and
 * what binaries compiled then still read in every thread.  It is the
 * global locale's value until a thread installs a locale of its own;
 * from then on, the largest of the global value and every value a
 * thread has installed, so that such a binary running in that thread
 * sizes its buffers large enough.  New code reads the global value
 * (_mb_cur_max_global) or its thread's (<stdlib.h>, uselocale.c).
 */
size_t __mb_cur_max = 1;
size_t _mb_cur_max_global = 1;
static size_t mb_cur_max_threads = 1;	/* largest a thread installed */
size_t __mb_len_max_runtime = MB_LEN_MAX;

static void
raise_to(size_t *p, size_t v)
{
	size_t cur = __atomic_load_n(p, __ATOMIC_SEQ_CST);

	while (cur < v && !__atomic_compare_exchange_n(p, &cur, v, 0,
	    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
		continue;
}

/* setlocale(3) changed the global locale's LC_CTYPE. */
void
_mb_cur_max_set_global(size_t v)
{
	size_t t;

	_mb_cur_max_global = v;
	t = __atomic_load_n(&mb_cur_max_threads, __ATOMIC_SEQ_CST);
	__atomic_store_n(&__mb_cur_max, v > t ? v : t, __ATOMIC_SEQ_CST);
	/* A thread may have raised the bound meanwhile: raise again. */
	raise_to(&__mb_cur_max,
	    __atomic_load_n(&mb_cur_max_threads, __ATOMIC_SEQ_CST));
}

/* A thread installed a locale whose MB_CUR_MAX is v. */
void
_mb_cur_max_thread(size_t v)
{

	raise_to(&mb_cur_max_threads, v);
	raise_to(&__mb_cur_max, v);
}

