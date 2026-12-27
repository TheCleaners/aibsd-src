/*	$NetBSD: slab.h,v 1.13 2021/12/22 18:04:53 thorpej Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _LINUX_SLAB_H_
#define _LINUX_SLAB_H_

#include <sys/param.h>
#include <sys/kmem.h>
#include <sys/lockdebug.h>

#include <machine/limits.h>

#include <uvm/uvm_extern.h>	/* For PAGE_SIZE.  */

#include <linux/gfp.h>
#include <linux/overflow.h>
#include <linux/rcupdate.h>

#define	ARCH_KMALLOC_MINALIGN	4 /* XXX ??? */
/* Alignment that keeps a kmalloc'd object alone in its cache lines.  */
#define	ARCH_DMA_MINALIGN	COHERENCY_UNIT

/*
 * kmalloc memory up to a page is kmem memory behind this header.
 * Above a page it is a page-aligned run without one (linux_slab.c);
 * a header allocation is never page-aligned, so the address tells.
 * That holds because at least one byte follows the header in the
 * same pool item: kmalloc(0) allocates nothing (ZERO_SIZE_PTR).
 */
#define	LINUX_KMALLOC_TOTAL(lm, size)	(sizeof(*(lm)) + (size))
struct linux_malloc {
	size_t	lm_size;
} __aligned(ALIGNBYTES + 1);

void	*linux_kmalloc_large(size_t, int, bool);
void	*linux_kmalloc_run(size_t, bool);
void	linux_kfree_run(const void *);
size_t	linux_kmalloc_run_size(const void *);
void	linux_kmalloc_fini(void);

static inline bool
linux_kmalloc_is_run(const void *p)
{

#ifdef _RUMPKERNEL
	/* No runs there (linux_slab.c), and malloc gives any alignment.  */
	return false;
#else
	/* Not PAGE_MASK: <linux/mm.h> redefines it with the opposite sense.  */
	return ((uintptr_t)p & (PAGE_SIZE - 1)) == 0;
#endif
}

/*
 * kmem(9) knows only "may sleep" or not.  Everything else in gfp is a
 * hint (zeroing is done by the caller): __GFP_NORETRY means one attempt,
 * so no sleeping; __GFP_RETRY_MAYFAIL sleeps, as kmem(9) cannot bound a
 * wait.
 */
static inline int
linux_gfp_to_kmem(gfp_t gfp)
{

	if (ISSET(gfp, __GFP_WAIT) && !ISSET(gfp, __GFP_NORETRY))
		return KM_SLEEP;
	return KM_NOSLEEP;
}

/*
 * kmalloc memory; vmalloc's is separate (<linux/vmalloc.h>).
 *
 * Linux's kmalloc has no more than the largest run of its page allocator
 * and returns NULL above that.
 */
#define	KMALLOC_MAX_SIZE	((size_t)PAGE_SIZE << MAX_PAGE_ORDER)

/*
 * What kmalloc(0) returns: not NULL, for it did not fail, and not to be
 * dereferenced.  kfree, ksize and krealloc take it.  Drivers store it
 * themselves as `nothing, and no error', and compare with it.
 */
#define	ZERO_SIZE_PTR		((void *)16)
#define	ZERO_OR_NULL_PTR(p)	((p) == NULL || (p) == ZERO_SIZE_PTR)

static inline void *
kmalloc(size_t size, gfp_t gfp)
{
	struct linux_malloc *lm;
	int kmflags = linux_gfp_to_kmem(gfp);

	if (size > KMALLOC_MAX_SIZE)
		return NULL;
	if (size == 0) {
		void *none = ZERO_SIZE_PTR;

		/* Not for the compiler: it would warn of each use.  */
		__asm("" : "+r" (none));
		return none;
	}

	if (sizeof(*lm) + size > PAGE_SIZE)
		return linux_kmalloc_large(size, kmflags,
		    (gfp & __GFP_ZERO) != 0);
	if (gfp & __GFP_ZERO)
		lm = kmem_intr_zalloc(LINUX_KMALLOC_TOTAL(lm, size), kmflags);
	else
		lm = kmem_intr_alloc(LINUX_KMALLOC_TOTAL(lm, size), kmflags);
	if (lm == NULL)
		return NULL;

	lm->lm_size = size;
	return lm + 1;
}

static inline void *
kzalloc(size_t size, gfp_t gfp)
{
	return kmalloc(size, gfp | __GFP_ZERO);
}

static inline void *
kmalloc_array(size_t n, size_t size, gfp_t gfp)
{
	if ((size != 0) && (n > (SIZE_MAX / size)))
		return NULL;
	return kmalloc(n * size, gfp);
}

static inline void *
kcalloc(size_t n, size_t size, gfp_t gfp)
{
	return kmalloc_array(n, size, (gfp | __GFP_ZERO));
}

static inline void kfree(const void *);
static inline size_t ksize(const void *);

static inline void *
krealloc(void *ptr, size_t size, gfp_t gfp)
{
	void *p;

	/* Of size 0 this is a kfree, and gives ZERO_SIZE_PTR.  */
	if ((p = kmalloc(size, gfp)) == NULL)
		return NULL;
	if (!ZERO_OR_NULL_PTR(ptr)) {
		memcpy(p, ptr, MIN(size, ksize(ptr)));
		kfree(ptr);
	}
	return p;
}

static inline void
kfree(const void *ptr)
{
	struct linux_malloc *lm;

	if (ZERO_OR_NULL_PTR(ptr))
		return;

	/* Linux doesn't destroy the locks in what it frees. */
	LOCKDEBUG_MEM_RELEASE(ptr, ksize(ptr));

	if (linux_kmalloc_is_run(ptr)) {
		linux_kfree_run(ptr);
		return;
	}
	lm = (struct linux_malloc *)__UNCONST(ptr) - 1;
	kmem_intr_free(lm, LINUX_KMALLOC_TOTAL(lm, lm->lm_size));
}

#define	SLAB_HWCACHE_ALIGN	__BIT(0)
#define	SLAB_RECLAIM_ACCOUNT	__BIT(1)
#define	SLAB_TYPESAFE_BY_RCU	__BIT(2)

struct kmem_cache {
	pool_cache_t	kc_pool_cache;
	size_t		kc_size;
	void		(*kc_ctor)(void *);
	void		(*kc_dtor)(void *);
};

static int
kmem_cache_ctor(void *cookie, void *ptr, int flags __unused)
{
	struct kmem_cache *const kc = cookie;

	if (kc->kc_ctor)
		(*kc->kc_ctor)(ptr);

	return 0;
}

static void
kmem_cache_dtor(void *cookie, void *ptr)
{
	struct kmem_cache *const kc = cookie;

	if (kc->kc_dtor)
		(*kc->kc_dtor)(ptr);
	LOCKDEBUG_MEM_RELEASE(ptr, kc->kc_size);
}

/* With LOCKDEBUG there is always something to do. */
#ifdef LOCKDEBUG
#define	KMEM_CACHE_DTOR(dtor)	(&kmem_cache_dtor)
#else
#define	KMEM_CACHE_DTOR(dtor)	((dtor) != NULL ? &kmem_cache_dtor : NULL)
#endif

/* XXX extension */
static inline struct kmem_cache *
kmem_cache_create_dtor(const char *name, size_t size, size_t align,
    unsigned long flags, void (*ctor)(void *), void (*dtor)(void *))
{
	struct kmem_cache *kc;
	int pcflags = 0;

	if (ISSET(flags, SLAB_HWCACHE_ALIGN))
		align = roundup(MAX(1, align), CACHE_LINE_SIZE);
	if (ISSET(flags, SLAB_TYPESAFE_BY_RCU))
		pcflags |= PR_PSERIALIZE;

	kc = kmem_alloc(sizeof(*kc), KM_SLEEP);
	kc->kc_pool_cache = pool_cache_init(size, align, 0, pcflags, name, NULL,
	    IPL_VM, &kmem_cache_ctor, KMEM_CACHE_DTOR(dtor), kc);
	kc->kc_size = size;
	kc->kc_ctor = ctor;
	kc->kc_dtor = dtor;

	return kc;
}

static inline struct kmem_cache *
kmem_cache_create(const char *name, size_t size, size_t align,
    unsigned long flags, void (*ctor)(void *))
{
	return kmem_cache_create_dtor(name, size, align, flags, ctor, NULL);
}

#define	KMEM_CACHE(T, F)						      \
	kmem_cache_create(#T, sizeof(struct T), __alignof__(struct T),	      \
	    (F), NULL)

static inline void
kmem_cache_destroy(struct kmem_cache *kc)
{

	pool_cache_destroy(kc->kc_pool_cache);
	kmem_free(kc, sizeof(*kc));
}

static inline void *
kmem_cache_alloc(struct kmem_cache *kc, gfp_t gfp)
{
	int flags = 0;
	void *ptr;

	if (gfp & __GFP_WAIT)
		flags |= PR_WAITOK;
	else
		flags |= PR_NOWAIT;

	ptr = pool_cache_get(kc->kc_pool_cache, flags);
	if (ptr == NULL)
		return NULL;

	if (ISSET(gfp, __GFP_ZERO))
		(void)memset(ptr, 0, kc->kc_size);

	return ptr;
}

static inline void *
kmem_cache_zalloc(struct kmem_cache *kc, gfp_t gfp)
{

	return kmem_cache_alloc(kc, (gfp | __GFP_ZERO));
}

static inline void
kmem_cache_free(struct kmem_cache *kc, void *ptr)
{

	/* What a constructor made stays, locks too, while it is cached. */
	if (kc->kc_ctor == NULL)
		LOCKDEBUG_MEM_RELEASE(ptr, kc->kc_size);
	pool_cache_put(kc->kc_pool_cache, ptr);
}

static inline void
kmem_cache_shrink(struct kmem_cache *kc)
{

	pool_cache_reclaim(kc->kc_pool_cache);
}

/*
 * k{m,z}alloc_obj(VAR[, gfp])
 *	Allocate one object of the type of the expression VAR (usually
 *	*ptr), uninitialized/zeroed; GFP defaults to GFP_KERNEL.
 * k{m,z}alloc_objs(VAR, n[, gfp])
 *	Same for an array of N such objects, with overflow checking.
 */
#define	__LINUX_GFP_OR_KERNEL_(dummy, gfp, ...)	(gfp)
#define	__LINUX_GFP_OR_KERNEL(...)					      \
	__LINUX_GFP_OR_KERNEL_(dummy, ##__VA_ARGS__, GFP_KERNEL)

#define	kmalloc_obj(VAR, ...)						      \
	((__typeof__(VAR) *)kmalloc(sizeof(VAR),			      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
#define	kzalloc_obj(VAR, ...)						      \
	((__typeof__(VAR) *)kzalloc(sizeof(VAR),			      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
#define	kmalloc_objs(VAR, N, ...)					      \
	((__typeof__(VAR) *)kmalloc_array((N), sizeof(VAR),		      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
#define	kzalloc_objs(VAR, N, ...)					      \
	((__typeof__(VAR) *)kcalloc((N), sizeof(VAR),			      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
/*
 * k{m,z}alloc_flex(VAR, FAM, n[, gfp])
 *	Allocate one object like VAR whose flexible array member FAM
 *	has N elements, with overflow checking.
 */
#define	kmalloc_flex(VAR, FAM, N, ...)					      \
	((__typeof__(VAR) *)kmalloc(struct_size(&(VAR), FAM, (N)),	      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
#define	kzalloc_flex(VAR, FAM, N, ...)					      \
	((__typeof__(VAR) *)kzalloc(struct_size(&(VAR), FAM, (N)),	      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
#define	kvmalloc_flex(VAR, FAM, N, ...)					      \
	((__typeof__(VAR) *)kvmalloc(struct_size(&(VAR), FAM, (N)),	      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
#define	kvzalloc_flex(VAR, FAM, N, ...)					      \
	((__typeof__(VAR) *)kvzalloc(struct_size(&(VAR), FAM, (N)),	      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))
#define	kvmalloc_objs(VAR, N, ...)					      \
	((__typeof__(VAR) *)kvmalloc_array((N), sizeof(VAR),		      \
	    __LINUX_GFP_OR_KERNEL(__VA_ARGS__)))

static inline void *
krealloc_array(void *ptr, size_t n, size_t size, gfp_t gfp)
{
	if (size != 0 && n > SIZE_MAX/size)
		return NULL;
	return krealloc(ptr, n*size, gfp);
}

/* The size kmalloc was asked for (it records it).  */
static inline size_t
ksize(const void *p)
{
	const struct linux_malloc *lm;

	if (ZERO_OR_NULL_PTR(p))
		return 0;
	if (linux_kmalloc_is_run(p))
		return linux_kmalloc_run_size(p);
	lm = (const struct linux_malloc *)p - 1;
	return lm->lm_size;
}

#define	kmalloc_node_track_caller(size, gfp, node)	kmalloc((size), (gfp))

/* Never pointing into read-only data here: always a copy.  */
#define	kstrdup_const(s, gfp)	kstrdup((s), (gfp))
#define	kfree_const(p)		kfree(p)


#include <linux/cleanup.h>

/* For pointer variables declared __free(kfree): freed on scope exit.  */
DEFINE_FREE(kfree, void *, if (_T != NULL) kfree(_T))

#endif  /* _LINUX_SLAB_H_ */
