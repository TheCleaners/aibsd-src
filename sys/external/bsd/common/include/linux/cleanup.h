/*	$NetBSD$	*/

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

#ifndef	_LINUX_CLEANUP_H_
#define	_LINUX_CLEANUP_H_

/*
 * Scope-based resource management, on top of the compiler's
 * __attribute__((cleanup)).
 *
 *	DEFINE_FREE(name, type, expr)	declare a destructor usable as
 *					__free(name); expr refers to the
 *					variable's value as _T
 *	T *p __free(name) = ...;	run the destructor when p goes
 *					out of scope
 *	no_free_ptr(p), return_ptr(p)	take ownership: clear p first
 *	DEFINE_CLASS(name, type, exit, init, args...)
 *	CLASS(name, var)(args)		constructor/destructor pair
 *	DEFINE_GUARD(name, type, lock, unlock)
 *	guard(name)(arg)		hold a lock until end of scope
 *	scoped_guard(name, arg) { }	hold a lock for one block; break
 *					leaves the block and unlocks
 */

#include <sys/cdefs.h>

#define	__LINUX_PASTE_(a, b)	a##b
#define	__LINUX_PASTE(a, b)	__LINUX_PASTE_(a, b)

#ifndef	__UNIQUE_ID
#define	__UNIQUE_ID(prefix)	__LINUX_PASTE(__LINUX_PASTE(__uniq_, prefix), __COUNTER__)
#endif

#define	__cleanup(fn)		__attribute__((__cleanup__(fn)))

#define	DEFINE_FREE(name, type, expr)					      \
	static inline void						      \
	__free_##name(void *__p)					      \
	{								      \
		type _T = *(type *)__p;					      \
		expr;							      \
	}

#define	__free(name)		__cleanup(__free_##name)

#define	no_free_ptr(p)		({ __typeof__(p) __nfp = (p); (p) = NULL; __nfp; })
#define	return_ptr(p)		return no_free_ptr(p)
#define	retain_and_null_ptr(p)	((void)no_free_ptr(p))

#define	DEFINE_CLASS(name, type, exit, init, ...)			      \
	typedef type class_##name##_t;					      \
	static inline void						      \
	class_##name##_destructor(type *__p)				      \
	{								      \
		type _T = *__p;						      \
		exit;							      \
	}								      \
	static inline type						      \
	class_##name##_constructor(__VA_ARGS__)				      \
	{								      \
		type __t = init;					      \
		return __t;						      \
	}

#define	CLASS(name, var)						      \
	class_##name##_t var __cleanup(class_##name##_destructor) =	      \
	    class_##name##_constructor

#define	DEFINE_GUARD(name, type, lock, unlock)				      \
	DEFINE_CLASS(name, type, if (_T) { unlock; }, ({ lock; _T; }), type _T)

#define	guard(name)		CLASS(name, __UNIQUE_ID(guard))

#define	__scoped_guard(name, var, ...)					      \
	for (CLASS(name, var)(__VA_ARGS__), *__LINUX_PASTE(var, _done) = NULL; \
	     __LINUX_PASTE(var, _done) == NULL;				      \
	     __LINUX_PASTE(var, _done) = (void *)1)
#define	scoped_guard(name, ...)						      \
	__scoped_guard(name, __UNIQUE_ID(scope), __VA_ARGS__)

#endif	/* _LINUX_CLEANUP_H_ */
