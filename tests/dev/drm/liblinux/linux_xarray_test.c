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

/*
 * Kernel-side tests of the drm2 Linux xarray emulation (linux_xa.c)
 * and static initialization (linux_static_init.c).  Compiled into the
 * private rump library; t_linux_xarray calls each function and fails
 * with the returned message unless it is NULL.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/xarray.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

static int objs[64];		/* entries must be 4-byte aligned */

const char *
drm_linux_test_xa_basic(void)
{
	struct xarray xa;

	xa_init_flags(&xa, 0);
	CHECK(xa_empty(&xa));
	CHECK(xa_store(&xa, 5, &objs[0], GFP_KERNEL) == &objs[0]);
	CHECK(xa_load(&xa, 5) == &objs[0]);
	CHECK(xa_load(&xa, 6) == NULL);
	/* Replacing returns the old entry.  */
	CHECK(xa_store(&xa, 5, &objs[1], GFP_KERNEL) == &objs[0]);
	CHECK(xa_load(&xa, 5) == &objs[1]);
	CHECK(!xa_empty(&xa));
	CHECK(xa_erase(&xa, 5) == &objs[1]);
	CHECK(xa_erase(&xa, 5) == NULL);
	CHECK(xa_empty(&xa));
	xa_destroy(&xa);
	return NULL;
}

/* drm_minor_acquire's pattern: xa_load with xa_lock held.  */
const char *
drm_linux_test_xa_load_under_lock(void)
{
	struct xarray xa;
	void *a, *b, *c;

	xa_init_flags(&xa, 0);
	CHECK(xa_store(&xa, 1, &objs[0], GFP_KERNEL) == &objs[0]);
	xa_lock(&xa);
	a = xa_load(&xa, 1);
	b = __xa_store(&xa, 2, &objs[1], GFP_KERNEL);
	c = __xa_erase(&xa, 1);
	xa_unlock(&xa);
	CHECK(a == &objs[0]);
	CHECK(b == &objs[1]);
	CHECK(c == &objs[0]);
	CHECK(xa_load(&xa, 2) == &objs[1]);
	xa_destroy(&xa);
	return NULL;
}

const char *
drm_linux_test_xa_alloc_limits(void)
{
	struct xarray xa;
	uint32_t id;
	int i;

	xa_init_flags(&xa, XA_FLAGS_ALLOC);
	for (i = 0; i < 4; i++) {
		CHECK(xa_alloc(&xa, &id, &objs[i], XA_LIMIT(10, 13),
			GFP_KERNEL) == 0);
		CHECK(id == 10 + (uint32_t)i);
	}
	CHECK(xa_alloc(&xa, &id, &objs[4], XA_LIMIT(10, 13), GFP_KERNEL) ==
	    -EBUSY);
	/* A freed id is reused.  */
	CHECK(xa_erase(&xa, 11) == &objs[1]);
	CHECK(xa_alloc(&xa, &id, &objs[5], XA_LIMIT(10, 13), GFP_KERNEL) ==
	    0);
	CHECK(id == 11);
	xa_destroy(&xa);
	return NULL;
}

const char *
drm_linux_test_xa_iterate(void)
{
	static const unsigned long keys[] = { 0, 3, 7, 1000, ULONG_MAX };
	struct xarray xa;
	unsigned long index;
	void *entry;
	size_t i, n;

	xa_init_flags(&xa, 0);
	for (i = 0; i < __arraycount(keys); i++)
		(void)xa_store(&xa, keys[i], &objs[i], GFP_KERNEL);

	n = 0;
	xa_for_each(&xa, index, entry) {
		CHECK(n < __arraycount(keys));
		CHECK(index == keys[n]);
		CHECK(entry == &objs[n]);
		n++;
	}
	CHECK(n == __arraycount(keys));

	n = 0;
	xa_for_each_start(&xa, index, entry, 4)
		n++;
	CHECK(n == 3);			/* 7, 1000, ULONG_MAX */

	/* An entry exactly at the (inclusive) max is found.  */
	index = 3;
	CHECK(xa_find_after(&xa, &index, 7, -1) == &objs[2]);
	CHECK(index == 7);
	/* No wraparound past ULONG_MAX.  */
	index = ULONG_MAX;
	CHECK(xa_find_after(&xa, &index, ULONG_MAX, -1) == NULL);

	xa_destroy(&xa);
	return NULL;
}

static DEFINE_XARRAY_ALLOC(static_xa);

const char *
drm_linux_test_xa_static(void)
{
	uint32_t id;

	LINUX_STATIC_INIT_RUN();
	LINUX_STATIC_INIT_RUN();	/* built-in kernels run it per module */
	CHECK(xa_empty(&static_xa));
	CHECK(xa_alloc(&static_xa, &id, &objs[0], xa_limit_32b,
		GFP_KERNEL) == 0);
	CHECK(xa_load(&static_xa, id) == &objs[0]);
	CHECK(xa_erase(&static_xa, id) == &objs[0]);
	LINUX_STATIC_FINI_RUN();
	return NULL;
}
