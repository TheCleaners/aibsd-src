/*	$NetBSD: cpufunc.c,v 1.3 2026/03/28 07:17:21 skrll Exp $	*/

/*-
 * Copyright (c) 2026 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Nick Hudson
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


/*-
 * Copyright (c) 2026 Rui-Xiang Guo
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLinIED WARRANTIES, INCLUDING, BUT NOT LIMITED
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

#include "opt_riscv_debug.h"

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: cpufunc.c,v 1.3 2026/03/28 07:17:21 skrll Exp $");

#include <sys/param.h>
#include <sys/types.h>

#include <uvm/uvm_extern.h>

#include <riscv/cpufunc.h>
#include <riscv/sbi.h>

#include <dev/fdt/fdtvar.h>

#ifdef VERBOSE_INIT_RISCV
#define	VPRINTF(...)	printf(__VA_ARGS__)
#else
#define	VPRINTF(...)	__nothing
#endif

static void
cache_nullop(vaddr_t va, vsize_t sz)
{
}

static void
scache_nullop(vaddr_t va, paddr_t pa, psize_t sz)
{
}

void (*cpu_dcache_wbinv_range)(vaddr_t, vsize_t) = cache_nullop;
void (*cpu_dcache_inv_range)(vaddr_t, vsize_t) = cache_nullop;
void (*cpu_dcache_wb_range)(vaddr_t, vsize_t) = cache_nullop;

void (*cpu_sdcache_wbinv_range)(vaddr_t, paddr_t, psize_t) = scache_nullop;
void (*cpu_sdcache_inv_range)(vaddr_t, paddr_t, psize_t) = scache_nullop;
void (*cpu_sdcache_wb_range)(vaddr_t, paddr_t, psize_t) = scache_nullop;

/* What set_cpufuncs chose, for the boot messages.  */
const char *riscv_memtypes = "none";
const char *riscv_cacheops = "none";
bool riscv_cacheops_p;		/* cpu_dcache_*_range do something */

u_int   riscv_dcache_align = CACHE_LINE_SIZE;
u_int   riscv_dcache_align_mask = CACHE_LINE_SIZE - 1;

static void
thead_dcache_wbinv_range(vaddr_t va, vsize_t sz)
{
	const u_int line_size = riscv_dcache_align;

	KASSERT(powerof2(line_size));
	KASSERT(sz != 0);

	const vaddr_t sva = rounddown2(va, line_size);
	const vaddr_t eva = roundup2(va + sz, line_size);

	for (vaddr_t addr = sva; addr < eva; addr += line_size) {
		asm volatile(
		    "mv a0, %0\n"
		    ".long 0x0275000b\n"	/* dcache.civa a0 */
		    :
		    : "r"(addr)
		    : "a0","memory");
	}

	asm volatile(".long 0x0190000b" ::: "memory");  /* sync.s */
}

static void
thead_dcache_inv_range(vaddr_t va, vsize_t sz)
{
	const u_int line_size =  riscv_dcache_align;

	KASSERT(powerof2(line_size));
	KASSERT(sz != 0);

	const vaddr_t sva = rounddown2(va, line_size);
	const vaddr_t eva = roundup2(va + sz, line_size);

	for (vaddr_t addr = sva; addr < eva; addr += line_size) {
		asm volatile(
		    "mv a0, %0\n"
		    ".long 0x0265000b\n"	/* dcache.iva a0 */
		    :
		    : "r"(addr)
		    : "a0", "memory");
	}

	asm volatile(".long 0x0190000b" ::: "memory");  /* sync.s */
}

static void
thead_dcache_wb_range(vaddr_t va, vsize_t sz)
{
	const u_int line_size = riscv_dcache_align;

	KASSERT(powerof2(line_size));
	KASSERT(sz != 0);

	const vaddr_t sva = rounddown2(va, line_size);
	const vaddr_t eva = roundup2(va + sz, line_size);

	for (vaddr_t addr = sva; addr < eva; addr += line_size) {
		asm volatile(
		    "mv a0, %0\n"
		    ".long 0x0245000b\n"	/* dcache.cva a0 */
		    :
		    : "r"(addr)
		    : "a0", "memory");
	}

	asm volatile(".long 0x0190000b" ::: "memory");  /* sync.s */
}

/*
 * Zicbom: cache-block management by virtual address, a block at a time.
 * The block size comes from the devicetree.  Fixed register a0, as the
 * assembler may not know the extension.
 */
#define	CBO_INVAL_A0	".long 0x0005200f\n"	/* cbo.inval (a0) */
#define	CBO_CLEAN_A0	".long 0x0015200f\n"	/* cbo.clean (a0) */
#define	CBO_FLUSH_A0	".long 0x0025200f\n"	/* cbo.flush (a0) */

#define	ZICBOM_RANGE(name, insn)					\
static void								\
name(vaddr_t va, vsize_t sz)						\
{									\
	const u_int block = riscv_dcache_align;				\
									\
	KASSERT(powerof2(block));					\
	KASSERT(sz != 0);						\
									\
	const vaddr_t sva = rounddown2(va, block);			\
	const vaddr_t eva = roundup2(va + sz, block);			\
									\
	for (vaddr_t addr = sva; addr < eva; addr += block) {		\
		asm volatile(						\
		    "mv a0, %0\n"					\
		    insn						\
		    :							\
		    : "r"(addr)						\
		    : "a0", "memory");					\
	}								\
	/* Done before any later access, uncached ones included.  */	\
	asm volatile("fence iorw, iorw" ::: "memory");			\
}

ZICBOM_RANGE(zicbom_dcache_wbinv_range, CBO_FLUSH_A0)
ZICBOM_RANGE(zicbom_dcache_inv_range, CBO_INVAL_A0)
ZICBOM_RANGE(zicbom_dcache_wb_range, CBO_CLEAN_A0)

/*
 * Whether the ISA string or extension list of a hart's devicetree node
 * names the extension.  "riscv,isa-extensions" is the current binding,
 * "riscv,isa" ("rv64imafdc_zicsr_zicbom_svpbmt") the older one.
 */
static bool
riscv_fdt_hart_has_ext(int phandle, const char *ext)
{
	const size_t extlen = strlen(ext);
	const char *p;
	int len;

	p = fdtbus_get_prop(phandle, "riscv,isa-extensions", &len);
	if (p != NULL) {
		for (const char *end = p + len; p < end;
		     p += strnlen(p, end - p) + 1) {
			if (strncmp(p, ext, end - p) == 0)
				return true;
		}
		return false;
	}

	const char *isa = fdtbus_get_string(phandle, "riscv,isa");
	if (isa == NULL || strncmp(isa, "rv", 2) != 0)
		return false;
	/* Base and single-letter extensions up to the first '_'.  */
	p = strchr(isa, '_');
	while (p != NULL) {
		p++;
		const char *const next = strchr(p, '_');
		const size_t n = next != NULL ? (size_t)(next - p) : strlen(p);
		if (n == extlen && strncmp(p, ext, n) == 0)
			return true;
		p = next;
	}
	return false;
}

/*
 * Whether every enabled hart has the extension.  A kernel that used it
 * on some harts only would break when a thread migrates.
 */
static bool
riscv_fdt_harts_have_ext(const char *ext)
{
	const int cpus = OF_finddevice("/cpus");
	bool found = false;

	if (cpus == -1)
		return false;
	for (int child = OF_child(cpus); child; child = OF_peer(child)) {
		const char *type = fdtbus_get_string(child, "device_type");
		if (type == NULL || strcmp(type, "cpu") != 0)
			continue;
		if (!fdtbus_status_okay(child))
			continue;
		if (!riscv_fdt_hart_has_ext(child, ext))
			return false;
		found = true;
	}
	return found;
}

/*
 * The smallest "riscv,cbom-block-size" of the enabled harts; a stride
 * no larger than any hart's block reaches every block.  0 if a hart has
 * none.
 */
static u_int
riscv_fdt_cbom_block_size(void)
{
	const int cpus = OF_finddevice("/cpus");
	u_int size = 0;

	if (cpus == -1)
		return 0;
	for (int child = OF_child(cpus); child; child = OF_peer(child)) {
		const char *type = fdtbus_get_string(child, "device_type");
		uint32_t bs;

		if (type == NULL || strcmp(type, "cpu") != 0)
			continue;
		if (!fdtbus_status_okay(child))
			continue;
		if (of_getprop_uint32(child, "riscv,cbom-block-size", &bs) != 0
		    || bs == 0 || !powerof2(bs))
			return 0;
		if (size == 0 || bs < size)
			size = bs;
	}
	return size;
}

/*
 * This is only called on the BP.
 */
int
set_cpufuncs(void)
{
	const register_t mvendorid = sbi_get_mvendorid().value;

	switch (mvendorid) {
	case CPU_VENDOR_THEAD:
#ifdef _LP64
		/*
		 * Critical to do this before mucking around with any more
		 * mappings.
		 */
		if (csr_thead_sxstatus_read() & TX_SXSTATUS_MAEE) {
			VPRINTF("T-Head XMAE detected.\n");
			pmap_pte_xmae();
			riscv_memtypes = "XTheadMae";
		}
		/*
		 * No fixups of the initial MMU tables.  We have to assume
		 * that those were set up correctly in locore.S.  The variables
		 * set above are for new mappings created now that the kernel
		 * is up and running.
		 */
#endif

		cpu_dcache_wbinv_range = thead_dcache_wbinv_range;
		cpu_dcache_inv_range = thead_dcache_inv_range;
		cpu_dcache_wb_range = thead_dcache_wb_range;
		riscv_cacheops = "T-Head";
		riscv_cacheops_p = true;

		break;
	default:
		break;
	}

	/*
	 * Zicbom: standard cache-block management, for DMA to devices that
	 * do not snoop the caches and for pages mapped uncached.
	 */
	if (riscv_fdt_harts_have_ext("zicbom")) {
		const u_int block = riscv_fdt_cbom_block_size();

		if (block != 0) {
			VPRINTF("Zicbom detected, %u-byte blocks.\n", block);
			riscv_dcache_align = block;
			riscv_dcache_align_mask = block - 1;
			cpu_dcache_wbinv_range = zicbom_dcache_wbinv_range;
			cpu_dcache_inv_range = zicbom_dcache_inv_range;
			cpu_dcache_wb_range = zicbom_dcache_wb_range;
			riscv_cacheops = "Zicbom";
			riscv_cacheops_p = true;
		}
	}

#ifdef _LP64
	/*
	 * Svpbmt: memory types in the page tables (non-cacheable and I/O
	 * mappings).  The SBI firmware enables it for S-mode when the hart
	 * has it.  XTheadMae, set up above, takes the same bits.  Decided
	 * after the cache operations, which uncached RAM needs.
	 */
	if (!(mvendorid == CPU_VENDOR_THEAD &&
	      (csr_thead_sxstatus_read() & TX_SXSTATUS_MAEE)) &&
	    riscv_fdt_harts_have_ext("svpbmt")) {
		VPRINTF("Svpbmt detected.\n");
		pmap_pte_svpbmt(riscv_cacheops_p);
		riscv_memtypes = riscv_cacheops_p ? "Svpbmt" :
		    "Svpbmt (RAM stays cacheable: no cache ops)";
	}
#endif

	return 0;
}

/*
 * fence.i orders the fetches of the hart that runs it only.  The firmware
 * runs it on the others, on all that there are if the base is -1.  It does
 * so also if they have interrupts disabled.
 */
void
riscv_icache_sync_all(void)
{

	asm volatile("fence rw,rw; fence.i" ::: "memory");
#ifdef MULTIPROCESSOR
	if (ncpu > 1) {
		const struct sbiret sbiret = sbi_remote_fence_i(0, -1UL);

		KASSERTMSG(sbiret.error == SBI_SUCCESS, "error %ld",
		    sbiret.error);
	}
#endif
}
