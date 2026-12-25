/*	$NetBSD: tls.c,v 1.16 2024/11/30 01:04:04 christos Exp $	*/

/*-
 * Copyright (c) 2011 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Joerg Sonnenberger.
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

#include <sys/cdefs.h>
__RCSID("$NetBSD: tls.c,v 1.16 2024/11/30 01:04:04 christos Exp $");

#include "namespace.h"

#define	_rtld_tls_allocate	__libc_rtld_tls_allocate
#define	_rtld_tls_free		__libc_rtld_tls_free

#include <sys/tls.h>

#if defined(__HAVE_TLS_VARIANT_I) || defined(__HAVE_TLS_VARIANT_II)

#include <sys/param.h>
#include <sys/mman.h>
#include <link_elf.h>
#include <lwp.h>
#include <stdbool.h>
#include <stdalign.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <machine/lwp_private.h>

__dso_hidden void	__libc_static_tls_setup(void);

static bool is_dynamic;
static const void *tls_initaddr;
static size_t tls_initsize;
static size_t tls_size;
static size_t tls_align = alignof(max_align_t);
static size_t tls_allocation;
static struct tls_tcb *initial_thread_tcb;

/*
 * Where the program's TLS block is, as the linker assumes: this far after
 * the start of the tcb (variant I), or before it (variant II).  The other
 * end of the layout is that the tcb is aligned as the block has to be, or
 * the end of the tcb where that is what the thread pointer refers to
 * (__HAVE___LWP_SETTCB).
 */
#ifdef __HAVE_TLS_VARIANT_I
static size_t tls_offset = sizeof(struct tls_tcb);
#else
static size_t tls_offset;
#endif

#if defined(__HAVE_TLS_VARIANT_I) && defined(__HAVE___LWP_SETTCB)
#define	TLS_ANCHOR	sizeof(struct tls_tcb)
#else
#define	TLS_ANCHOR	0
#endif

#ifndef TLS_DTV_OFFSET
#define	TLS_DTV_OFFSET	0
#endif

void * __libc_tls_get_addr(void *);

__weak_alias(__tls_get_addr, __libc_tls_get_addr)

/*
 * Position-independent code finds its thread-local variables with this
 * function.  Most linkers turn the calls into direct accesses in a static
 * program, but not on every architecture (arm).  A static program is the
 * only module, and its block lies next to the tcb.  In a dynamic program
 * ld.elf_so's own function is used instead.
 */
void *
__libc_tls_get_addr(void *arg)
{
	const size_t *ti = arg;		/* module, offset */
#ifdef __HAVE___LWP_GETTCB_FAST
	struct tls_tcb * const tcb = __lwp_gettcb_fast();
#else
	struct tls_tcb * const tcb = __lwp_getprivate_fast();
#endif

	if (is_dynamic)
		abort();
#ifdef __HAVE_TLS_VARIANT_I
	return (uint8_t *)tcb + tls_offset + ti[1] + TLS_DTV_OFFSET;
#else
	return (uint8_t *)tcb - tls_offset + ti[1] + TLS_DTV_OFFSET;
#endif
}

#ifdef __i386__
/* The GNU variant takes its argument in a register. */
void *__libc_tls_get_addr_reg(void *) __attribute__((__regparm__(1)));

__weak_alias(___tls_get_addr, __libc_tls_get_addr_reg)

void *
__libc_tls_get_addr_reg(void *arg)
{

	return __libc_tls_get_addr(arg);
}
#endif

/*
 * Each allocation has room to align the tcb, and keeps its own address
 * next to the tcb, on the side where the TLS block is not.  It comes from
 * calloc() and not from an allocator that aligns, as a program with a
 * malloc() of its own may have none.
 */
static inline void **
tls_base(struct tls_tcb *tcb)
{

#ifdef __HAVE_TLS_VARIANT_I
	return (void **)(void *)tcb - 1;
#else
	return (void **)(void *)(tcb + 1);
#endif
}

__weak_alias(_rtld_tls_allocate, __libc_rtld_tls_allocate)

struct tls_tcb *
_rtld_tls_allocate(void)
{
	const bool initial = initial_thread_tcb == NULL;
	struct tls_tcb *tcb;
	uint8_t *base, *p;

	if (initial) {
		tls_allocation = tls_offset + sizeof(*tcb) + tls_size +
		    sizeof(void *) + tls_align;
		base = mmap(NULL, tls_allocation, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		if (base == MAP_FAILED)
			base = NULL;
	} else {
		base = calloc(1, tls_allocation);
	}
	if (base == NULL) {
		static const char msg[] =  "TLS allocation failed, terminating\n";
		write(STDERR_FILENO, msg, sizeof(msg));
		_exit(127);
	}
#ifdef __HAVE_TLS_VARIANT_I
	p = (uint8_t *)roundup2((uintptr_t)base + sizeof(void *) + TLS_ANCHOR,
	    tls_align) - TLS_ANCHOR;
	/* LINTED */
	tcb = (struct tls_tcb *)p;
	p += tls_offset;
#else
	p = (uint8_t *)roundup2((uintptr_t)base + tls_offset, tls_align);
	/* LINTED */
	tcb = (struct tls_tcb *)p;
	p -= tls_offset;
	tcb->tcb_self = tcb;
#endif
	*tls_base(tcb) = base;
	memcpy(p, tls_initaddr, tls_initsize);
	if (initial)
		initial_thread_tcb = tcb;

	return tcb;
}

__weak_alias(_rtld_tls_free, __libc_rtld_tls_free)

void
_rtld_tls_free(struct tls_tcb *tcb)
{
	void *base = *tls_base(tcb);

	if (tcb == initial_thread_tcb)
		munmap(base, tls_allocation);
	else
		free(base);
}

static int __section(".text.startup")
/*ARGSUSED*/
__libc_static_tls_setup_cb(struct dl_phdr_info *data, size_t len, void *cookie)
{
	const Elf_Phdr *phdr = data->dlpi_phdr;
	const Elf_Phdr *phlimit = data->dlpi_phdr + data->dlpi_phnum;
	size_t align;

	for (; phdr < phlimit; ++phdr) {
		if (phdr->p_type == PT_INTERP) {
			is_dynamic = true;
			return -1;
		}
		if (phdr->p_type != PT_TLS)
			continue;
		tls_initaddr = (void *)(phdr->p_vaddr + data->dlpi_addr);
		tls_initsize = phdr->p_filesz;
		tls_size = phdr->p_memsz;
		align = MAX(phdr->p_align, 1);
		tls_align = MAX(tls_align, align);

		/*
		 * The address of the block is congruent to p_vaddr modulo
		 * the alignment, and the block is as close to the thread
		 * pointer as that allows.
		 */
#ifdef __HAVE_TLS_VARIANT_I
		tls_offset = sizeof(struct tls_tcb) + ((phdr->p_vaddr +
		    TLS_ANCHOR - sizeof(struct tls_tcb)) & (align - 1));
#else
		tls_offset = tls_size +
		    ((-phdr->p_vaddr - tls_size) & (align - 1));
#endif
	}
	return 0;
}

void
__libc_static_tls_setup(void)
{
	struct tls_tcb *tcb;

	dl_iterate_phdr(__libc_static_tls_setup_cb, NULL);
	if (is_dynamic)
		return;

	tcb = _rtld_tls_allocate();
#ifdef __HAVE___LWP_SETTCB
	__lwp_settcb(tcb);
#else
	_lwp_setprivate(tcb);
#endif
}

#endif /* __HAVE_TLS_VARIANT_I || __HAVE_TLS_VARIANT_II */
