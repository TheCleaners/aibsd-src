/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * aiBSD: included ahead of libbpf's BTF sources.  elftoolchain's
 * libelf has an elf_open() of its own; libbpf's internal one (not
 * built here) is renamed so the two declarations don't collide.
 */
#ifndef _AIBSD_LIBBPF_H
#define _AIBSD_LIBBPF_H
#include <libelf.h>
#define elf_open	libbpf_elf_open
#define elf_close	libbpf_elf_close
#endif
