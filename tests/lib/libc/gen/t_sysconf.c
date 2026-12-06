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
 * sysconf() reports each option as <unistd.h> advertises it.
 */

#include <sys/cdefs.h>

#include <errno.h>
#include <unistd.h>

#include <atf-c.h>

#define	OPT(macro, name)	{ #macro, (long)(macro), name }

static const struct {
	const char	*macro;
	long		value;
	int		name;
} options[] = {
	OPT(_POSIX_BARRIERS, _SC_BARRIERS),
	OPT(_POSIX_CLOCK_SELECTION, _SC_CLOCK_SELECTION),
	OPT(_POSIX_MONOTONIC_CLOCK, _SC_MONOTONIC_CLOCK),
	OPT(_POSIX_READER_WRITER_LOCKS, _SC_READER_WRITER_LOCKS),
	OPT(_POSIX_SEMAPHORES, _SC_SEMAPHORES),
	OPT(_POSIX_SPIN_LOCKS, _SC_SPIN_LOCKS),
	OPT(_POSIX_THREADS, _SC_THREADS),
	OPT(_POSIX_THREAD_PRIO_PROTECT, _SC_THREAD_PRIO_PROTECT),
	OPT(_POSIX_THREAD_PROCESS_SHARED, _SC_THREAD_PROCESS_SHARED),
	OPT(_POSIX_THREAD_ROBUST_PRIO_INHERIT, _SC_THREAD_ROBUST_PRIO_INHERIT),
	OPT(_POSIX_THREAD_ROBUST_PRIO_PROTECT, _SC_THREAD_ROBUST_PRIO_PROTECT),
	OPT(_POSIX_TIMEOUTS, _SC_TIMEOUTS),
	OPT(_POSIX_TIMERS, _SC_TIMERS),
};

ATF_TC(posix_options);
ATF_TC_HEAD(posix_options, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "sysconf agrees with the <unistd.h> option macros");
}
ATF_TC_BODY(posix_options, tc)
{
	size_t i;
	long v;

	for (i = 0; i < __arraycount(options); i++) {
		errno = 0;
		v = sysconf(options[i].name);
		ATF_CHECK_MSG(errno == 0, "%s: errno %d", options[i].macro,
		    errno);
		/* An option defined as 0 may be supported at run time. */
		if (options[i].value == 0)
			continue;
		ATF_CHECK_EQ_MSG(v, options[i].value, "%s: sysconf %ld, "
		    "header %ld", options[i].macro, v, options[i].value);
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, posix_options);

	return atf_no_error();
}
