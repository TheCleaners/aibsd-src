/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * DWARF 4 by hand: one function, "unspec_fn", whose return type is a
 * DW_TAG_unspecified_type, as GCC writes for the constructors it adds
 * to every file built with -fsanitize=thread.
 */
#ifdef _LP64
#define	ADDRSIZE	8
#define	ADDR		.quad
#else
#define	ADDRSIZE	4
#define	ADDR		.long
#endif

	.file	"h_unspec.c"
	.text
	.globl	unspec_fn
	.type	unspec_fn, %function
unspec_fn:
	.long	0
.Lfn_end:
	.size	unspec_fn, .Lfn_end - unspec_fn

	.section .debug_abbrev,"",%progbits
.Labbrev:
	.uleb128 1		/* abbreviation 1 */
	.uleb128 0x11		/* DW_TAG_compile_unit */
	.byte	1		/* has children */
	.uleb128 0x13		/* DW_AT_language */
	.uleb128 0x0b		/* DW_FORM_data1 */
	.uleb128 0x03		/* DW_AT_name */
	.uleb128 0x08		/* DW_FORM_string */
	.uleb128 0x25		/* DW_AT_producer */
	.uleb128 0x08		/* DW_FORM_string */
	.byte	0, 0
	.uleb128 2		/* abbreviation 2 */
	.uleb128 0x2e		/* DW_TAG_subprogram */
	.byte	0		/* no children */
	.uleb128 0x03		/* DW_AT_name */
	.uleb128 0x08		/* DW_FORM_string */
	.uleb128 0x49		/* DW_AT_type */
	.uleb128 0x13		/* DW_FORM_ref4 */
	.uleb128 0x3f		/* DW_AT_external */
	.uleb128 0x19		/* DW_FORM_flag_present */
	.uleb128 0x11		/* DW_AT_low_pc */
	.uleb128 0x01		/* DW_FORM_addr */
	.uleb128 0x12		/* DW_AT_high_pc */
	.uleb128 0x06		/* DW_FORM_data4 (a length) */
	.byte	0, 0
	.uleb128 3		/* abbreviation 3 */
	.uleb128 0x3b		/* DW_TAG_unspecified_type */
	.byte	0		/* no children */
	.byte	0, 0
	.byte	0

	.section .debug_info,"",%progbits
.Lcu:
	.long	.Lcu_end - .Lcu_start	/* unit_length */
.Lcu_start:
	.short	4			/* version */
	.long	.Labbrev		/* debug_abbrev_offset */
	.byte	ADDRSIZE
	.uleb128 1			/* compile unit */
	.byte	0x0c			/* DW_LANG_C99 */
	.asciz	"h_unspec.c"
	.asciz	"by hand"
	.uleb128 2			/* subprogram */
	.asciz	"unspec_fn"
	.long	.Lunspec - .Lcu		/* type */
	ADDR	unspec_fn		/* low_pc */
	.long	.Lfn_end - unspec_fn	/* high_pc */
.Lunspec:
	.uleb128 3			/* unspecified type */
	.byte	0			/* end of children */
.Lcu_end:
