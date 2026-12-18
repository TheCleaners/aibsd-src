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

#include <sys/types.h>

#include <errno.h>
#include <stdbool.h>
#include <string.h>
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

/*
 * Programming environments: sysconf and confstr agree with the header,
 * the offered environment matches this compilation's types, and exactly
 * the offered ones have flag strings.
 */
static const struct {
	const char *env;
	int sc, cs;
	bool offered;
} envs[] = {
#define	ENV(e, v)	{ #e, _SC_V8_##e, _CS_POSIX_V8_##e##_CFLAGS, v }
#ifdef _POSIX_V8_ILP32_OFF32
	ENV(ILP32_OFF32, true),
#else
	ENV(ILP32_OFF32, false),
#endif
#ifdef _POSIX_V8_ILP32_OFFBIG
	ENV(ILP32_OFFBIG, true),
#else
	ENV(ILP32_OFFBIG, false),
#endif
#ifdef _POSIX_V8_LP64_OFF64
	ENV(LP64_OFF64, true),
#else
	ENV(LP64_OFF64, false),
#endif
#ifdef _POSIX_V8_LPBIG_OFFBIG
	ENV(LPBIG_OFFBIG, true),
#else
	ENV(LPBIG_OFFBIG, false),
#endif
#undef ENV
};

ATF_TC(environments);
ATF_TC_HEAD(environments, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "_SC_V8_*, _CS_POSIX_V8_* and the <unistd.h> constants agree");
}
ATF_TC_BODY(environments, tc)
{
	char buf[256];
	size_t i, n;
	long v;
	int noffered = 0;

	for (i = 0; i < __arraycount(envs); i++) {
		errno = 0;
		v = sysconf(envs[i].sc);
		ATF_CHECK_EQ_MSG(errno, 0, "%s: errno %d", envs[i].env, errno);
		ATF_CHECK_EQ_MSG(v, envs[i].offered ? 1 : -1, "%s: %ld",
		    envs[i].env, v);
		errno = 0;
		n = confstr(envs[i].cs, buf, sizeof(buf));
		ATF_CHECK_EQ_MSG(errno, 0, "%s: confstr errno %d",
		    envs[i].env, errno);
		/* offered: the empty string (size 1); else no value (0) */
		ATF_CHECK_EQ_MSG(n, envs[i].offered ? 1 : 0, "%s: confstr %zu",
		    envs[i].env, n);
		noffered += envs[i].offered;
	}
	ATF_REQUIRE(noffered > 0);

	/* the offered environment is the one this program was built in */
	if (sizeof(long) == 8)
		ATF_CHECK(sysconf(_SC_V8_LP64_OFF64) == 1);
	else
		ATF_CHECK(sysconf(_SC_V8_ILP32_OFFBIG) == 1);
	ATF_CHECK_EQ(sizeof(off_t), 8);

	/* V7 names answer the same */
	ATF_CHECK_EQ(sysconf(_SC_V7_LP64_OFF64), sysconf(_SC_V8_LP64_OFF64));
	ATF_CHECK_EQ(sysconf(_SC_V6_ILP32_OFFBIG),
	    sysconf(_SC_V8_ILP32_OFFBIG));

	n = confstr(_CS_POSIX_V8_WIDTH_RESTRICTED_ENVS, buf, sizeof(buf));
	ATF_REQUIRE(n > 1 && n <= sizeof(buf));
	ATF_CHECK_MSG(strstr(buf, sizeof(long) == 8 ? "POSIX_V8_LP64_OFF64" :
	    "POSIX_V8_ILP32_OFFBIG") != NULL, "width envs \"%s\"", buf);
	n = confstr(_CS_POSIX_V8_THREADS_LDFLAGS, buf, sizeof(buf));
	ATF_CHECK_STREQ(buf, "-lpthread");
	ATF_CHECK(confstr(_CS_V8_ENV, buf, sizeof(buf)) == 1);
	ATF_CHECK(confstr(_CS_V7_ENV, buf, sizeof(buf)) == 1);
}

ATF_TC(confstr_size);
ATF_TC_HEAD(confstr_size, tc)
{
	atf_tc_set_md_var(tc, "descr", "confstr returns the size needed, "
	    "NUL included, and truncates into short buffers");
}
ATF_TC_BODY(confstr_size, tc)
{
	char buf[1024], small[4];
	size_t n;

	n = confstr(_CS_PATH, NULL, 0);
	ATF_REQUIRE(n > 1);
	ATF_REQUIRE(confstr(_CS_PATH, buf, sizeof(buf)) == n);
	ATF_CHECK_EQ_MSG(strlen(buf) + 1, n, "strlen %zu, confstr %zu",
	    strlen(buf), n);
	ATF_REQUIRE(confstr(_CS_PATH, small, sizeof(small)) == n);
	ATF_CHECK_EQ(strlen(small), sizeof(small) - 1);
	ATF_CHECK(strncmp(small, buf, sizeof(small) - 1) == 0);

	errno = 0;
	ATF_CHECK(confstr(-1, buf, sizeof(buf)) == 0 && errno == EINVAL);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, posix_options);
	ATF_TP_ADD_TC(tp, environments);
	ATF_TP_ADD_TC(tp, confstr_size);

	return atf_no_error();
}
