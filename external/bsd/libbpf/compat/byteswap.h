/* SPDX-License-Identifier: BSD-2-Clause */
/* glibc's <byteswap.h>, for libbpf's BTF code. */
#ifndef _AIBSD_BYTESWAP_H
#define _AIBSD_BYTESWAP_H
#if defined(__has_include_next) && __has_include_next(<byteswap.h>)
#include_next <byteswap.h>
#else
#define bswap_16(x)	__builtin_bswap16(x)
#define bswap_32(x)	__builtin_bswap32(x)
#define bswap_64(x)	__builtin_bswap64(x)
#endif
#endif
