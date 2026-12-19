/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Host tools that include <sys/endian.h>: use the host's header where
 * it has one; nbtool_config.h supplies the byte-order functions a host
 * lacks.
 */
#if defined(HAVE_SYS_ENDIAN_H) && HAVE_SYS_ENDIAN_H
#include_next <sys/endian.h>
#elif defined(HAVE_ENDIAN_H) && HAVE_ENDIAN_H
/*
 * include_next: tools/compat/sys is on the include path too, where
 * <endian.h> would name this file again.
 */
#include_next <endian.h>
#endif
