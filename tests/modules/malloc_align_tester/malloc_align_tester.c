/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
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
 * The alignment malloc(9) and kmem(9) give, checked when the module is
 * loaded: malloc(9) memory suits any object (alignof(max_align_t)); a
 * kmem(9) allocation of n bytes is aligned to n, up to the same bound, and
 * to at least 8.  Loading fails, with the first size that is not, if one
 * is not.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/kmem.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/stddef.h>
#include <sys/systm.h>

MODULE(MODULE_CLASS_MISC, malloc_align_tester, NULL);

#define	MAXSIZE		2048
#define	PERSIZE		8		/* objects of each size, held at once */
#define	MAXALIGN	__alignof(max_align_t)

/* What kmem(9) promises for n bytes. */
static size_t
kmem_want(size_t n)
{
	size_t a = 8;

	while (a < MAXALIGN && a < n)
		a <<= 1;
	return a;
}

static int
check(const char *what, void *p, size_t n, size_t want)
{

	if (((uintptr_t)p & (want - 1)) == 0)
		return 0;
	printf("malloc_align_tester: %s(%zu) = %p, not aligned to %zu\n",
	    what, n, p, want);
	return EFAULT;
}

static int
malloc_align_run(void)
{
	void *p[PERSIZE];
	size_t n;
	int i, error = 0;

	for (n = 1; n <= MAXSIZE && error == 0; n++) {
		for (i = 0; i < PERSIZE; i++) {
			p[i] = malloc(n, M_TEMP, M_WAITOK);
			if (error == 0)
				error = check("malloc", p[i], n, MAXALIGN);
		}
		for (i = 0; i < PERSIZE; i++)
			free(p[i], M_TEMP);

		for (i = 0; i < PERSIZE; i++) {
			p[i] = kmem_alloc(n, KM_SLEEP);
			if (error == 0)
				error = check("kmem_alloc", p[i], n,
				    kmem_want(n));
		}
		for (i = 0; i < PERSIZE; i++)
			kmem_free(p[i], n);

		for (i = 0; i < PERSIZE; i++) {
			p[i] = kmem_zalloc(n, KM_SLEEP);
			if (error == 0)
				error = check("kmem_zalloc", p[i], n,
				    kmem_want(n));
		}
		for (i = 0; i < PERSIZE; i++)
			kmem_free(p[i], n);

		for (i = 0; i < PERSIZE; i++) {
			p[i] = kmem_intr_alloc(n, KM_SLEEP);
			if (error == 0)
				error = check("kmem_intr_alloc", p[i], n,
				    kmem_want(n));
		}
		for (i = 0; i < PERSIZE; i++)
			kmem_intr_free(p[i], n);
	}
	if (error == 0)
		printf("malloc_align_tester: sizes 1 to %d aligned "
		    "(malloc %zu)\n", MAXSIZE, (size_t)MAXALIGN);
	return error;
}

static int
malloc_align_tester_modcmd(modcmd_t cmd, void *arg)
{

	switch (cmd) {
	case MODULE_CMD_INIT:
		return malloc_align_run();
	case MODULE_CMD_FINI:
		return 0;
	default:
		return ENOTTY;
	}
}
