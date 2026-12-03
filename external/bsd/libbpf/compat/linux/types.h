/* SPDX-License-Identifier: BSD-2-Clause */
/* aiBSD: kernel-style integer types for libbpf's BTF code. */
#ifndef _AIBSD_LINUX_TYPES_H
#define _AIBSD_LINUX_TYPES_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint8_t __u8;  typedef int8_t __s8;
typedef uint16_t __u16; typedef int16_t __s16;
typedef uint32_t __u32; typedef int32_t __s32;
typedef uint64_t __u64; typedef int64_t __s64;
typedef __u16 __be16; typedef __u32 __be32; typedef __u64 __be64;
typedef __u16 __le16; typedef __u32 __le32; typedef __u64 __le64;
typedef __u64 __attribute__((__aligned__(8))) __aligned_u64;
#ifndef __bitwise
#define __bitwise
#endif
#endif
