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

#ifndef _VIDEO_VGA_H_
#define _VIDEO_VGA_H_

/*
 * VGA register numbers (I/O ports, or offsets in a device's MMIO window
 * of them), as drivers of VGA-compatible devices name them.
 */
#define	VGA_ATT_W	0x3c0	/* attribute controller, index/data */
#define	VGA_MIS_W	0x3c2	/* miscellaneous output, write */
#define	VGA_IS0_R	0x3c2	/* input status 0, read */
#define	VGA_SEQ_I	0x3c4	/* sequencer, index */
#define	VGA_SEQ_D	0x3c5	/* sequencer, data */
#define	VGA_MIS_R	0x3cc	/* miscellaneous output, read */
#define	VGA_IS1_RC	0x3da	/* input status 1, colour mode */

#define	VGA_MIS_COLOR		0x01	/* misc output: colour I/O addresses */
#define	VGA_MIS_ENB_MEM_ACCESS	0x02	/* misc output: decode video memory */

#define	VGA_SR01_SCREEN_OFF	0x20	/* sequencer 1: screen off */

#endif	/* _VIDEO_VGA_H_ */
