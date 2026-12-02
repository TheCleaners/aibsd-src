/*	$NetBSD: overflow.h,v 1.2 2021/12/19 12:20:53 riastradh Exp $	*/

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

#ifndef _LINUX_OVERFLOW_H_
#define _LINUX_OVERFLOW_H_

#include <sys/types.h>

#include <lib/libkern/libkern.h>	/* offsetof */

#define	check_mul_overflow(a, b, res)	__builtin_mul_overflow(a, b, res)
#define	check_add_overflow(a, b, res)	__builtin_add_overflow(a, b, res)
#define	check_sub_overflow(a, b, res)	__builtin_sub_overflow(a, b, res)

/* return x*y saturated at SIZE_MAX */
static inline size_t
array_size(size_t x, size_t y)
{
	size_t xy;

	if (check_mul_overflow(x, y, &xy))
		return SIZE_MAX;
	return xy;
}

/* return x*y*z saturated at SIZE_MAX */
static inline size_t
array3_size(size_t x, size_t y, size_t z)
{
	size_t xy, xyz;

	if (check_mul_overflow(x, y, &xy))
		return SIZE_MAX;
	if (check_mul_overflow(xy, z, &xyz))
		return SIZE_MAX;
	return xyz;
}

/* return basesize + elemsize*nelem saturated at SIZE_MAX */
static inline size_t
__linux_struct_size(size_t basesize, size_t elemsize, size_t nelem)
{
	size_t arraysize, totalsize;

	KASSERT(elemsize);
	if ((arraysize = array_size(elemsize, nelem)) == SIZE_MAX)
		return SIZE_MAX;
	if (check_add_overflow(basesize, arraysize, &totalsize))
		return SIZE_MAX;
	return totalsize;
}

/*
 * struct_size(p, member, n): the size of *p with n elements in its
 * flexible array member, saturated at SIZE_MAX.  An integer constant
 * expression when n is constant (DEFINE_FLEX sizes arrays with it).
 */
#define	struct_size(p, member, n)					      \
	__builtin_choose_expr(__builtin_constant_p(n),			      \
	    sizeof(*(p)) + (size_t)(n) * sizeof((p)->member[0]),	      \
	    __linux_struct_size(sizeof(*(p)), sizeof((p)->member[0]), (n)))
#define	struct_size_t(type, member, n)					      \
	struct_size((type *)NULL, member, n)
#define	flex_array_size(p, member, n)					      \
	__builtin_choose_expr(__builtin_constant_p(n),			      \
	    (size_t)(n) * sizeof((p)->member[0]),			      \
	    array_size((n), sizeof((p)->member[0])))

/*
 * DEFINE_FLEX(type, name, member, counter, count): an on-stack object
 * of type with room for count elements in its flexible array member,
 * named by the pointer name; DEFINE_FLEX also sets the counter member.
 */
#define	_DEFINE_FLEX(type, name, member, count, initializer...)	      \
	_Static_assert(__builtin_constant_p(count),			      \
	    "on-stack flexible arrays need a constant count");		      \
	union {								      \
		uint8_t	bytes[struct_size_t(type, member, count)];	      \
		type	obj;						      \
	} name##_u initializer;						      \
	type *name = (type *)&name##_u
#define	DEFINE_RAW_FLEX(type, name, member, count)			      \
	_DEFINE_FLEX(type, name, member, count, = {})
#define	DEFINE_FLEX(type, name, member, counter, count)		      \
	_DEFINE_FLEX(type, name, member, count,			      \
	    = { .obj.counter = (count) })

/*
 * Whether [start, start + size) does not fit in [0, max): start is at
 * or past max, or size more than what remains.  Without wrapping.
 */
#define	range_overflows(start, size, max) ({				      \
	__typeof__(start) __ro_start = (start);				      \
	__typeof__(size) __ro_size = (size);				      \
	__typeof__(max) __ro_max = (max);				      \
	(void)(&__ro_start == &__ro_size);				      \
	(void)(&__ro_start == &__ro_max);				      \
	__ro_start >= __ro_max || __ro_size > __ro_max - __ro_start;	      \
})
#define	range_overflows_t(type, start, size, max)			      \
	range_overflows((type)(start), (type)(size), (type)(max))
#define	range_end_overflows(start, size, max) ({			      \
	__typeof__(start) __reo_start = (start);			      \
	__typeof__(size) __reo_size = (size);				      \
	__typeof__(max) __reo_max = (max);				      \
	(void)(&__reo_start == &__reo_size);				      \
	(void)(&__reo_start == &__reo_max);				      \
	__reo_start > __reo_max || __reo_size > __reo_max - __reo_start;	      \
})
#define	range_end_overflows_t(type, start, size, max)			      \
	range_end_overflows((type)(start), (type)(size), (type)(max))

/* a * b, saturating at SIZE_MAX.  */
static inline size_t
size_mul(size_t a, size_t b)
{
	size_t p;

	if (__builtin_mul_overflow(a, b, &p))
		return SIZE_MAX;
	return p;
}

/* Arithmetic meant to wrap around.  */
#define	wrapping_add(T, a, b)	((T)((T)(a) + (T)(b)))
#define	wrapping_sub(T, a, b)	((T)((T)(a) - (T)(b)))

#endif  /* _LINUX_OVERFLOW_H_ */
