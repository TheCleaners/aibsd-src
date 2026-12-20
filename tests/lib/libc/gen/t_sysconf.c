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
#include <sys/mman.h>
#include <sys/socket.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

/*
 * Every option of the system interfaces with a sysconf name, and the
 * values the spec allows for each:
 *  V	-1 or the version (_POSIX_VERSION; _POSIX2_VERSION for 2_C_BIND);
 *	options defined as 0 in the header are decided at run time and
 *	answer the same way;
 *  P	greater than 0 (always supported);
 *  X	an X/Open option: -1 or a value other than 0.
 * Whatever the kind, sysconf agrees with a header value that is not 0.
 * The utility options (_SC_2_* other than C_BIND) and the XSI version
 * names belong to the utilities and XSI work and are not listed yet.
 */
#define	OPT(kind, macro, name)	{ kind, #macro, (long)(macro), name }

static const struct {
	char		kind;
	const char	*macro;
	long		value;
	int		name;
} options[] = {
	OPT('V', _POSIX_ADVISORY_INFO, _SC_ADVISORY_INFO),
	OPT('V', _POSIX_ASYNCHRONOUS_IO, _SC_ASYNCHRONOUS_IO),
	OPT('V', _POSIX_BARRIERS, _SC_BARRIERS),
	OPT('V', _POSIX_CLOCK_SELECTION, _SC_CLOCK_SELECTION),
	OPT('V', _POSIX_CPUTIME, _SC_CPUTIME),
	OPT('V', _POSIX_DEVICE_CONTROL, _SC_DEVICE_CONTROL),
	OPT('V', _POSIX_FSYNC, _SC_FSYNC),
	OPT('V', _POSIX_IPV6, _SC_IPV6),
	OPT('P', _POSIX_JOB_CONTROL, _SC_JOB_CONTROL),
	OPT('V', _POSIX_MAPPED_FILES, _SC_MAPPED_FILES),
	OPT('V', _POSIX_MEMLOCK, _SC_MEMLOCK),
	OPT('V', _POSIX_MEMLOCK_RANGE, _SC_MEMLOCK_RANGE),
	OPT('V', _POSIX_MEMORY_PROTECTION, _SC_MEMORY_PROTECTION),
	OPT('V', _POSIX_MESSAGE_PASSING, _SC_MESSAGE_PASSING),
	OPT('V', _POSIX_MONOTONIC_CLOCK, _SC_MONOTONIC_CLOCK),
	OPT('V', _POSIX_PRIORITIZED_IO, _SC_PRIORITIZED_IO),
	OPT('V', _POSIX_PRIORITY_SCHEDULING, _SC_PRIORITY_SCHEDULING),
	OPT('V', _POSIX_RAW_SOCKETS, _SC_RAW_SOCKETS),
	OPT('V', _POSIX_READER_WRITER_LOCKS, _SC_READER_WRITER_LOCKS),
	OPT('V', _POSIX_REALTIME_SIGNALS, _SC_REALTIME_SIGNALS),
	OPT('P', _POSIX_REGEXP, _SC_REGEXP),
	OPT('P', _POSIX_SAVED_IDS, _SC_SAVED_IDS),
	OPT('V', _POSIX_SEMAPHORES, _SC_SEMAPHORES),
	OPT('V', _POSIX_SHARED_MEMORY_OBJECTS, _SC_SHARED_MEMORY_OBJECTS),
	OPT('P', _POSIX_SHELL, _SC_SHELL),
	OPT('V', _POSIX_SPAWN, _SC_SPAWN),
	OPT('V', _POSIX_SPIN_LOCKS, _SC_SPIN_LOCKS),
	OPT('V', _POSIX_SPORADIC_SERVER, _SC_SPORADIC_SERVER),
	OPT('V', _POSIX_SYNCHRONIZED_IO, _SC_SYNCHRONIZED_IO),
	OPT('V', _POSIX_THREAD_ATTR_STACKADDR, _SC_THREAD_ATTR_STACKADDR),
	OPT('V', _POSIX_THREAD_ATTR_STACKSIZE, _SC_THREAD_ATTR_STACKSIZE),
	OPT('V', _POSIX_THREAD_CPUTIME, _SC_THREAD_CPUTIME),
	OPT('V', _POSIX_THREAD_PRIO_INHERIT, _SC_THREAD_PRIO_INHERIT),
	OPT('V', _POSIX_THREAD_PRIO_PROTECT, _SC_THREAD_PRIO_PROTECT),
	OPT('V', _POSIX_THREAD_PRIORITY_SCHEDULING,
	    _SC_THREAD_PRIORITY_SCHEDULING),
	OPT('V', _POSIX_THREAD_PROCESS_SHARED, _SC_THREAD_PROCESS_SHARED),
	OPT('V', _POSIX_THREAD_ROBUST_PRIO_INHERIT,
	    _SC_THREAD_ROBUST_PRIO_INHERIT),
	OPT('V', _POSIX_THREAD_ROBUST_PRIO_PROTECT,
	    _SC_THREAD_ROBUST_PRIO_PROTECT),
	OPT('V', _POSIX_THREAD_SAFE_FUNCTIONS, _SC_THREAD_SAFE_FUNCTIONS),
	OPT('V', _POSIX_THREAD_SPORADIC_SERVER, _SC_THREAD_SPORADIC_SERVER),
	OPT('V', _POSIX_THREADS, _SC_THREADS),
	OPT('V', _POSIX_TIMEOUTS, _SC_TIMEOUTS),
	OPT('V', _POSIX_TIMERS, _SC_TIMERS),
	OPT('V', _POSIX_TYPED_MEMORY_OBJECTS, _SC_TYPED_MEMORY_OBJECTS),
	OPT('V', _POSIX2_C_BIND, _SC_2_C_BIND),
	OPT('X', _XOPEN_ENH_I18N, _SC_XOPEN_ENH_I18N),
	OPT('X', _XOPEN_REALTIME, _SC_XOPEN_REALTIME),
	OPT('X', _XOPEN_REALTIME_THREADS, _SC_XOPEN_REALTIME_THREADS),
	OPT('X', _XOPEN_SHM, _SC_XOPEN_SHM),
	OPT('X', _XOPEN_UUCP, _SC_XOPEN_UUCP),
};

/*
 * The version an option reports.  The values of the earlier revisions
 * stay allowed until _POSIX_VERSION reaches 202405L; from then on every
 * option has exactly that value.
 */
static bool
version_value(long v, long version)
{
#if _POSIX_VERSION >= 202405L
	return v == version;
#else
	(void)version;
	return v == 200112L || v == 200809L;
#endif
}

ATF_TC(posix_options);
ATF_TC_HEAD(posix_options, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "every option answers a value the spec allows, as the header says");
}
ATF_TC_BODY(posix_options, tc)
{
	size_t i;
	long v, version;
	bool ok;

	errno = 0;
	ATF_CHECK_EQ(sysconf(_SC_VERSION), _POSIX_VERSION);
	ATF_CHECK_EQ(sysconf(_SC_2_VERSION), _POSIX2_VERSION);
	ATF_CHECK_EQ(errno, 0);

	for (i = 0; i < __arraycount(options); i++) {
		errno = 0;
		v = sysconf(options[i].name);
		ATF_CHECK_MSG(errno == 0, "%s: errno %d", options[i].macro,
		    errno);
		version = options[i].name == _SC_2_C_BIND ?
		    _POSIX2_VERSION : _POSIX_VERSION;
		switch (options[i].kind) {
		case 'V':
			ok = v == -1 || version_value(v, version);
			break;
		case 'P':
			ok = v > 0;
			break;
		default:
			ok = v == -1 || v > 0;
			break;
		}
		ATF_CHECK_MSG(ok, "%s: sysconf %ld not allowed",
		    options[i].macro, v);
		/* the header's value is the answer, unless it is 0 */
		if (options[i].value != 0)
			ATF_CHECK_EQ_MSG(v, options[i].value, "%s: sysconf %ld, "
			    "header %ld", options[i].macro, v,
			    options[i].value);
		if (options[i].kind == 'V' && options[i].value != 0 &&
		    options[i].value != -1)
			ATF_CHECK_MSG(version_value(options[i].value, version),
			    "%s: header %ld is not a version",
			    options[i].macro, options[i].value);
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

/*
 * Options defined as 0 are decided at run time, and sysconf must then
 * answer conclusively: -1 or a version, never 0, and the answer must
 * match what the interface really does.
 */
ATF_TC(runtime_options);
ATF_TC_HEAD(runtime_options, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "sysconf answers run-time options conclusively and truthfully");
}
ATF_TC_BODY(runtime_options, tc)
{
	char name[64];
	long v;
	int fd, s;

	errno = 0;
	v = sysconf(_SC_SHARED_MEMORY_OBJECTS);
	ATF_CHECK_EQ(errno, 0);
	ATF_CHECK_MSG(v == -1 || v == _POSIX_VERSION,
	    "_SC_SHARED_MEMORY_OBJECTS %ld", v);
	(void)snprintf(name, sizeof(name), "/t_sysconf.%d", (int)getpid());
	fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
	if (fd != -1) {
		(void)close(fd);
		(void)shm_unlink(name);
	}
	ATF_CHECK_MSG((fd != -1) == (v > 0),
	    "_SC_SHARED_MEMORY_OBJECTS %ld but shm_open %s", v,
	    fd != -1 ? "works" : strerror(errno));

	errno = 0;
	v = sysconf(_SC_IPV6);
	ATF_CHECK_EQ(errno, 0);
	ATF_CHECK_MSG(v == -1 || v == _POSIX_VERSION, "_SC_IPV6 %ld", v);
	s = socket(AF_INET6, SOCK_DGRAM, 0);
	if (s != -1)
		(void)close(s);
	ATF_CHECK_MSG((s != -1) == (v > 0), "_SC_IPV6 %ld but socket %s", v,
	    s != -1 ? "works" : strerror(errno));
}

ATF_TC(limits);
ATF_TC_HEAD(limits, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "sysconf limits agree with <limits.h> and the POSIX minimums");
}
ATF_TC_BODY(limits, tc)
{
	long v;

	errno = 0;
	ATF_CHECK_EQ(sysconf(_SC_AIO_PRIO_DELTA_MAX), AIO_PRIO_DELTA_MAX);
	v = sysconf(_SC_SEM_VALUE_MAX);
	ATF_CHECK_MSG(v >= _POSIX_SEM_VALUE_MAX, "_SC_SEM_VALUE_MAX %ld", v);
	/* SIGRTMIN to SIGRTMAX, both included */
	ATF_CHECK_EQ(sysconf(_SC_RTSIG_MAX), SIGRTMAX - SIGRTMIN + 1);
	ATF_CHECK(sysconf(_SC_RTSIG_MAX) >= _POSIX_RTSIG_MAX);
	/* sporadic server not provided: no replenishment limit */
	ATF_CHECK_EQ(sysconf(_SC_SS_REPL_MAX), -1);
	ATF_CHECK_EQ(errno, 0);
}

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

ATF_TC(small_stack);
ATF_TC_HEAD(small_stack, tc)
{
	atf_tc_set_md_var(tc, "descr", "sysconf() answers every name on a "
	    "thread whose stack is _SC_THREAD_STACK_MIN bytes, after malloc, "
	    "printf and a signal there");
}

static volatile sig_atomic_t small_stack_caught;

static void
small_stack_handler(int signo)
{

	small_stack_caught = signo;
}

static void *
query_all(void *arg)
{
	char buf[64];
	void *p;

	(void)arg;
	/* The first malloc sets up the allocator's thread state. */
	p = malloc(100);
	if (p == NULL)
		return NULL;
	free(p);
	(void)snprintf(buf, sizeof(buf), "%g %Lg", 1.5, 2.5L);
	/* A signal delivered on the thread's own stack. */
	(void)raise(SIGUSR1);
	/* NetBSD's names, then the local range that starts at 3001. */
	for (int name = 0; name < 512; name++)
		(void)sysconf(name);
	for (int name = 3001; name < 3200; name++)
		(void)sysconf(name);
	return NULL;
}

ATF_TC_BODY(small_stack, tc)
{
	pthread_attr_t attr;
	pthread_t t;
	long min = sysconf(_SC_THREAD_STACK_MIN);

	ATF_REQUIRE(min > 0);
	ATF_REQUIRE(signal(SIGUSR1, small_stack_handler) != SIG_ERR);
	ATF_REQUIRE_EQ(pthread_attr_init(&attr), 0);
	ATF_REQUIRE_EQ(pthread_attr_setstacksize(&attr, (size_t)min), 0);
	ATF_REQUIRE_EQ(pthread_create(&t, &attr, query_all, NULL), 0);
	ATF_REQUIRE_EQ(pthread_join(t, NULL), 0);
	ATF_CHECK_EQ(small_stack_caught, SIGUSR1);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, posix_options);
	ATF_TP_ADD_TC(tp, runtime_options);
	ATF_TP_ADD_TC(tp, limits);
	ATF_TP_ADD_TC(tp, environments);
	ATF_TP_ADD_TC(tp, confstr_size);
	ATF_TP_ADD_TC(tp, small_stack);

	return atf_no_error();
}
