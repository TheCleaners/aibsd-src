/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * For nvidia_drm, which is written for the drm2 Linux layer's DRM
 * already and needs little else.
 */
#ifndef NVIDIA_DRM_GLUE_H
#define	NVIDIA_DRM_GLUE_H

#include <linux/kernel.h>
#include <linux/atomic.h>
#include <linux/vmalloc.h>

struct mm_struct;
struct rw_semaphore;

/* An address space's lock is no rw_semaphore; only assertions use it. */
int glue_mm_is_locked(struct mm_struct *);
struct rw_semaphore *glue_mm_lock(struct mm_struct *);

/* Linux's initializer fits an atomic64_t too, and nvidia_drm has no other. */
#undef	ATOMIC_INIT
#define	ATOMIC_INIT(i)	ATOMIC64_INIT(i)

#include "../replaced/kernel-open/common/inc/nv-mm.h"

#endif	/* NVIDIA_DRM_GLUE_H */
