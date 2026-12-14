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
 * JIT registers code it generates one FDE at a time, the convention of
 * this __register_frame.  Not found, it passes a whole .eh_frame
 * section, libgcc's convention, which this __register_frame rejects:
 * exceptions thrown in JIT-compiled code then end the program.
 */

#include <libunwind.h>

#ifdef __cplusplus
extern "C" {
#endif

#define	__UNW_EXPORT	__attribute__((__visibility__("default")))

__UNW_EXPORT void __unw_add_dynamic_fde(unw_word_t);
__UNW_EXPORT void __unw_remove_dynamic_fde(unw_word_t);
__UNW_EXPORT void __unw_add_dynamic_eh_frame_section(unw_word_t);
__UNW_EXPORT void __unw_remove_dynamic_eh_frame_section(unw_word_t);

#undef	__UNW_EXPORT

#ifdef __cplusplus
}
#endif
