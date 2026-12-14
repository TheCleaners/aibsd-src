/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Unwind tables registered at run time, by either convention of
 * __register_frame: one FDE (macOS, LLVM's JIT), or a whole .eh_frame
 * section, ending in a zero length word (libgcc, and the JITs written
 * against it).  __register_frame and __deregister_frame pass their
 * argument here (and to __unw_remove_dynamic_fde) unchanged.
 *
 * An .eh_frame section starts with a CIE, whose CIE id is 0, or is
 * empty; an FDE's CIE pointer is never 0.  The first record says which
 * was passed.  A section is registered under its start address, as an
 * FDE is under its own, so __unw_remove_dynamic_fde removes either.
 */

#include <libunwind.h>
#include <stdint.h>
#include <string.h>

void	__libc_unw_add_one_fde(unw_word_t);	/* upstream's */
void	__unw_add_dynamic_eh_frame_section(unw_word_t);
void	__unw_add_dynamic_fde(unw_word_t)
	    __attribute__((__visibility__("default")));

static int
is_eh_frame_section(const unsigned char *p)
{
	uint32_t len, id32;
	uint64_t id64;

	memcpy(&len, p, sizeof(len));
	if (len == 0)
		return 1;			/* empty section */
	if (len == 0xffffffff) {		/* 64-bit DWARF */
		memcpy(&id64, p + 12, sizeof(id64));
		return id64 == 0;
	}
	memcpy(&id32, p + 4, sizeof(id32));
	return id32 == 0;
}

void
__unw_add_dynamic_fde(unw_word_t addr)
{

	if (is_eh_frame_section((const unsigned char *)addr))
		__unw_add_dynamic_eh_frame_section(addr);
	else
		__libc_unw_add_one_fde(addr);
}
