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

#ifndef _LINUX_UNITS_H_
#define _LINUX_UNITS_H_

/* SI prefixes and unit conversions.  */
#define	PETA	1000000000000000ULL
#define	TERA	1000000000000ULL
#define	GIGA	1000000000UL
#define	MEGA	1000000UL
#define	KILO	1000UL
#define	HECTO	100UL
#define	DECA	10UL
#define	DECI	10UL
#define	CENTI	100UL
#define	MILLI	1000UL
#define	MICRO	1000000UL
#define	NANO	1000000000UL
#define	PICO	1000000000000ULL
#define	FEMTO	1000000000000000ULL

#define	NANOHZ_PER_HZ		1000000000UL
#define	MICROHZ_PER_HZ		1000000UL
#define	MILLIHZ_PER_HZ		1000UL
#define	HZ_PER_KHZ		1000UL
#define	HZ_PER_MHZ		1000000UL
#define	HZ_PER_GHZ		1000000000UL
#define	KHZ_PER_MHZ		1000UL
#define	KHZ_PER_GHZ		1000000UL
#define	MHZ_PER_GHZ		1000UL

#define	MILLIWATT_PER_WATT	1000UL
#define	MICROWATT_PER_MILLIWATT	1000UL
#define	MICROWATT_PER_WATT	1000000UL

#define	ABSOLUTE_ZERO_MILLICELSIUS	-273150

#endif	/* _LINUX_UNITS_H_ */
