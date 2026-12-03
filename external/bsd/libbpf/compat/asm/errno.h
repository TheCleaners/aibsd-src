/* SPDX-License-Identifier: BSD-2-Clause */
/* Linux's <asm/errno.h>; the host's errno values serve. */
#ifndef _AIBSD_ASM_ERRNO_H
#define _AIBSD_ASM_ERRNO_H
#if defined(__has_include_next) && __has_include_next(<asm/errno.h>)
#include_next <asm/errno.h>
#else
#include <errno.h>
#endif
#endif
