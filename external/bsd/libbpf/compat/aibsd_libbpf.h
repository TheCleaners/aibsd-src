/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Included ahead of libbpf's BTF sources.  elftoolchain's
 * libelf has an elf_open() of its own; libbpf's internal one (not
 * built here) is renamed so the two declarations don't collide.
 */
#ifndef _AIBSD_LIBBPF_H
#define _AIBSD_LIBBPF_H
#include <stddef.h>	/* offsetof() before libbpf's own fallback */
#include <libelf.h>
#define elf_open	libbpf_elf_open
#define elf_close	libbpf_elf_close

/*
 * libbpf_internal.h has inline wrappers for Linux system calls that the
 * BTF code never calls.  Elsewhere they compile to syscall(-1), ENOSYS.
 */
#ifndef __linux__
#define __NR_memfd_create	(-1)
#define __NR_dup3		(-1)
#endif

/*
 * Linux-only errno names libbpf turns into strings; values outside the
 * host's range, so the switch cases stay distinct and never match.
 */
#include <errno.h>
#ifndef EBADFD
#define EBADFD		10077
#endif
#ifndef EUCLEAN
#define EUCLEAN		10117
#endif

/* Declared in parameter lists only; the kernel interface isn't built. */
union bpf_attr;
#endif
