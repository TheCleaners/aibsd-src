/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * C requires the non-generic <stdatomic.h> operations to exist as
 * functions as well as macros (C23 7.17, 7.1.4): a program may take
 * their address or call them with the name in parentheses.  The
 * parenthesised names below keep the compiler's macros from expanding;
 * the bodies use the macros, so each function does what an inline use
 * of the macro does.
 */

#include <sys/cdefs.h>

#include <stdatomic.h>
#include <stdbool.h>

void
(atomic_thread_fence)(memory_order order)
{

	atomic_thread_fence(order);
}

void
(atomic_signal_fence)(memory_order order)
{

	atomic_signal_fence(order);
}

bool
(atomic_flag_test_and_set)(volatile atomic_flag *object)
{

	return atomic_flag_test_and_set(object);
}

bool
(atomic_flag_test_and_set_explicit)(volatile atomic_flag *object,
    memory_order order)
{

	return atomic_flag_test_and_set_explicit(object, order);
}

void
(atomic_flag_clear)(volatile atomic_flag *object)
{

	atomic_flag_clear(object);
}

void
(atomic_flag_clear_explicit)(volatile atomic_flag *object,
    memory_order order)
{

	atomic_flag_clear_explicit(object, order);
}
