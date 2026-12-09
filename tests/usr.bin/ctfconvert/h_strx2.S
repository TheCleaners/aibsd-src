/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * DWARF 5 by hand: one variable, "int strx2_var", whose names use
 * DW_FORM_strx2 (a two-byte index into the string offsets table).
 *
 * The string offsets are relocations against .debug_str, as a
 * compiler writes them, and the variable's name is the last of them:
 * its relocation ends exactly where the section ends.
 */
#ifdef _LP64
#define	ADDRSIZE	8
#else
#define	ADDRSIZE	4
#endif

	.file	"h_strx2.c"
	.data
	.globl	strx2_var
	.type	strx2_var, %object
	.size	strx2_var, 4
strx2_var:
	.long	0

	.section .debug_abbrev,"",%progbits
.Labbrev:
	.uleb128 1		/* abbreviation 1 */
	.uleb128 0x11		/* DW_TAG_compile_unit */
	.byte	1		/* has children */
	.uleb128 0x13		/* DW_AT_language */
	.uleb128 0x0b		/* DW_FORM_data1 */
	.uleb128 0x03		/* DW_AT_name */
	.uleb128 0x26		/* DW_FORM_strx2 */
	.uleb128 0x25		/* DW_AT_producer */
	.uleb128 0x26		/* DW_FORM_strx2 */
	.uleb128 0x72		/* DW_AT_str_offsets_base */
	.uleb128 0x17		/* DW_FORM_sec_offset */
	.byte	0, 0
	.uleb128 2		/* abbreviation 2 */
	.uleb128 0x24		/* DW_TAG_base_type */
	.byte	0		/* no children */
	.uleb128 0x03		/* DW_AT_name */
	.uleb128 0x26		/* DW_FORM_strx2 */
	.uleb128 0x3e		/* DW_AT_encoding */
	.uleb128 0x0b		/* DW_FORM_data1 */
	.uleb128 0x0b		/* DW_AT_byte_size */
	.uleb128 0x0b		/* DW_FORM_data1 */
	.byte	0, 0
	.uleb128 3		/* abbreviation 3 */
	.uleb128 0x34		/* DW_TAG_variable */
	.byte	0		/* no children */
	.uleb128 0x03		/* DW_AT_name */
	.uleb128 0x26		/* DW_FORM_strx2 */
	.uleb128 0x49		/* DW_AT_type */
	.uleb128 0x13		/* DW_FORM_ref4 */
	.uleb128 0x3f		/* DW_AT_external */
	.uleb128 0x19		/* DW_FORM_flag_present */
	.byte	0, 0
	.byte	0

	.section .debug_info,"",%progbits
.Lcu:
	.long	.Lcu_end - .Lcu_start	/* unit_length */
.Lcu_start:
	.short	5			/* version */
	.byte	1			/* DW_UT_compile */
	.byte	ADDRSIZE
	.long	.Labbrev		/* debug_abbrev_offset */
	.uleb128 1			/* compile unit */
	.byte	0x0c			/* DW_LANG_C99 */
	.short	0			/* name: string 0 */
	.short	1			/* producer: string 1 */
	.long	.Lstroff_base
.Lint:
	.uleb128 2			/* base type */
	.short	2			/* name: string 2 */
	.byte	5			/* DW_ATE_signed */
	.byte	4			/* byte size */
	.uleb128 3			/* variable */
	.short	3			/* name: string 3 */
	.long	.Lint - .Lcu		/* type */
	.byte	0			/* end of children */
.Lcu_end:

	.section .debug_str_offsets,"",%progbits
	.long	.Lstroff_end - .Lstroff_start	/* unit_length */
.Lstroff_start:
	.short	5			/* version */
	.short	0			/* padding */
.Lstroff_base:
	.long	.Lstr0
	.long	.Lstr1
	.long	.Lstr2
	.long	.Lstr3
.Lstroff_end:

	.section .debug_str,"MS",%progbits,1
.Lstr:
.Lstr0:	.asciz	"h_strx2.c"
.Lstr1:	.asciz	"by hand"
.Lstr2:	.asciz	"int"
.Lstr3:	.asciz	"strx2_var"
