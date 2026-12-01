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

#ifndef _LINUX_PERCPU_H_
#define _LINUX_PERCPU_H_

#include <sys/param.h>
#include <sys/cpu.h>

/*
 * Per-CPU variables: one instance per CPU, an array indexed by the CPU's
 * index.  The this_cpu_* operations act on the current CPU's instance;
 * as in Linux, callers keep the thread on its CPU (preempt_disable, or
 * running at raised IPL) for a read-modify-write sequence to mean
 * anything.  Each operation by itself is not atomic with respect to
 * interrupts on the same CPU.
 */
#define	DEFINE_PER_CPU(type, name)	__typeof__(type) name[MAXCPUS]
#define	DECLARE_PER_CPU(type, name)	extern __typeof__(type) name[MAXCPUS]

#define	__linux_this_cpu(var)		((var)[cpu_index(curcpu())])
#define	per_cpu(var, cpu)		((var)[(cpu)])
#define	per_cpu_ptr(ptr, cpu)		(&(*(ptr))[(cpu)])
#define	this_cpu_ptr(ptr)		(&(*(ptr))[cpu_index(curcpu())])

#define	this_cpu_read(var)		(__linux_this_cpu(var))
#define	this_cpu_write(var, val)	((void)(__linux_this_cpu(var) = (val)))
#define	this_cpu_add(var, n)		((void)(__linux_this_cpu(var) += (n)))
#define	this_cpu_inc(var)		this_cpu_add(var, 1)
#define	this_cpu_dec(var)		this_cpu_add(var, -1)
#define	this_cpu_add_return(var, n)	(__linux_this_cpu(var) += (n))
#define	this_cpu_inc_return(var)	this_cpu_add_return(var, 1)
#define	this_cpu_dec_return(var)	this_cpu_add_return(var, -1)

#endif	/* _LINUX_PERCPU_H_ */
