/*	$NetBSD: io.h,v 1.10 2022/10/25 23:33:18 riastradh Exp $	*/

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

#ifndef _ASM_IO_H_
#define _ASM_IO_H_

#include <sys/cdefs.h>
#include <sys/systm.h>

#include <linux/string.h>
#include <linux/vmalloc.h>

#define	memcpy_fromio(d,s,n)	memcpy((d),(const void *)(uintptr_t)(s),(n))
#define	memcpy_toio(d,s,n)	memcpy(__UNVOLATILE(d),(s),(n))

#if defined(__NetBSD__) && defined(__aarch64__)
static inline void
memset_io(volatile void *b, int c, size_t len)
{
	volatile uint8_t *ptr = b;

	while (len > 0) {
		*ptr++ = c;
		len--;
	}
}
#else
#define	memset_io(b,c,n)	memset(__UNVOLATILE(b),(c),(n))
#endif

/* XXX wrong place */
#define	__force

#if defined(__i386__) || defined(__x86_64__)
#include <machine/pio.h>

/*
 * I/O port access, in Linux's argument order: outb(value, port), where
 * NetBSD's is outb(port, value).  The wrappers call NetBSD's functions,
 * and only then do the Linux names take over.
 */
static inline void
linux_outb(uint8_t v, unsigned long port)
{
	outb(port, v);
}

static inline void
linux_outw(uint16_t v, unsigned long port)
{
	outw(port, v);
}

static inline void
linux_outl(uint32_t v, unsigned long port)
{
	outl(port, v);
}

static inline uint8_t
linux_inb(unsigned long port)
{
	return inb(port);
}

static inline uint16_t
linux_inw(unsigned long port)
{
	return inw(port);
}

static inline uint32_t
linux_inl(unsigned long port)
{
	return inl(port);
}

#define	outb(v, port)	linux_outb((v), (port))
#define	outw(v, port)	linux_outw((v), (port))
#define	outl(v, port)	linux_outl((v), (port))
#define	inb(port)	linux_inb(port)
#define	inw(port)	linux_inw(port)
#define	inl(port)	linux_inl(port)
#else

/*
 * No I/O port space (Linux's CONFIG_HAS_IOPORT unset): drivers test
 * IS_ENABLED(CONFIG_HAS_IOPORT) and keep their port accesses in
 * branches the compiler drops.  Declared, as Linux's asm-generic/io.h
 * does, so that those branches compile; a call left in fails the build.
 */
#define	_LINUX_NO_IOPORT	__attribute__((__error__("I/O port access " \
				    "without I/O ports (CONFIG_HAS_IOPORT)")))
uint8_t		inb(unsigned long) _LINUX_NO_IOPORT;
uint16_t	inw(unsigned long) _LINUX_NO_IOPORT;
uint32_t	inl(unsigned long) _LINUX_NO_IOPORT;
void		outb(uint8_t, unsigned long) _LINUX_NO_IOPORT;
void		outw(uint16_t, unsigned long) _LINUX_NO_IOPORT;
void		outl(uint32_t, unsigned long) _LINUX_NO_IOPORT;
#endif

#endif  /* _ASM_IO_H_ */
