/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * The open(2) flags that <stdlib.h> must also define (for mkostemp),
 * under reserved names, so the values have one home.  <fcntl.h> and
 * <stdlib.h> map them to the public names under their own guards.
 */

#ifndef _SYS__OFLAGS_H_
#define _SYS__OFLAGS_H_

#define	__O_RDWR	0x00000002	/* open for reading and writing */
#define	__O_APPEND	0x00000008	/* set append mode */
#define	__O_SYNC	0x00000080	/* synchronous writes */
#define	__O_NOCTTY	0x00008000	/* don't assign controlling terminal */
#define	__O_DSYNC	0x00010000	/* write: I/O data completion */
#define	__O_RSYNC	0x00020000	/* read: I/O completion as for write */
#define	__O_CLOEXEC	0x00400000	/* set close on exec */
#define	__O_CLOFORK	0x08000000	/* set close on fork */

#endif /* !_SYS__OFLAGS_H_ */
