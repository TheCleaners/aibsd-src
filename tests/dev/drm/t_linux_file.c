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
 * Tests of the drm2 Linux file layer: Linux files, descriptors, the
 * ioctl window, poll; dma-bufs and sync files on it.  The tests run inside
 * the rump kernel (liblinux/linux_file_test.c, linux_dma_buf_test.c);
 * this program calls them and reports.
 */

#include <sys/cdefs.h>

#include <stdlib.h>

#include <atf-c.h>

#include <rump/rump.h>

#include "liblinux/drm_linux_tests.h"

static void
run(const char *(*test)(void))
{
	const char *msg;

	/*
	 * The tests start threads; a rump kernel has 2 virtual CPUs by
	 * default and does not preempt.  Virtual CPUs are only scheduling
	 * slots, so more than the host has is fine.
	 */
	setenv("RUMP_NCPU", "8", 0);
	rump_init();
	rump_schedule();
	msg = (*test)();
	rump_unschedule();
	ATF_REQUIRE_MSG(msg == NULL, "%s", msg);
}

#define	TC(name, descr)							      \
	ATF_TC(name);							      \
	ATF_TC_HEAD(name, tc)						      \
	{								      \
		atf_tc_set_md_var(tc, "descr", descr);			      \
	}								      \
	ATF_TC_BODY(name, tc)						      \
	{								      \
		run(rumpns_drm_linux_test_##name);			      \
	}

TC(dmabuf_basic, "dma-bufs on Linux files: export, fd, get, attach and "
    "map, shared kernel mappings, size by lseek and fstat, release once; "
    "sync files: create, install, get fence, poll; each kind refused as "
    "the other")
TC(file_chrdev, "Linux character devices opened from a cdevsw: stub "
    "open switching operations, failed opens, poll and kqueue through the "
    "poll method, release on close")
TC(file_basic, "file references and release, descriptor reservations, "
    "fget, ioctl through NetBSD fileops with the argument window, "
    "IOC_VOID arguments, poll attach and detach, close")

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, dmabuf_basic);
	ATF_TP_ADD_TC(tp, file_basic);
	ATF_TP_ADD_TC(tp, file_chrdev);

	return atf_no_error();
}
