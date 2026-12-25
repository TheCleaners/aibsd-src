/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* Memory in pieces of 2 to 16 bytes, at any address but for "vec". */

#include <sys/cdefs.h>

typedef long long vec __attribute__((__vector_size__(16), __may_alias__));
typedef long long vecu __attribute__((__vector_size__(16), __may_alias__,
    __aligned__(1)));
typedef uint64_t word64 __attribute__((__may_alias__, __aligned__(1)));
typedef uint32_t word32 __attribute__((__may_alias__, __aligned__(1)));
typedef uint16_t word16 __attribute__((__may_alias__, __aligned__(1)));

#define	LOAD(type, p)		(*(const type *)(const void *)(p))
#define	STORE(type, p, v)	(*(type *)(void *)(p) = (v))

/* From here on "rep movs" and "rep stos" are faster. */
#define	MOVE_REP_MIN		1024
#define	SET_REP_MIN		2048
