/*	$NetBSD$	*/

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

/*
 * The kernel side of the test of bpf_set_write(): a link type of its
 * own on an interface, with a write function that notes what it gets.
 * Shared by the rump kernel test (tests/rump/rumpnet/t_bpf_write) and the
 * bpf_write_tester module.
 */

#ifndef _TESTS_BPF_WRITE_TESTS_H_
#define _TESTS_BPF_WRITE_TESTS_H_

#define	BPF_WRITE_TEST_DLT	DLT_USER0
#define	BPF_WRITE_TEST_MAXLEN	4000	/* longest packet taken */
#define	BPF_WRITE_TEST_REFUSE	0xee	/* first byte of a refused packet */
#define	BPF_WRITE_TEST_ERRNO	EHOSTDOWN	/* ... and what write gets */

struct bpf_write_result {
	unsigned int	count;		/* packets taken */
	unsigned int	len;		/* length of the last */
	unsigned int	sum;		/* sum of its bytes */
};

#ifdef _KERNEL
const char *bpf_write_test_setup(const char *);
void	bpf_write_test_result(struct bpf_write_result *);
void	rumptest_bpf_write_setup(const char *);
void	rumptest_bpf_write_result(struct bpf_write_result *);
#endif

#endif /* _TESTS_BPF_WRITE_TESTS_H_ */
