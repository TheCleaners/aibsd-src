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

#ifndef	_LINUX_CGROUP_DMEM_H_
#define	_LINUX_CGROUP_DMEM_H_

#include <sys/types.h>
#include <sys/stdbool.h>

/* No device-memory cgroup controller: regions are never registered.  */

struct dmem_cgroup_pool_state;

struct dmem_cgroup_ops {
	int	(*reclaim)(struct dmem_cgroup_pool_state *, uint64_t, void *);
};
struct dmem_cgroup_region;

struct dmem_cgroup_init {
	uint64_t			size;
	const struct dmem_cgroup_ops	*ops;
	void				*reclaim_priv;
};

static inline struct dmem_cgroup_region *
dmem_cgroup_register_region(const struct dmem_cgroup_init *init,
    const char *fmt, ...)
{
	(void)init;
	(void)fmt;
	return NULL;
}

static inline void
dmem_cgroup_unregister_region(struct dmem_cgroup_region *region)
{
	(void)region;
}

/*
 * Charging: with no controller every charge succeeds and yields no
 * pool, so eviction is never limited or protected by a cgroup.
 */
static inline int
dmem_cgroup_try_charge(struct dmem_cgroup_region *region, uint64_t size,
    struct dmem_cgroup_pool_state **ret_pool,
    struct dmem_cgroup_pool_state **ret_limit_pool)
{
	(void)region;
	(void)size;
	*ret_pool = NULL;
	if (ret_limit_pool)
		*ret_limit_pool = NULL;
	return 0;
}

static inline void
dmem_cgroup_uncharge(struct dmem_cgroup_pool_state *pool, uint64_t size)
{
	(void)pool;
	(void)size;
}

static inline bool
dmem_cgroup_state_evict_valuable(struct dmem_cgroup_pool_state *limit_pool,
    struct dmem_cgroup_pool_state *test_pool, bool ignore_low,
    bool *ret_hit_low)
{
	(void)limit_pool;
	(void)test_pool;
	(void)ignore_low;
	(void)ret_hit_low;
	return true;
}

static inline void
dmem_cgroup_pool_state_put(struct dmem_cgroup_pool_state *pool)
{
	(void)pool;
}

static inline bool
dmem_cgroup_below_min(struct dmem_cgroup_pool_state *root,
    struct dmem_cgroup_pool_state *test)
{
	(void)root;
	(void)test;
	return false;
}

static inline bool
dmem_cgroup_below_low(struct dmem_cgroup_pool_state *root,
    struct dmem_cgroup_pool_state *test)
{
	(void)root;
	(void)test;
	return false;
}

static inline struct dmem_cgroup_pool_state *
dmem_cgroup_get_common_ancestor(struct dmem_cgroup_pool_state *a,
    struct dmem_cgroup_pool_state *b)
{
	(void)a;
	(void)b;
	return NULL;
}

#endif	/* _LINUX_CGROUP_DMEM_H_ */
