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
 * Kernel-side tests of small drm2 Linux compat helpers (strings, lists,
 * overflow checks, ordering macros, static definitions); see
 * drm_linux_tests.h.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/compiler.h>
#include <linux/list.h>
#include <linux/llist.h>
#include <linux/mutex.h>
#include <linux/overflow.h>
#include <linux/spinlock.h>
#include <linux/srcu.h>
#include <linux/static_init_netbsd.h>
#include <linux/string.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

const char *
drm_linux_test_misc_strings(void)
{
	char buf[6], big[16];
	const char *s = "abc=def";

	/* Two-argument strscpy takes the array's size.  */
	CHECK(strscpy(buf, "hello") == 5);
	CHECK(strcmp(buf, "hello") == 0);
	CHECK(strscpy(buf, "toolong") == -E2BIG);
	CHECK(strcmp(buf, "toolo") == 0);
	CHECK(strscpy(buf, "ab", 2) == -E2BIG);
	CHECK(strcmp(buf, "a") == 0);
	memset(big, 'x', sizeof(big));
	CHECK(strscpy_pad(big, "hi") == 2);
	CHECK(big[2] == '\0' && big[15] == '\0');

	/* strnchr looks at most count bytes, and stops at NUL.  */
	CHECK(strnchr(s, 7, '=') == s + 3);
	CHECK(strnchr(s, 3, '=') == NULL);
	CHECK(strnchr(s, 100, 'z') == NULL);
	CHECK(strnchr(s, 100, 'f') == s + 6);
	return NULL;
}

struct item {
	struct list_head	head;
	int			n;
};

const char *
drm_linux_test_misc_lists(void)
{
	struct item it[5];
	struct list_head list, cut;
	struct llist_node node;
	struct item *p;
	int i, n;

	INIT_LIST_HEAD(&list);
	for (i = 0; i < 5; i++) {
		it[i].n = i;
		list_add_tail(&it[i].head, &list);
	}
	/* Cut [0, 1, 2] before 3.  */
	list_cut_before(&cut, &list, &it[3].head);
	n = 0;
	list_for_each_entry(p, &cut, head)
		CHECK(p->n == n++);
	CHECK(n == 3);
	list_for_each_entry(p, &list, head)
		CHECK(p->n == n++);
	CHECK(n == 5);
	/* Cutting before the first entry moves nothing.  */
	list_cut_before(&cut, &list, list.next);
	CHECK(list_empty(&cut));
	CHECK(list_first_entry(&list, struct item, head)->n == 3);

	init_llist_node(&node);
	CHECK(!llist_on_list(&node));
	node.next = NULL;
	CHECK(llist_on_list(&node));

	/* Ranges: [start, start + size) within [0, max).  */
	CHECK(!range_overflows(0u, 10u, 10u));
	CHECK(range_overflows(1u, 10u, 10u));
	CHECK(range_overflows(10u, 0u, 10u));
	CHECK(!range_end_overflows(10u, 0u, 10u));
	CHECK(range_overflows((uint64_t)UINT64_MAX - 1, (uint64_t)4,
		(uint64_t)UINT64_MAX));
	CHECK(range_overflows_t(uint32_t, 5, 6, 10));

	/* Release/acquire through pointers.  */
	n = 0;
	smp_store_release(&n, 42);
	CHECK(smp_load_acquire(&n) == 42);
	return NULL;
}

static DEFINE_MUTEX(misc_mutex);
static DEFINE_SPINLOCK(misc_spin);
DEFINE_STATIC_SRCU(misc_srcu);

const char *
drm_linux_test_misc_static(void)
{
	int idx;

	drm_linux_test_setup();
	LINUX_STATIC_INIT_RUN();

	mutex_lock(&misc_mutex);
	CHECK(mutex_is_locked(&misc_mutex));
	mutex_unlock(&misc_mutex);

	spin_lock(&misc_spin);
	CHECK(spin_is_locked(&misc_spin));
	spin_unlock(&misc_spin);

	idx = srcu_read_lock(&misc_srcu);
	srcu_read_unlock(&misc_srcu, idx);
	synchronize_srcu(&misc_srcu);

	LINUX_STATIC_FINI_RUN();
	return NULL;
}
