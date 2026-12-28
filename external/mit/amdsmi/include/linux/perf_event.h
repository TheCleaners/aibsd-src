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
 * Enough of Linux's interface to event counters for the library to
 * compile; see <asm/unistd.h>.
 */
#ifndef _AMDSMI_LINUX_PERF_EVENT_H_
#define	_AMDSMI_LINUX_PERF_EVENT_H_

#include <sys/ioccom.h>

#include <stdint.h>

struct perf_event_attr {
	uint32_t	type;
	uint32_t	size;
	uint64_t	config;
	uint64_t	sample_type;
	uint64_t	read_format;
	unsigned	disabled:1;
	unsigned	inherit:1;
};

#define	PERF_SAMPLE_IDENTIFIER		0
#define	PERF_FORMAT_TOTAL_TIME_ENABLED	0
#define	PERF_FORMAT_TOTAL_TIME_RUNNING	0
#define	PERF_FLAG_FD_NO_GROUP		0

/* Never reached: there is no descriptor.  */
#define	PERF_EVENT_IOC_ENABLE		_IO('$', 0)
#define	PERF_EVENT_IOC_DISABLE		_IO('$', 1)

#endif	/* _AMDSMI_LINUX_PERF_EVENT_H_ */
