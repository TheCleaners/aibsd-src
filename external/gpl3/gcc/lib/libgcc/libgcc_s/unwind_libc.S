/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The unwinder's functions under the versions that GCC's own libgcc_s
 * gives them, where libc carries the unwinder (HAVE_LIBGCC_EH=no).
 *
 * A library built against a libgcc_s with the unwinder refers to
 * _Unwind_Resume@GCC_3.0 and so on.  ld.elf_so would find libc's
 * functions for it, but ld(1) wants the very version when it links a
 * program with such a library.
 *
 * Each function here only jumps to libc's of the same name: it has no
 * frame and changes no register that a caller may rely on, as the
 * unwinder starts from the registers and the return address it is
 * called with.  The versions are not default ones ("@", not "@@"), so
 * new programs keep using libc's functions directly.
 *
 * The reference to libc's function has no version.  For such a
 * reference ld.elf_so takes a hidden symbol too if it has the first
 * version of its library, which would be the function here itself.
 * The version map therefore starts with a version without symbols; see
 * the Makefile.
 */

#if defined(__x86_64__)
#define	JUMP(name)							\
	jmp	*name@GOTPCREL(%rip)
#elif defined(__i386__)
#define	JUMP(name)							\
	call	1f;							\
	.cfi_adjust_cfa_offset 4;					\
1:	popl	%ecx;							\
	.cfi_adjust_cfa_offset -4;					\
	addl	$_GLOBAL_OFFSET_TABLE_+(.-1b), %ecx;			\
	jmp	*name@GOT(%ecx)
#elif defined(__aarch64__)
#define	JUMP(name)							\
	hint	#34;		/* bti c */				\
	adrp	x16, :got:name;						\
	ldr	x16, [x16, :got_lo12:name];				\
	br	x16
#else
#error "no jump for this machine"
#endif

#define	FORWARD(name, version)						\
	.p2align 4;							\
	.globl	__libc##name;						\
	.type	__libc##name, %function;				\
__libc##name:								\
	.cfi_startproc;							\
	JUMP(name);							\
	.cfi_endproc;							\
	.size	__libc##name, . - __libc##name;				\
	.symver	__libc##name, name@version, remove

	.text
FORWARD(_Unwind_DeleteException, GCC_3.0)
FORWARD(_Unwind_Find_FDE, GCC_3.0)
FORWARD(_Unwind_ForcedUnwind, GCC_3.0)
FORWARD(_Unwind_GetDataRelBase, GCC_3.0)
FORWARD(_Unwind_GetGR, GCC_3.0)
FORWARD(_Unwind_GetIP, GCC_3.0)
FORWARD(_Unwind_GetLanguageSpecificData, GCC_3.0)
FORWARD(_Unwind_GetRegionStart, GCC_3.0)
FORWARD(_Unwind_GetTextRelBase, GCC_3.0)
FORWARD(_Unwind_RaiseException, GCC_3.0)
FORWARD(_Unwind_Resume, GCC_3.0)
FORWARD(_Unwind_SetGR, GCC_3.0)
FORWARD(_Unwind_SetIP, GCC_3.0)
FORWARD(__deregister_frame, GCC_3.0)
FORWARD(__deregister_frame_info, GCC_3.0)
FORWARD(__deregister_frame_info_bases, GCC_3.0)
FORWARD(__register_frame, GCC_3.0)
FORWARD(__register_frame_info, GCC_3.0)
FORWARD(__register_frame_info_bases, GCC_3.0)
FORWARD(__register_frame_info_table, GCC_3.0)
FORWARD(__register_frame_info_table_bases, GCC_3.0)
FORWARD(__register_frame_table, GCC_3.0)
FORWARD(_Unwind_Backtrace, GCC_3.3)
FORWARD(_Unwind_FindEnclosingFunction, GCC_3.3)
FORWARD(_Unwind_GetCFA, GCC_3.3)
FORWARD(_Unwind_Resume_or_Rethrow, GCC_3.3)
FORWARD(__gcc_personality_v0, GCC_3.3.1)
FORWARD(_Unwind_GetIPInfo, GCC_4.2.0)
