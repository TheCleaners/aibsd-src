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

#ifndef	_LINUX_FILE_NETBSD_H_
#define	_LINUX_FILE_NETBSD_H_

/*
 * Linux and NetBSD both call their open-file structure `struct file',
 * and they are different structures (as with struct device; see
 * <linux/device_netbsd.h>).  Linux code gets Linux's: from here on the
 * token `file' means `linux_file'.  NetBSD's is still reached through
 * file_t, which <sys/file.h> (included first, so not renamed) defines.
 * The NetBSD headers that use `struct file' in code are included here
 * first for the same reason.  Force-included by the DRM build.
 */

#include <sys/types.h>
/*
 * <sys/file.h> declares `struct pipe' for the pipe behind a file, and
 * i915 has an `enum pipe' (a display pipe); C has one name space for
 * both tags.  <sys/file.h> only needs a pointer to it, so it is read
 * with the tag under another name, which leaves `pipe' to the drivers.
 */
#define	pipe	netbsd_pipe
#include <sys/file.h>
#undef	pipe
#include <sys/filedesc.h>
#include <sys/vnode.h>

/*
 * In kernels with COMPAT_43, MODULAR and the like, <sys/ioctl.h> (via
 * vnode.h, event.h) includes <sys/ioctl_compat.h>, whose 4.3BSD tty
 * flags are plain words in Linux code (nouveau has an enum member RAW).
 * Linux code uses none of them: drop them.  (Modules never see them.)
 */
#undef	TANDEM
#undef	CBREAK
#undef	LCASE
#undef	CRMOD
#undef	RAW
#undef	ODDP
#undef	EVENP
#undef	ANYP
#undef	NLDELAY
#undef	NL0
#undef	NL1
#undef	NL2
#undef	NL3
#undef	TBDELAY
#undef	TAB0
#undef	TAB1
#undef	TAB2
#undef	XTABS
#undef	CRDELAY
#undef	CR0
#undef	CR1
#undef	CR2
#undef	CR3
#undef	VTDELAY
#undef	FF0
#undef	FF1
#undef	BSDELAY
#undef	BS0
#undef	BS1
#undef	ALLDELAY
#undef	CRTBS
#undef	PRTERA
#undef	CRTERA
#undef	TILDE
#undef	LITOUT
#undef	NOHANG
#undef	L001000
#undef	CRTKIL
#undef	PASS8
#undef	CTLECH
#undef	DECCTQ

#define	file	linux_file

struct file;

#endif	/* _LINUX_FILE_NETBSD_H_ */
