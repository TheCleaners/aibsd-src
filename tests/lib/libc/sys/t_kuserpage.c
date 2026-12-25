/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The page that the kernel shares with programs, <sys/kuserpage.h>, and
 * the clocks that libc computes from it.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/kuserpage.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <dlfcn.h>
#include <elf.h>
#include <errno.h>
#include <link_elf.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "h_macros.h"
#include "../../libpthread/h_common.h"

#define	NS	1000000000LL

static const volatile struct kuserpage *
kuserpage(void)
{
	const AuxInfo *aux;

	if ((aux = _dlauxinfo()) == NULL)
		atf_tc_fail("no auxiliary vector");
	for (; aux->a_type != AT_NULL; aux++) {
		if (aux->a_type == AT_KUSERPAGE)
			return (const void *)(uintptr_t)aux->a_v;
	}
	atf_tc_skip("the kernel shares no page with this program");
}

/* The system call, whatever libc does. */
static int64_t
kernel_clock(clockid_t clock)
{
	struct timespec ts;

	if (syscall(SYS___clock_gettime50, clock, &ts) == -1)
		abort();
	return ts.tv_sec * NS + ts.tv_nsec;
}

static int64_t
libc_clock(clockid_t clock)
{
	struct timespec ts;

	if (clock_gettime(clock, &ts) == -1)
		abort();
	return ts.tv_sec * NS + ts.tv_nsec;
}

ATF_TC(page);
ATF_TC_HEAD(page, tc)
{
	atf_tc_set_md_var(tc, "descr", "The page is there, and read only");
}
ATF_TC_BODY(page, tc)
{
	const volatile struct kuserpage *kup = kuserpage();
	void *va = __UNCONST(__UNVOLATILE(kup));
	int status;
	pid_t pid;

	ATF_CHECK_EQ_MSG(kup->kup_version, KUP_VERSION, "version %u",
	    kup->kup_version);
	ATF_CHECK_EQ((uintptr_t)va % sysconf(_SC_PAGESIZE), 0);
	ATF_CHECK_ERRNO(EACCES, mprotect(va, sysconf(_SC_PAGESIZE),
	    PROT_READ | PROT_WRITE) == -1);
	ATF_CHECK_ERRNO(EACCES, mprotect(va, sysconf(_SC_PAGESIZE),
	    PROT_READ | PROT_EXEC) == -1);

	/* A child has it too, and can't write either. */
	RL(pid = fork());
	if (pid == 0) {
		if (kup->kup_version != KUP_VERSION)
			_exit(1);
		(void)signal(SIGSEGV, SIG_DFL);
		*(volatile uint32_t *)va = 0;
		_exit(2);
	}
	RL(waitpid(pid, &status, 0));
	ATF_CHECK_MSG(WIFSIGNALED(status) && WTERMSIG(status) == SIGSEGV,
	    "status %#x", status);
	ATF_CHECK_EQ(kup->kup_version, KUP_VERSION);
}

ATF_TC(agree);
ATF_TC_HEAD(agree, tc)
{
	atf_tc_set_md_var(tc, "descr", "The library's clocks agree with the "
	    "kernel's");
}
ATF_TC_BODY(agree, tc)
{
	static const clockid_t clocks[] = { CLOCK_REALTIME, CLOCK_MONOTONIC };
	struct timeval tv;
	int64_t a, b, c;

	for (size_t i = 0; i < __arraycount(clocks); i++) {
		for (int n = 0; n < 200000; n++) {
			a = kernel_clock(clocks[i]);
			b = libc_clock(clocks[i]);
			c = kernel_clock(clocks[i]);
			ATF_REQUIRE_MSG(a <= b && b <= c, "clock %d: %jd is "
			    "not between %jd and %jd", (int)clocks[i],
			    (intmax_t)b, (intmax_t)a, (intmax_t)c);
		}
	}
	for (int n = 0; n < 100000; n++) {
		a = kernel_clock(CLOCK_REALTIME) / 1000;
		RL(gettimeofday(&tv, NULL));
		b = tv.tv_sec * 1000000LL + tv.tv_usec;
		c = kernel_clock(CLOCK_REALTIME) / 1000;
		ATF_REQUIRE_MSG(a <= b && b <= c, "gettimeofday: %jd is not "
		    "between %jd and %jd", (intmax_t)b, (intmax_t)a,
		    (intmax_t)c);
	}
}

/*
 * Threads on all CPUs, half of which make system calls: nobody sees a time
 * older than one that somebody has seen before.
 */
static _Atomic int64_t latest, worst[2];	/* of the library, the kernel */
static atomic_bool stop;

static void *
clock_thread(void *arg)
{
	const bool kernel = arg != NULL;
	int64_t seen, now, back;

	while (!stop) {
		seen = latest;
		now = kernel ? kernel_clock(CLOCK_MONOTONIC) :
		    libc_clock(CLOCK_MONOTONIC);
		back = worst[kernel];
		while (seen - now > back &&
		    !atomic_compare_exchange_weak(&worst[kernel], &back,
		    seen - now))
			continue;
		seen = latest;
		while (now > seen &&
		    !atomic_compare_exchange_weak(&latest, &seen, now))
			continue;
	}
	return NULL;
}

#define	MAXTHREADS	64
static pthread_t threads[MAXTHREADS];
static int nthreads;

static void
clocks_start(void)
{

	nthreads = (int)MAX(2, MIN(sysconf(_SC_NPROCESSORS_ONLN), MAXTHREADS));
	for (int i = 0; i < nthreads; i++) {
		PTHREAD_REQUIRE(pthread_create(&threads[i], NULL,
		    clock_thread, i % 2 != 0 ? &nthreads : NULL));
	}
}

static void
clocks_stop(void)
{

	stop = true;
	for (int i = 0; i < nthreads; i++)
		PTHREAD_REQUIRE(pthread_join(threads[i], NULL));
	ATF_CHECK_EQ_MSG(worst[0], 0, "the library's clock went back by "
	    "%jd ns", (intmax_t)worst[0]);
	ATF_CHECK_EQ_MSG(worst[1], 0, "the kernel's clock went back by "
	    "%jd ns", (intmax_t)worst[1]);
}

ATF_TC(threads);
ATF_TC_HEAD(threads, tc)
{
	atf_tc_set_md_var(tc, "descr", "The clock doesn't go back from one "
	    "thread to another");
}
ATF_TC_BODY(threads, tc)
{

	clocks_start();
	(void)sleep(5);
	clocks_stop();
}

/*
 * The same while the kernel changes to other time counters, which programs
 * can't read, and back.
 */
#define	HARDWARE	"kern.timecounter.hardware"
#define	SAVED		"timecounter"

ATF_TC_WITH_CLEANUP(timecounter);
ATF_TC_HEAD(timecounter, tc)
{
	atf_tc_set_md_var(tc, "descr", "The clock doesn't go back when the "
	    "time counter changes");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}
ATF_TC_BODY(timecounter, tc)
{
	char choice[1024], old[128], name[128], *p, *q;
	size_t len;
	FILE *fp;
	int changes = 0;

	len = sizeof(old);
	RL(sysctlbyname(HARDWARE, old, &len, NULL, 0));
	len = sizeof(choice);
	RL(sysctlbyname("kern.timecounter.choice", choice, &len, NULL, 0));
	ATF_REQUIRE((fp = fopen(SAVED, "w")) != NULL);
	(void)fputs(old, fp);
	ATF_REQUIRE(fclose(fp) == 0);

	clocks_start();
	for (int i = 0; i < 5; i++) {
		/* NAME(q=N, f=N Hz) NAME(...) ... */
		for (p = choice; (q = strchr(p, '(')) != NULL;) {
			(void)snprintf(name, sizeof(name), "%.*s",
			    (int)(q - p), p);
			if ((p = strchr(q, ')')) == NULL)
				break;
			p += strspn(p, ") ");
			if (strncmp(q, "(q=-", 4) == 0 ||
			    strcmp(name, old) == 0)
				continue;
			RL(sysctlbyname(HARDWARE, NULL, NULL, name,
			    strlen(name) + 1));
			(void)usleep(50000);
			RL(sysctlbyname(HARDWARE, NULL, NULL, old,
			    strlen(old) + 1));
			(void)usleep(50000);
			changes++;
		}
	}
	clocks_stop();
	if (changes == 0)
		atf_tc_skip("there is one time counter only");
}
ATF_TC_CLEANUP(timecounter, tc)
{
	char old[128];
	FILE *fp;

	if ((fp = fopen(SAVED, "r")) == NULL)
		return;
	if (fgets(old, sizeof(old), fp) != NULL)
		(void)sysctlbyname(HARDWARE, NULL, NULL, old, strlen(old) + 1);
	(void)fclose(fp);
}

/*
 * The same while programs lose the right to read the CPU's counter, and
 * get it back.
 */
#define	TSC_USER	"machdep.tsc_user_enable"

ATF_TC_WITH_CLEANUP(tsc_user);
ATF_TC_HEAD(tsc_user, tc)
{
	atf_tc_set_md_var(tc, "descr", "The clocks work when programs may "
	    "not read the time stamp counter");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}
ATF_TC_BODY(tsc_user, tc)
{
	size_t len;
	int old, val;

	len = sizeof(old);
	if (sysctlbyname(TSC_USER, &old, &len, NULL, 0) == -1)
		atf_tc_skip("no " TSC_USER);
	if (old == 0)
		atf_tc_skip(TSC_USER " is 0");

	clocks_start();
	for (int i = 0; i < 10; i++) {
		val = i & 1;
		RL(sysctlbyname(TSC_USER, NULL, NULL, &val, sizeof(val)));
		(void)usleep(50000);
		if (val == 0) {
			/* This would be a SIGSEGV. */
			(void)libc_clock(CLOCK_REALTIME);
			ATF_CHECK_EQ(kuserpage()->kup_clock.kc_counter,
			    KUP_COUNTER_NONE);
		}
	}
	clocks_stop();
}
ATF_TC_CLEANUP(tsc_user, tc)
{
	int val = 1;

	(void)sysctlbyname(TSC_USER, NULL, NULL, &val, sizeof(val));
}

/*
 * The time of day jumps for the library when it does for the kernel.
 */
ATF_TC(settime);
ATF_TC_HEAD(settime, tc)
{
	atf_tc_set_md_var(tc, "descr", "The library sees at once that "
	    "somebody set the clock");
	atf_tc_set_md_var(tc, "require.user", "root");
	atf_tc_set_md_var(tc, "is.exclusive", "true");
}
ATF_TC_BODY(settime, tc)
{
	struct timespec ts;
	int64_t up, now, off, bad = 0;

	for (int i = 0; i < 40; i++) {
		/* 100 s ahead, then back again */
		RL(clock_gettime(CLOCK_REALTIME, &ts));
		ts.tv_sec += i & 1 ? -100 : 100;
		off = kernel_clock(CLOCK_REALTIME) -
		    kernel_clock(CLOCK_MONOTONIC) + (i & 1 ? -100 : 100) * NS;
		RL(clock_settime(CLOCK_REALTIME, &ts));
		now = libc_clock(CLOCK_REALTIME);
		up = libc_clock(CLOCK_MONOTONIC);
		if (llabs(now - up - off) > NS)
			bad++;
	}
	ATF_CHECK_EQ_MSG(bad, 0, "%jd of 40 times wrong", (intmax_t)bad);
}

ATF_TC(entropy);
ATF_TC_HEAD(entropy, tc)
{
	atf_tc_set_md_var(tc, "descr", "The page has the entropy epoch");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(entropy, tc)
{
	const volatile struct kuserpage *kup = kuserpage();
	unsigned before, after, page, val = 1;
	size_t len;

	/* It may change at any time. */
	for (int i = 0; i < 100; i++) {
		len = sizeof(before);
		RL(sysctlbyname("kern.entropy.epoch", &before, &len, NULL, 0));
		page = kup->kup_entropy_epoch;
		len = sizeof(after);
		RL(sysctlbyname("kern.entropy.epoch", &after, &len, NULL, 0));
		if (before == after)
			ATF_REQUIRE_EQ_MSG(page, before, "%u, not %u", page,
			    before);
	}
	RL(sysctlbyname("kern.entropy.consolidate", NULL, NULL, &val,
	    sizeof(val)));
	len = sizeof(after);
	RL(sysctlbyname("kern.entropy.epoch", &after, &len, NULL, 0));
	ATF_CHECK_MSG(after != before, "still %u", after);
	ATF_CHECK_EQ_MSG(kup->kup_entropy_epoch, after, "%u, not %u",
	    kup->kup_entropy_epoch, after);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, page);
	ATF_TP_ADD_TC(tp, agree);
	ATF_TP_ADD_TC(tp, threads);
	ATF_TP_ADD_TC(tp, timecounter);
	ATF_TP_ADD_TC(tp, tsc_user);
	ATF_TP_ADD_TC(tp, settime);
	ATF_TP_ADD_TC(tp, entropy);

	return atf_no_error();
}
