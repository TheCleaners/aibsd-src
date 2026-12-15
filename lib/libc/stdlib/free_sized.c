/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * C23 7.24.3.4 free_sized and 7.24.3.5 free_aligned_sized.
 *
 * The size (and alignment) only help the allocator: jemalloc frees a
 * block it is told the size of without looking that size up.  That is
 * only right while free() is libc's own.  A program that replaces
 * malloc and free but not these two owns every block, so then they
 * hand the pointer to its free().  The check runs once: the dynamic
 * linker's choice of "free" for the whole program against libc's own.
 *
 * The references to jemalloc are weak, so that in a static link they
 * do not pull in jemalloc, whose malloc and free would collide with a
 * program's own.  If they resolve there, jemalloc was linked for some
 * other reference and its free is the program's free.
 */

#include <sys/cdefs.h>

#include "namespace.h"

#include <dlfcn.h>
#include <stdatomic.h>
#include <stdlib.h>

#ifdef _FREE_SIZED_JEMALLOC
void	__je_free_sized(void *, size_t) __attribute__((__weak__));
void	__je_free_aligned_sized(void *, size_t, size_t)
	    __attribute__((__weak__));

void	*__dlsym(void * __restrict, const char * __restrict);

/* 0: not yet known, 1: free is libc's, 2: free was replaced */
static _Atomic int free_owner;

static int
free_is_libc(void)
{
	int owner;
	void *global, *self;

	owner = atomic_load_explicit(&free_owner, memory_order_relaxed);
	if (__predict_true(owner != 0))
		return owner == 1;

	/*
	 * RTLD_SELF searches libc first, RTLD_DEFAULT the program's
	 * global order.  In a static program both come back NULL: there
	 * the link already chose one free for everything.
	 */
	global = __dlsym(RTLD_DEFAULT, "free");
	self = __dlsym(RTLD_SELF, "free");
	owner = (global == self) ? 1 : 2;
	atomic_store_explicit(&free_owner, owner, memory_order_relaxed);
	return owner == 1;
}
#endif

void
free_sized(void *ptr, size_t size)
{

#ifdef _FREE_SIZED_JEMALLOC
	if (__je_free_sized != NULL && __predict_true(free_is_libc())) {
		__je_free_sized(ptr, size);
		return;
	}
#endif
	(void)size;
	free(ptr);
}

void
free_aligned_sized(void *ptr, size_t alignment, size_t size)
{

#ifdef _FREE_SIZED_JEMALLOC
	if (__je_free_aligned_sized != NULL &&
	    __predict_true(free_is_libc())) {
		__je_free_aligned_sized(ptr, alignment, size);
		return;
	}
#endif
	(void)alignment;
	(void)size;
	free(ptr);
}
