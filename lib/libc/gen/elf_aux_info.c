/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/cdefs.h>

#include <sys/auxv.h>

#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <string.h>

#ifdef _LP64
typedef Aux64Info	aux_t;
#else
typedef Aux32Info	aux_t;
#endif

/*
 * The auxiliary vector the kernel passed this process, through the same
 * accessor the dynamic linker and the static startup code provide.
 */
static bool
aux_find(unsigned long type, unsigned long *valp)
{
	const aux_t *aux;

	if ((aux = _dlauxinfo()) == NULL)
		return false;
	for (; aux->a_type != AT_NULL; aux++) {
		if (aux->a_type == type) {
			*valp = (unsigned long)aux->a_v;
			return true;
		}
	}
	return false;
}

/*
 * FreeBSD's interface: the entry copied into a buffer of the entry's
 * size, int or long.  0, or EINVAL for a size that does not match and
 * ENOENT for an entry the vector does not hold.
 */
int
elf_aux_info(int type, void *buf, int buflen)
{
	unsigned long val;
	int ival;

	switch (type) {
	case AT_HWCAP:
	case AT_HWCAP2:
	case AT_BASE:
	case AT_ENTRY:
	case AT_PHDR:
	case AT_STACKBASE:
		if (buflen != (int)sizeof(unsigned long))
			return EINVAL;
		if (!aux_find((unsigned long)type, &val))
			return ENOENT;
		memcpy(buf, &val, sizeof(val));
		return 0;
	case AT_PAGESZ:
	case AT_PHENT:
	case AT_PHNUM:
	case AT_FLAGS:
	case AT_EUID:
	case AT_RUID:
	case AT_EGID:
	case AT_RGID:
		if (buflen != (int)sizeof(int))
			return EINVAL;
		if (!aux_find((unsigned long)type, &val))
			return ENOENT;
		ival = (int)val;
		memcpy(buf, &ival, sizeof(ival));
		return 0;
	default:
		return ENOENT;
	}
}

/*
 * The GNU C library's interface: the entry's value, or 0 with errno set
 * to ENOENT when the vector does not hold it.
 */
unsigned long
getauxval(unsigned long type)
{
	unsigned long val;

	if (!aux_find(type, &val)) {
		errno = ENOENT;
		return 0;
	}
	return val;
}
