/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Included before libunwind.cpp: the dynamic unwind-table registration
 * functions are exported, as upstream's shared libunwind exports them.
 * libc builds the unwinder with hidden visibility and exports only what
 * upstream marks for export, which these are not.  LLVM's configure
 * looks for __unw_add_dynamic_fde (HAVE_UNW_ADD_DYNAMIC_FDE); found, its
 * JIT registers code it generates one FDE at a time.
 *
 * __register_frame passes its argument to __unw_add_dynamic_fde, which
 * upstream takes as one FDE, the convention of macOS and of LLVM's JIT.
 * libgcc's __register_frame takes a whole .eh_frame section instead,
 * and JITs written against it pass one.  libc's __unw_add_dynamic_fde
 * (unwind_register.c) takes either; upstream's, renamed here, is the
 * hidden function it calls for one FDE.
 */

#include <libunwind.h>

#ifdef __cplusplus
extern "C" {
#endif

#define	__UNW_EXPORT	__attribute__((__visibility__("default")))

#define	__unw_add_dynamic_fde	__libc_unw_add_one_fde
void __unw_add_dynamic_fde(unw_word_t);
__UNW_EXPORT void __unw_remove_dynamic_fde(unw_word_t);
__UNW_EXPORT void __unw_add_dynamic_eh_frame_section(unw_word_t);
__UNW_EXPORT void __unw_remove_dynamic_eh_frame_section(unw_word_t);

#undef	__UNW_EXPORT

#ifdef __cplusplus
}
#endif
