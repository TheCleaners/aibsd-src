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

#ifndef	_LINUX_CONTAINER_OF_H_
#define	_LINUX_CONTAINER_OF_H_

#include <sys/container_of.h>

/*
 * Linux's container_of accepts a void * as well as a pointer to the
 * member's type (NetBSD's rejects void *).
 */
#undef	container_of
#define	container_of(PTR, TYPE, FIELD)	({				      \
	void *__co_ptr = (void *)(PTR);					      \
	_Static_assert(__builtin_types_compatible_p(__typeof__(*(PTR)),	      \
		__typeof__(((TYPE *)0)->FIELD)) ||			      \
	    __builtin_types_compatible_p(__typeof__(*(PTR)), void),	      \
	    "pointer type mismatch in container_of()");		      \
	((TYPE *)((char *)__co_ptr - offsetof(TYPE, FIELD)));		      \
})

/* Like container_of, but keeps the const qualifier of PTR.  */
#define	container_of_const(PTR, TYPE, FIELD)				      \
	_Generic((PTR),							      \
	    const __typeof__(*(PTR)) *:					      \
		((const TYPE *)container_of(PTR, TYPE, FIELD)),		      \
	    default: container_of(PTR, TYPE, FIELD))

/* The type of a structure member.  */
#define	typeof_member(T, m)	typeof(((T *)0)->m)

#endif	/* _LINUX_CONTAINER_OF_H_ */
