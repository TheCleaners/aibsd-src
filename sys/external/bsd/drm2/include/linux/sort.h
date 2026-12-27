/*	$NetBSD: sort.h,v 1.3 2021/12/19 11:20:41 riastradh Exp $	*/

/*-
 * Copyright (c) 2018 The NetBSD Foundation, Inc.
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

#ifndef	_LINUX_SORT_H_
#define	_LINUX_SORT_H_

#include <sys/kmem.h>

#include <lib/libkern/libkern.h>

static inline void
sort(void *array, size_t nelem, size_t elemsize,
    int (*cmp)(const void *, const void *),
    void (*swap)(void *, void *, int))
{
	void *tmp;

	KASSERT(swap == NULL);	/* XXX */
	KASSERT(elemsize != 0);
	KASSERT(nelem <= SIZE_MAX/elemsize);

	tmp = kmem_alloc(elemsize, KM_SLEEP);
	kheapsort(array, nelem, elemsize, cmp, tmp);
	kmem_free(tmp, elemsize);
}

/*
 * sort with an argument handed on to the comparison (and the swap,
 * which must be NULL here: elements are moved as bytes).  Not stable.
 */
static inline void
sort_r(void *array, size_t nelem, size_t elemsize,
    int (*cmp)(const void *, const void *, const void *),
    void (*swap)(void *, void *, int, const void *), const void *priv)
{
	char *const base = array;
	char *tmp;
	size_t i, j, k;

	KASSERT(swap == NULL);
	KASSERT(elemsize != 0);
	if (nelem < 2)
		return;
	tmp = kmem_alloc(elemsize, KM_SLEEP);
#define	__SORT_R_SWAP(a, b)	do					      \
{									      \
	memcpy(tmp, base + (a) * elemsize, elemsize);			      \
	memcpy(base + (a) * elemsize, base + (b) * elemsize, elemsize);	      \
	memcpy(base + (b) * elemsize, tmp, elemsize);			      \
} while (0)
#define	__SORT_R_SIFT(root, end)	do				      \
{									      \
	for (j = (root); (k = 2 * j + 1) < (end); j = k) {		      \
		if (k + 1 < (end) && (*cmp)(base + k * elemsize,	      \
			base + (k + 1) * elemsize, priv) < 0)		      \
			k++;						      \
		if ((*cmp)(base + j * elemsize, base + k * elemsize,	      \
			priv) >= 0)					      \
			break;						      \
		__SORT_R_SWAP(j, k);					      \
	}								      \
} while (0)
	/* Heap sort: make a max-heap, then move its top to the end.  */
	for (i = nelem / 2; i-- > 0;)
		__SORT_R_SIFT(i, nelem);
	for (i = nelem - 1; i > 0; i--) {
		__SORT_R_SWAP(0, i);
		__SORT_R_SIFT(0, i);
	}
#undef	__SORT_R_SIFT
#undef	__SORT_R_SWAP
	kmem_free(tmp, elemsize);
}

#endif	/* _LINUX_SORT_H_ */
