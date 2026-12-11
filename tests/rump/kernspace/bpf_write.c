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
 * The kernel side of the test of bpf_set_write(), run in a rump kernel
 * (tests/rump/rumpnet/t_bpf_write) and in the kernel (the bpf_write_tester
 * module).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/errno.h>
#include <sys/lwp.h>
#include <sys/mbuf.h>
#include <sys/mutex.h>

#include <net/if.h>
#include <net/bpf.h>

#include "bpf_write_tests.h"

#define	_STR(x)	#x
#define	STR(x)	_STR(x)

static struct bpf_if *bw_bif;
static struct ifnet *bw_ifp;
static int bw_cookie;
static struct bpf_write_result bw_result;
static volatile u_int bw_errors;

/* The write function: note the packet, or refuse it. */
static int
bw_write(struct ifnet *ifp, struct mbuf *m0, void *arg)
{
	struct mbuf *m;
	u_int len = 0, sum = 0;
	int i, first = -1;

	if (ifp != bw_ifp || arg != &bw_cookie ||
	    (m0->m_flags & M_PKTHDR) == 0)
		atomic_inc_uint(&bw_errors);
	for (m = m0; m != NULL; m = m->m_next) {
		for (i = 0; i < m->m_len; i++) {
			if (first == -1)
				first = mtod(m, uint8_t *)[i];
			sum += mtod(m, uint8_t *)[i];
		}
		len += m->m_len;
	}
	if (len != (u_int)m0->m_pkthdr.len)
		atomic_inc_uint(&bw_errors);
	m_freem(m0);
	if (first == BPF_WRITE_TEST_REFUSE)
		return BPF_WRITE_TEST_ERRNO;
	bw_result.len = len;
	bw_result.sum = sum;
	bw_result.count++;
	return 0;
}

/*
 * Give the interface the link type of the test, with the write
 * function.  The type goes when the interface does.  Returns NULL, or
 * the place where it failed.
 */
const char *
bpf_write_test_setup(const char *ifname)
{
	const char *msg = NULL;
	struct psref psref;
	struct ifnet *ifp;
	int bound;

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond)) {						      \
			msg = __FILE__ ":" STR(__LINE__) ": " #cond;	      \
			goto out;					      \
		}							      \
	} while (0)

	bound = curlwp_bind();
	ifp = if_get(ifname, &psref);
	if (ifp == NULL) {
		curlwp_bindx(bound);
		return "no such interface";
	}
	memset(&bw_result, 0, sizeof(bw_result));
	bw_ifp = ifp;

	/* Not before the type is attached. */
	CHECK(bpf_set_write(ifp, BPF_WRITE_TEST_DLT, bw_write, &bw_cookie,
	    BPF_WRITE_TEST_MAXLEN) == ENOENT);
	bpf_attach2(ifp, BPF_WRITE_TEST_DLT, 0, &bw_bif);
	CHECK(bpf_set_write(ifp, BPF_WRITE_TEST_DLT, bw_write, &bw_cookie,
	    BPF_WRITE_TEST_MAXLEN) == 0);
	/* One function for a type. */
	CHECK(bpf_set_write(ifp, BPF_WRITE_TEST_DLT, bw_write, &bw_cookie,
	    BPF_WRITE_TEST_MAXLEN) == EEXIST);
out:
	if_put(ifp, &psref);
	curlwp_bindx(bound);
	return msg;
#undef CHECK
}

void
bpf_write_test_result(struct bpf_write_result *res)
{

	*res = bw_result;
	if (bw_errors != 0)
		res->count = UINT_MAX;
}

/* For the rump kernel test. */
void
rumptest_bpf_write_setup(const char *ifname)
{
	const char *msg;

	msg = bpf_write_test_setup(ifname);
	if (msg != NULL)
		panic("bpf write test setup: %s", msg);
}

void
rumptest_bpf_write_result(struct bpf_write_result *res)
{

	bpf_write_test_result(res);
}
