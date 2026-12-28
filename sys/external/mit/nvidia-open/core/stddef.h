/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef NVIDIA_CORE_STDDEF_H
#define	NVIDIA_CORE_STDDEF_H

typedef __SIZE_TYPE__ size_t;
typedef __PTRDIFF_TYPE__ ptrdiff_t;
#ifndef __cplusplus
typedef __WCHAR_TYPE__ wchar_t;
#endif

#ifndef NULL
#ifdef __cplusplus
#define	NULL	__null
#else
#define	NULL	((void *)0)
#endif
#endif
#ifndef offsetof
#define	offsetof(t, m)	__builtin_offsetof(t, m)
#endif

#endif
