/*	$NetBSD: io.h,v 1.8 2021/12/19 12:30:05 riastradh Exp $	*/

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

#ifndef _LINUX_IO_H_
#define _LINUX_IO_H_

#include <sys/atomic.h>
#include <sys/endian.h>

#include <linux/compiler.h>
#include <linux/types.h>
#include <linux/err.h>

#include <asm/io.h>

/*
 * Register access through a mapped (ioremap/pci_iomap) pointer.
 * Little-endian, as PCI registers are.
 */
#define	__linux_mmio(T, addr)	(*(volatile T *)(uintptr_t)(addr))

static inline uint8_t
readb(const volatile void __iomem *addr)
{
	uint8_t v = __linux_mmio(uint8_t, addr);
	membar_acquire();
	return v;
}

static inline uint16_t
readw(const volatile void __iomem *addr)
{
	uint16_t v = le16toh(__linux_mmio(uint16_t, addr));
	membar_acquire();
	return v;
}

static inline uint32_t
readl(const volatile void __iomem *addr)
{
	uint32_t v = le32toh(__linux_mmio(uint32_t, addr));
	membar_acquire();
	return v;
}

static inline void
writeb(uint8_t v, volatile void __iomem *addr)
{
	membar_release();
	__linux_mmio(uint8_t, addr) = v;
}

static inline void
writew(uint16_t v, volatile void __iomem *addr)
{
	membar_release();
	__linux_mmio(uint16_t, addr) = htole16(v);
}

static inline void
writel(uint32_t v, volatile void __iomem *addr)
{
	membar_release();
	__linux_mmio(uint32_t, addr) = htole32(v);
}

#ifdef _LP64
static inline void
writeq(uint64_t v, volatile void __iomem *addr)
{
	membar_release();
	__linux_mmio(uint64_t, addr) = htole64(v);
}

static inline uint64_t
readq(const volatile void __iomem *addr)
{
	uint64_t v;

	v = le64toh(__linux_mmio(const uint64_t, addr));
	membar_acquire();
	return v;
}
#endif

/*
 * ioread and iowrite: Linux's accessors for a mapping that may be memory
 * or I/O ports (pci_iomap of an I/O BAR, which x86 reaches only with
 * in/out instructions).  An I/O-port mapping is a cookie between
 * LINUX_PIO_BASE and LINUX_PIO_LIMIT, where no kernel virtual address
 * is -- Linux's lib/iomap.c does the same -- and linux_pci.c turns it
 * back into a bus_space handle and offset.  Anything else is memory.
 */
#define	LINUX_PIO_BASE		0x10000UL
#define	LINUX_PIO_SPAN		0x10000UL	/* one I/O BAR: <= 64 KiB */
#define	LINUX_PIO_NSLOTS	15
#define	LINUX_PIO_LIMIT		(LINUX_PIO_BASE + \
				    LINUX_PIO_NSLOTS * LINUX_PIO_SPAN)

uint32_t	linux_pio_read(const volatile void __iomem *, int);
void		linux_pio_write(volatile void __iomem *, uint32_t, int);

static inline bool
__linux_is_pio(const volatile void __iomem *addr)
{
	return (uintptr_t)addr >= LINUX_PIO_BASE &&
	    (uintptr_t)addr < LINUX_PIO_LIMIT;
}

static inline unsigned int
ioread8(const volatile void __iomem *addr)
{
	return __linux_is_pio(addr) ? linux_pio_read(addr, 1) : readb(addr);
}

static inline unsigned int
ioread16(const volatile void __iomem *addr)
{
	return __linux_is_pio(addr) ? linux_pio_read(addr, 2) : readw(addr);
}

static inline unsigned int
ioread32(const volatile void __iomem *addr)
{
	return __linux_is_pio(addr) ? linux_pio_read(addr, 4) : readl(addr);
}

static inline void
iowrite8(uint8_t v, volatile void __iomem *addr)
{
	if (__linux_is_pio(addr))
		linux_pio_write(addr, v, 1);
	else
		writeb(v, addr);
}

static inline void
iowrite16(uint16_t v, volatile void __iomem *addr)
{
	if (__linux_is_pio(addr))
		linux_pio_write(addr, v, 2);
	else
		writew(v, addr);
}

static inline void
iowrite32(uint32_t v, volatile void __iomem *addr)
{
	if (__linux_is_pio(addr))
		linux_pio_write(addr, v, 4);
	else
		writel(v, addr);
}

#define	arch_phys_wc_add		linux_arch_phys_wc_add
#define	arch_phys_wc_del		linux_arch_phys_wc_del
#define	arch_phys_wc_index		linux_arch_phys_wc_index
#define	arch_io_reserve_memtype_wc	linux_arch_io_reserve_memtype_wc
#define	arch_io_free_memtype_wc		linux_arch_io_free_memtype_wc

int	linux_writecomb_init(void);
void	linux_writecomb_fini(void);

int	arch_phys_wc_add(unsigned long, unsigned long);
void	arch_phys_wc_del(int);
int	arch_phys_wc_index(int);

int	arch_io_reserve_memtype_wc(resource_size_t, resource_size_t);
void	arch_io_free_memtype_wc(resource_size_t, resource_size_t);

/*
 * Mapping physical memory into kernel virtual space (linux_page.c).
 *
 * ioremap* map device memory (MMIO, BARs) uncached (ioremap,
 * ioremap_uc), write-combining (ioremap_wc) or cached (ioremap_cache);
 * RAM is refused, as on Linux -- RAM is reached through the direct
 * map, where its cache mode lives.  memremap maps memory that is not
 * MMIO (firmware tables, reserved RAM): MEMREMAP_WB uses the direct
 * map for RAM, other memory gets a cached mapping; MEMREMAP_WC and
 * MEMREMAP_WT map write-combining (no write-through mode is used).
 */
#define	MEMREMAP_WB	__BIT(0)
#define	MEMREMAP_WT	__BIT(1)
#define	MEMREMAP_WC	__BIT(2)
#define	MEMREMAP_ENC	__BIT(3)
#define	MEMREMAP_DEC	__BIT(4)

#define	ioremap			linux_ioremap
#define	ioremap_uc		linux_ioremap_uc
#define	ioremap_wc		linux_ioremap_wc
#define	ioremap_cache		linux_ioremap_cache
#define	iounmap			linux_iounmap
#define	memremap		linux_memremap
#define	memunmap		linux_memunmap
#define	devm_ioremap		linux_devm_ioremap
#define	devm_ioremap_uc		linux_devm_ioremap_uc
#define	devm_ioremap_wc		linux_devm_ioremap_wc
#define	devm_memremap		linux_devm_memremap

struct device;

void __iomem *	ioremap(resource_size_t, size_t);
void __iomem *	ioremap_uc(resource_size_t, size_t);
void __iomem *	ioremap_wc(resource_size_t, size_t);
void __iomem *	ioremap_cache(resource_size_t, size_t);
void		iounmap(volatile void __iomem *);
void *		memremap(resource_size_t, size_t, unsigned long);
void		memunmap(void *);
void __iomem *	devm_ioremap(struct device *, resource_size_t, size_t);
void __iomem *	devm_ioremap_uc(struct device *, resource_size_t, size_t);
void __iomem *	devm_ioremap_wc(struct device *, resource_size_t, size_t);

/* arch_phys_wc_add, arch_io_reserve_memtype_wc undone at detach.  */
#define	devm_arch_phys_wc_add		linux_devm_arch_phys_wc_add
#define	devm_arch_io_reserve_memtype_wc	linux_devm_arch_io_reserve_memtype_wc
int	devm_arch_phys_wc_add(struct device *, unsigned long, unsigned long);
int	devm_arch_io_reserve_memtype_wc(struct device *, resource_size_t,
	    resource_size_t);
void *		devm_memremap(struct device *, resource_size_t, size_t,
		    unsigned long);

/* An error in a __iomem pointer, as ERR_PTR.  */
#define	IOMEM_ERR_PTR(err)	((void __iomem *)ERR_PTR(err))

#endif  /* _LINUX_IO_H_ */
