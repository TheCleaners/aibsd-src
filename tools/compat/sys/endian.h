/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Host tools that include <sys/endian.h>: use the host's header where
 * it has one, else its <endian.h>; nbtool_config.h supplies the
 * byte-order functions a host lacks.
 *
 * Ask the compiler what the host has, not configure: configure finds
 * this very file when it looks for <sys/endian.h>.  tools/compat/sys is
 * on the include path too, so a host header's <endian.h> also lands
 * here; include_next then continues past this directory to the host's.
 */
#if defined(__has_include_next)
#if __has_include_next(<sys/endian.h>)
#include_next <sys/endian.h>
#elif __has_include_next(<endian.h>)
#include_next <endian.h>
#endif
#endif
