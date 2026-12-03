/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * aiBSD: the few eBPF ABI definitions libbpf's BTF code refers to
 * (.BTF.ext records, CO-RE relocation kinds, instruction layout).
 * Written from the format's public definitions (LLVM's
 * llvm/DebugInfo/BTF/BTF.h); nothing here talks to a kernel.
 */
#ifndef _AIBSD_LINUX_BPF_H
#define _AIBSD_LINUX_BPF_H
#include <linux/types.h>

/* Instruction classes, sizes and modes used by libbpf's BTF code. */
#define BPF_LD		0x00
#define BPF_IMM		0x00
#define BPF_DW		0x18

#define BPF_F_MMAPABLE	(1U << 10)
#define BPF_F_TOKEN_FD	(1U << 16)

enum bpf_cmd {
	BPF_PROG_LOAD = 5,
	BPF_PROG_BIND_MAP = 35,
};

enum bpf_prog_type { BPF_PROG_TYPE_UNSPEC = 0 };
enum bpf_attach_type { BPF_ATTACH_TYPE_UNSPEC_ = 0 };

struct bpf_insn {
	__u8	code;
	__u8	dst_reg:4;
	__u8	src_reg:4;
	__s16	off;
	__s32	imm;
};

struct bpf_func_info {
	__u32	insn_off;
	__u32	type_id;
};

struct bpf_line_info {
	__u32	insn_off;
	__u32	file_name_off;
	__u32	line_off;
	__u32	line_col;	/* line << 10 | column */
};

enum bpf_core_relo_kind {
	BPF_CORE_FIELD_BYTE_OFFSET = 0,
	BPF_CORE_FIELD_BYTE_SIZE = 1,
	BPF_CORE_FIELD_EXISTS = 2,
	BPF_CORE_FIELD_SIGNED = 3,
	BPF_CORE_FIELD_LSHIFT_U64 = 4,
	BPF_CORE_FIELD_RSHIFT_U64 = 5,
	BPF_CORE_TYPE_ID_LOCAL = 6,
	BPF_CORE_TYPE_ID_TARGET = 7,
	BPF_CORE_TYPE_EXISTS = 8,
	BPF_CORE_TYPE_SIZE = 9,
	BPF_CORE_ENUMVAL_EXISTS = 10,
	BPF_CORE_ENUMVAL_VALUE = 11,
	BPF_CORE_TYPE_MATCHES = 12,
};

struct bpf_core_relo {
	__u32	insn_off;
	__u32	type_id;
	__u32	access_str_off;
	enum bpf_core_relo_kind kind;
};

struct bpf_btf_info {
	__aligned_u64	btf;
	__u32		btf_size;
	__u32		id;
	__aligned_u64	name;
	__u32		name_len;
	__u32		kernel_btf;
} __attribute__((aligned(8)));

#endif
