/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Minimum-width integer types (ISO C 7.22.1.2) on their own, from the
 * compiler's description of them.  <stdint.h> gets them through
 * <sys/common_int_mwgwtypes.h>; <stdbit.h> includes this header
 * directly, because C 7.18.1 makes the least types available there
 * without the rest of <stdint.h>.
 */

#ifndef _SYS_COMMON_INT_LEAST_H_
#define _SYS_COMMON_INT_LEAST_H_

#ifndef __UINT_LEAST64_TYPE__
#error Your compiler does not provide minimum-width type macros.
#endif

typedef	__INT_LEAST8_TYPE__		  int_least8_t;
typedef	__UINT_LEAST8_TYPE__		 uint_least8_t;
typedef	__INT_LEAST16_TYPE__		 int_least16_t;
typedef	__UINT_LEAST16_TYPE__		uint_least16_t;
typedef	__INT_LEAST32_TYPE__		 int_least32_t;
typedef	__UINT_LEAST32_TYPE__		uint_least32_t;
typedef	__INT_LEAST64_TYPE__		 int_least64_t;
typedef	__UINT_LEAST64_TYPE__		uint_least64_t;

#endif /* _SYS_COMMON_INT_LEAST_H_ */
