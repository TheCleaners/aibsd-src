/*	$NetBSD$	*/

/*
 * Copyright (c) 2027 The aiBSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A signal sent while the kernel has no memory for its siginfo.  The
 * allocation is made to fail with fault(4), so these need a kernel with
 * "options FAULT" and are skipped on others.
 *
 * The injector cannot fail the first allocation it counts, so each test
 * sends two signals and fails the second.  It counts every allocation
 * that may fail, also those of a page fault or of an interrupt taken
 * meanwhile, which then fails one of the signals too early.  So each
 * round shows that the first signal was not touched, or is done again.
 */

#include <sys/types.h>
#include <sys/fault.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <atf-c.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int faultfd;

static void
fault_device(void)
{
	devmajor_t major;

	major = getdevmajor("fault", S_IFCHR);
	if (major == NODEVMAJOR)
		atf_tc_skip("kernel without options FAULT");
	ATF_REQUIRE(mknod("fault", S_IFCHR | 0600, makedev(major, 0)) == 0);
	faultfd = open("fault", O_RDWR);
	if (faultfd == -1 && errno == ENXIO)
		atf_tc_skip("kernel without options FAULT");
	ATF_REQUIRE_MSG(faultfd != -1, "fault: %s", strerror(errno));
}

/*
 * Fail the second allocation this LWP makes from now on.  First wire
 * the memory, write the stack again after any fork and bind the calls
 * made while armed, with signal 0, which is checked and not sent.
 */
static void
fail_second(void)
{
	const union sigval value = { .sival_int = 0 };
	struct fault_ioc_getinfo info = { .scope = FAULT_SCOPE_LWP };
	struct fault_ioc_enable args = {
		.scope = FAULT_SCOPE_LWP,
		.mode = FAULT_MODE_NTH_ONESHOT,
		.nth = 2,
	};
	volatile char stack[16 * 1024];
	size_t i;

	ATF_REQUIRE(mlockall(MCL_CURRENT | MCL_FUTURE) == 0);
	for (i = 0; i < sizeof(stack); i += 512)
		stack[i] = 0;
	ATF_REQUIRE(kill(getpid(), 0) == 0);
	ATF_REQUIRE(sigqueue(getpid(), 0, value) == 0);
	(void)ioctl(faultfd, FAULT_IOC_GETINFO, &info);

	ATF_REQUIRE(ioctl(faultfd, FAULT_IOC_ENABLE, &args) == 0);
}

/* Stop failing: whether an allocation failed. */
static bool
disarm(void)
{
	struct fault_ioc_getinfo info = { .scope = FAULT_SCOPE_LWP };
	struct fault_ioc_disable args = { .scope = FAULT_SCOPE_LWP };

	ATF_REQUIRE(ioctl(faultfd, FAULT_IOC_GETINFO, &info) == 0);
	ATF_REQUIRE(ioctl(faultfd, FAULT_IOC_DISABLE, &args) == 0);
	return info.nfaults == 1;
}

static void
block(int first, int second)
{
	sigset_t set;

	ATF_REQUIRE(sigemptyset(&set) == 0);
	ATF_REQUIRE(sigaddset(&set, first) == 0);
	ATF_REQUIRE(sigaddset(&set, second) == 0);
	ATF_REQUIRE(sigprocmask(SIG_BLOCK, &set, NULL) == 0);
}

enum taken { NOT_PENDING, BARE, FROM_US };

/* Take a signal if it is pending, and say what came with it. */
static enum taken
take(int signo)
{
	sigset_t set;
	siginfo_t si;

	ATF_REQUIRE(sigpending(&set) == 0);
	if (sigismember(&set, signo) != 1)
		return NOT_PENDING;
	ATF_REQUIRE(sigemptyset(&set) == 0);
	ATF_REQUIRE(sigaddset(&set, signo) == 0);
	ATF_REQUIRE_EQ(sigwaitinfo(&set, &si), signo);
	ATF_REQUIRE_EQ(si.si_signo, signo);
	return si.si_pid == getpid() ? FROM_US : BARE;
}

/* A child that waits to be killed. */
static pid_t
sleeper(void)
{
	pid_t pid;

	pid = fork();
	ATF_REQUIRE(pid != -1);
	if (pid == 0) {
		for (;;)
			(void)pause();
	}
	return pid;
}

static void
require_killed(pid_t pid)
{
	int i, status;
	pid_t w;

	for (i = 0; i < 500; i++) {
		w = waitpid(pid, &status, WNOHANG);
		ATF_REQUIRE(w != -1);
		if (w == pid)
			break;
		(void)usleep(10000);
	}
	if (i == 500) {
		(void)kill(pid, SIGKILL);
		atf_tc_fail("SIGKILL was lost: the child still runs");
	}
	ATF_REQUIRE(WIFSIGNALED(status));
	ATF_REQUIRE_EQ(WTERMSIG(status), SIGKILL);
}

#define	ROUNDS	100

ATF_TC(kill_arrives);
ATF_TC_HEAD(kill_arrives, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a signal from kill(2) becomes pending without its siginfo");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(kill_arrives, tc)
{
	enum taken first, second;
	int i, r1, r2;
	bool failed;

	fault_device();
	block(SIGUSR1, SIGUSR2);
	for (i = 0; i < ROUNDS; i++) {
		fail_second();
		r1 = kill(getpid(), SIGUSR1);
		r2 = kill(getpid(), SIGUSR2);
		failed = disarm();
		ATF_REQUIRE(r1 == 0);
		ATF_REQUIRE(r2 == 0);
		first = take(SIGUSR1);
		second = take(SIGUSR2);
		if (!failed || first != FROM_US)
			continue;
		ATF_REQUIRE_MSG(second != NOT_PENDING, "SIGUSR2 was lost");
		if (second == BARE)
			return;
	}
	atf_tc_fail("the second allocation was never the signal's");
}

ATF_TC(sigqueue_refused);
ATF_TC_HEAD(sigqueue_refused, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "sigqueue(2) fails with EAGAIN and leaves nothing pending");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(sigqueue_refused, tc)
{
	const union sigval value = { .sival_int = 1 };
	enum taken first, second;
	int i, r1, r2, error;
	bool failed;

	fault_device();
	block(SIGRTMIN, SIGRTMIN + 1);
	for (i = 0; i < ROUNDS; i++) {
		fail_second();
		r1 = sigqueue(getpid(), SIGRTMIN, value);
		r2 = sigqueue(getpid(), SIGRTMIN + 1, value);
		error = errno;
		failed = disarm();
		first = take(SIGRTMIN);
		second = take(SIGRTMIN + 1);
		if (!failed || r1 != 0 || first != FROM_US)
			continue;
		if (r2 == 0) {
			/* Pending: something else was failed. */
			ATF_REQUIRE_MSG(second != NOT_PENDING,
			    "the signal was reported sent and was lost");
			continue;
		}
		ATF_CHECK_EQ(error, EAGAIN);
		ATF_CHECK_EQ(second, NOT_PENDING);
		return;
	}
	atf_tc_fail("the second allocation was never the signal's");
}

/*
 * SIGKILL in the second place, in round after round: only a round where
 * something else was failed can pass without the signal being sent
 * without its siginfo.
 */
static void
sigkill(bool queued)
{
	const union sigval value = { .sival_int = 1 };
	enum taken first;
	pid_t pid;
	int i, done, r1, r2;
	bool failed;

	fault_device();
	block(SIGUSR1, SIGUSR2);
	for (i = done = 0; i < ROUNDS && done < 20; i++) {
		pid = sleeper();
		fail_second();
		r1 = kill(getpid(), SIGUSR1);
		r2 = queued ? sigqueue(pid, SIGKILL, value) :
		    kill(pid, SIGKILL);
		failed = disarm();
		ATF_REQUIRE(r1 == 0);
		ATF_REQUIRE(r2 == 0);
		first = take(SIGUSR1);
		if (failed && first == FROM_US) {
			require_killed(pid);
			done++;
		} else {
			/* The round does not count. */
			(void)kill(pid, SIGKILL);
			require_killed(pid);
		}
	}
	ATF_REQUIRE_EQ_MSG(done, 20, "%d rounds failed an allocation", done);
}

ATF_TC(sigkill_kill);
ATF_TC_HEAD(sigkill_kill, tc)
{
	atf_tc_set_md_var(tc, "descr", "SIGKILL from kill(2) is not lost");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(sigkill_kill, tc)
{

	sigkill(false);
}

ATF_TC(sigkill_sigqueue);
ATF_TC_HEAD(sigkill_sigqueue, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "SIGKILL from sigqueue(2) cannot be refused and is not lost");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(sigkill_sigqueue, tc)
{

	sigkill(true);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, kill_arrives);
	ATF_TP_ADD_TC(tp, sigqueue_refused);
	ATF_TP_ADD_TC(tp, sigkill_kill);
	ATF_TP_ADD_TC(tp, sigkill_sigqueue);
	return atf_no_error();
}
