/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _LINUX_CRC16_H_
#define _LINUX_CRC16_H_

#include <sys/types.h>

/* CRC-16 with the polynomial 0x8005, reflected, nothing inverted.  */
static inline uint16_t
crc16(uint16_t crc, const void *p, size_t len)
{
	const uint8_t *b = p;
	unsigned i;

	while (len-- > 0) {
		crc ^= *b++;
		for (i = 0; i < NBBY; i++)
			crc = (crc >> 1) ^ ((crc & 1) ? 0xa001 : 0);
	}
	return crc;
}

#endif	/* _LINUX_CRC16_H_ */
