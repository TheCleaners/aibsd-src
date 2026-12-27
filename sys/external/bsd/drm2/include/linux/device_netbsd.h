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

#ifndef	_LINUX_DEVICE_NETBSD_H_
#define	_LINUX_DEVICE_NETBSD_H_

/*
 * Linux and NetBSD both call their device structure `struct device',
 * and they are different structures.  Linux code gets Linux's: from
 * here on, the token `device' means `linux_device'.  NetBSD's is still
 * reached through device_t, which <sys/device.h> (included first, so it
 * is not renamed) defines as a pointer to it.
 *
 * The DRM build force-includes this header so that the rename holds
 * from the first line of every file (Linux headers forward-declare
 * `struct device;' everywhere).  Compat headers that mention struct
 * device include it too.  NetBSD headers that use the token as a field
 * name (pciio.h) are renamed consistently, which is harmless.
 */

#include <sys/device.h>
#include <sys/systm.h>

/*
 * Two more names of NetBSD's that drivers define for themselves:
 * QUIET, the autoconfiguration print functions' value (0 for those
 * that need it here), and hexdump, reached as netbsd_hexdump.
 */
#undef	QUIET

static inline void
netbsd_hexdump(void (*pr)(const char *, ...) __printflike(1, 2),
    const char *msg, const void *ptr, size_t len)
{
	hexdump(pr, msg, ptr, len);
}
#define	hexdump	linux_driver_hexdump

#define	device	linux_device

struct device;

#endif	/* _LINUX_DEVICE_NETBSD_H_ */
