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
 * The user side of the test of bpf_set_write(): write to a descriptor
 * of the test's link type and see what the write function got.  The
 * including file says how to reach the kernel: BW_OPEN, BW_IOCTL,
 * BW_WRITE, BW_CLOSE, and bw_result(), which fetches the result.
 */

#include <sys/ioctl.h>

#include <net/bpf.h>
#include <net/if.h>

#include <errno.h>
#include <fcntl.h>
#include <string.h>

static void bw_result(struct bpf_write_result *);

static unsigned int
bw_fill(unsigned char *buf, size_t len, unsigned int seed)
{
	unsigned int sum = 0;
	size_t i;

	for (i = 0; i < len; i++) {
		buf[i] = (unsigned char)(seed + 7 * i);
		if (i == 0 && buf[i] == BPF_WRITE_TEST_REFUSE)
			buf[i]++;
		sum += buf[i];
	}
	return sum;
}

static void
bw_body(const char *ifname)
{
	static unsigned char buf[BPF_WRITE_TEST_MAXLEN + 1];
	struct bpf_write_result res;
	struct ifreq ifr;
	unsigned int dlt, sum;
	int fd;

	RL(fd = BW_OPEN("/dev/bpf", O_RDWR));
	memset(&ifr, 0, sizeof(ifr));
	strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
	RL(BW_IOCTL(fd, BIOCSETIF, &ifr));
	dlt = BPF_WRITE_TEST_DLT;
	RL(BW_IOCTL(fd, BIOCSDLT, &dlt));

	/* A short packet arrives as written. */
	sum = bw_fill(buf, 100, 1);
	ATF_REQUIRE_EQ(BW_WRITE(fd, buf, 100), 100);
	bw_result(&res);
	ATF_CHECK_EQ(res.count, 1);
	ATF_CHECK_EQ(res.len, 100);
	ATF_CHECK_EQ(res.sum, sum);

	/* So does the longest one, in several mbufs. */
	sum = bw_fill(buf, BPF_WRITE_TEST_MAXLEN, 2);
	ATF_REQUIRE_EQ(BW_WRITE(fd, buf, BPF_WRITE_TEST_MAXLEN),
	    BPF_WRITE_TEST_MAXLEN);
	bw_result(&res);
	ATF_CHECK_EQ(res.count, 2);
	ATF_CHECK_EQ(res.len, BPF_WRITE_TEST_MAXLEN);
	ATF_CHECK_EQ(res.sum, sum);

	/* A longer one is refused before the function sees it. */
	(void)bw_fill(buf, BPF_WRITE_TEST_MAXLEN + 1, 3);
	ATF_CHECK_ERRNO(EMSGSIZE,
	    BW_WRITE(fd, buf, BPF_WRITE_TEST_MAXLEN + 1) == -1);

	/* The function's error is the error of the write. */
	(void)bw_fill(buf, 50, 4);
	buf[0] = BPF_WRITE_TEST_REFUSE;
	ATF_CHECK_ERRNO(BPF_WRITE_TEST_ERRNO, BW_WRITE(fd, buf, 50) == -1);

	/* Nothing to write is nothing to call the function for. */
	ATF_CHECK_EQ(BW_WRITE(fd, buf, 0), 0);
	bw_result(&res);
	ATF_CHECK_EQ(res.count, 2);
	ATF_CHECK_EQ(res.len, BPF_WRITE_TEST_MAXLEN);

	RL(BW_CLOSE(fd));
}
