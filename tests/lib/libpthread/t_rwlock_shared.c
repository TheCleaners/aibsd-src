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
 * Process-shared rwlocks, pthread_rwlock_clockrdlock() and
 * pthread_rwlock_clockwrlock().
 */

#include <sys/cdefs.h>

#include <sys/mman.h>
#include <sys/time.h>
#include <sys/wait.h>

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include <atf-c.h>

#include "h_common.h"

struct shared {
	pthread_rwlock_t rw;
	volatile long	counter;
	volatile int	readers_in;
	volatile int	writers_in;
	volatile int	bad;
	volatile int	state;
};

static struct shared *
shared_alloc(void)
{
	struct shared *sh;

	sh = mmap(NULL, sizeof(*sh), PROT_READ | PROT_WRITE,
	    MAP_SHARED | MAP_ANON, -1, 0);
	ATF_REQUIRE(sh != MAP_FAILED);
	return sh;
}

static void
rwlock_init(pthread_rwlock_t *rw, int pshared)
{
	pthread_rwlockattr_t ra;

	PTHREAD_REQUIRE(pthread_rwlockattr_init(&ra));
	PTHREAD_REQUIRE(pthread_rwlockattr_setpshared(&ra, pshared));
	PTHREAD_REQUIRE(pthread_rwlock_init(rw, &ra));
	PTHREAD_REQUIRE(pthread_rwlockattr_destroy(&ra));
}

static void
wait_child(pid_t pid)
{
	int status;

	ATF_REQUIRE_EQ(waitpid(pid, &status, 0), pid);
	ATF_REQUIRE_MSG(WIFEXITED(status) && WEXITSTATUS(status) == 0,
	    "child status 0x%x", status);
}

static void
wait_state(struct shared *sh, int value)
{

	while (sh->state != value)
		usleep(1000);
}

static struct timespec
deadline_in(clockid_t clock, long ms)
{
	struct timespec ts;

	ATF_REQUIRE(clock_gettime(clock, &ts) == 0);
	ts.tv_sec += ms / 1000;
	ts.tv_nsec += (ms % 1000) * 1000000L;
	if (ts.tv_nsec >= 1000000000L) {
		ts.tv_sec++;
		ts.tv_nsec -= 1000000000L;
	}
	return ts;
}

ATF_TC(attributes);
ATF_TC_HEAD(attributes, tc)
{
	atf_tc_set_md_var(tc, "descr", "rwlock process-shared attribute");
}
ATF_TC_BODY(attributes, tc)
{
	pthread_rwlockattr_t ra;
	int v;

	PTHREAD_REQUIRE(pthread_rwlockattr_init(&ra));
	PTHREAD_REQUIRE(pthread_rwlockattr_getpshared(&ra, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_PRIVATE);
	PTHREAD_REQUIRE(pthread_rwlockattr_setpshared(&ra,
	    PTHREAD_PROCESS_SHARED));
	PTHREAD_REQUIRE(pthread_rwlockattr_getpshared(&ra, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_SHARED);
	ATF_CHECK_EQ(pthread_rwlockattr_setpshared(&ra, 7), EINVAL);
	PTHREAD_REQUIRE(pthread_rwlockattr_setpshared(&ra,
	    PTHREAD_PROCESS_PRIVATE));
	PTHREAD_REQUIRE(pthread_rwlockattr_getpshared(&ra, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_PRIVATE);
	PTHREAD_REQUIRE(pthread_rwlockattr_destroy(&ra));
}

/*
 * Four processes mix reads and writes; no reader ever sees a writer
 * inside, no writer sees anybody else, and no write is lost.
 */
static void
mix(struct shared *sh, int seed, int rounds)
{
	int i;

	for (i = 0; i < rounds; i++) {
		if (((i * 7 + seed) % 4) == 0) {
			PTHREAD_REQUIRE(pthread_rwlock_wrlock(&sh->rw));
			if (sh->writers_in++ != 0 || sh->readers_in != 0)
				sh->bad = 1;
			sh->counter++;
			sh->writers_in--;
		} else {
			PTHREAD_REQUIRE(pthread_rwlock_rdlock(&sh->rw));
			__atomic_fetch_add(&sh->readers_in, 1,
			    __ATOMIC_SEQ_CST);
			if (sh->writers_in != 0)
				sh->bad = 1;
			__atomic_fetch_sub(&sh->readers_in, 1,
			    __ATOMIC_SEQ_CST);
		}
		PTHREAD_REQUIRE(pthread_rwlock_unlock(&sh->rw));
	}
}

ATF_TC(pshared_exclusion);
ATF_TC_HEAD(pshared_exclusion, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "readers and writers in four processes exclude each other");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(pshared_exclusion, tc)
{
	enum { NPROC = 4, ROUNDS = 40000 };
	struct shared *sh = shared_alloc();
	pid_t pid[NPROC];
	long writes = 0;
	int i, j;

	rwlock_init(&sh->rw, PTHREAD_PROCESS_SHARED);
	for (i = 0; i < NPROC; i++) {
		ATF_REQUIRE((pid[i] = fork()) != -1);
		if (pid[i] == 0) {
			mix(sh, i, ROUNDS);
			_exit(0);
		}
	}
	for (i = 0; i < NPROC; i++)
		wait_child(pid[i]);
	for (i = 0; i < NPROC; i++)
		for (j = 0; j < ROUNDS; j++)
			writes += ((j * 7 + i) % 4) == 0;
	ATF_CHECK_EQ(sh->bad, 0);
	ATF_CHECK_EQ(sh->counter, writes);
	PTHREAD_REQUIRE(pthread_rwlock_destroy(&sh->rw));
}

/*
 * Readers in two processes hold the lock together; a writer in a third
 * process waits for both, and while it waits new readers are refused.
 */
ATF_TC(pshared_writer_preferred);
ATF_TC_HEAD(pshared_writer_preferred, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "shared read locks, and a waiting writer blocks new readers");
	atf_tc_set_md_var(tc, "timeout", "60");
}
ATF_TC_BODY(pshared_writer_preferred, tc)
{
	struct shared *sh = shared_alloc();
	pid_t reader, writer;

	rwlock_init(&sh->rw, PTHREAD_PROCESS_SHARED);
	sh->state = 0;
	ATF_REQUIRE((reader = fork()) != -1);
	if (reader == 0) {
		if (pthread_rwlock_rdlock(&sh->rw) != 0)
			_exit(1);
		sh->state = 1;
		wait_state(sh, 3);
		_exit(pthread_rwlock_unlock(&sh->rw) != 0);
	}
	wait_state(sh, 1);
	PTHREAD_REQUIRE(pthread_rwlock_tryrdlock(&sh->rw));
	ATF_CHECK_EQ(pthread_rwlock_trywrlock(&sh->rw), EBUSY);

	ATF_REQUIRE((writer = fork()) != -1);
	if (writer == 0) {
		sh->state = 2;
		if (pthread_rwlock_wrlock(&sh->rw) != 0)
			_exit(1);
		sh->counter = 42;
		_exit(pthread_rwlock_unlock(&sh->rw) != 0);
	}
	wait_state(sh, 2);
	usleep(200000);		/* let the writer go to sleep */
	ATF_CHECK_EQ(pthread_rwlock_tryrdlock(&sh->rw), EBUSY);
	ATF_CHECK_EQ(sh->counter, 0);
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&sh->rw));
	sh->state = 3;
	wait_child(reader);
	wait_child(writer);
	ATF_CHECK_EQ(sh->counter, 42);
	PTHREAD_REQUIRE(pthread_rwlock_rdlock(&sh->rw));
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&sh->rw));
	PTHREAD_REQUIRE(pthread_rwlock_destroy(&sh->rw));
}

ATF_TC(pshared_errors);
ATF_TC_HEAD(pshared_errors, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "EPERM, EDEADLK, EBUSY and the held predicates, shared rwlock");
}
ATF_TC_BODY(pshared_errors, tc)
{
	pthread_rwlock_t rw;

	rwlock_init(&rw, PTHREAD_PROCESS_SHARED);
	ATF_CHECK_EQ(pthread_rwlock_unlock(&rw), EPERM);
	ATF_CHECK(!pthread_rwlock_held_np(&rw));

	PTHREAD_REQUIRE(pthread_rwlock_wrlock(&rw));
	ATF_CHECK(pthread_rwlock_wrheld_np(&rw));
	ATF_CHECK(pthread_rwlock_held_np(&rw));
	ATF_CHECK(!pthread_rwlock_rdheld_np(&rw));
	ATF_CHECK_EQ(pthread_rwlock_wrlock(&rw), EDEADLK);
	ATF_CHECK_EQ(pthread_rwlock_rdlock(&rw), EDEADLK);
	ATF_CHECK_EQ(pthread_rwlock_destroy(&rw), EBUSY);
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&rw));

	PTHREAD_REQUIRE(pthread_rwlock_rdlock(&rw));
	PTHREAD_REQUIRE(pthread_rwlock_rdlock(&rw));
	ATF_CHECK(pthread_rwlock_rdheld_np(&rw));
	ATF_CHECK(!pthread_rwlock_wrheld_np(&rw));
	ATF_CHECK_EQ(pthread_rwlock_trywrlock(&rw), EBUSY);
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&rw));
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&rw));
	ATF_CHECK_EQ(pthread_rwlock_unlock(&rw), EPERM);
	PTHREAD_REQUIRE(pthread_rwlock_destroy(&rw));
}

/* Clock variants time out on their clock, on both representations. */
struct holder {
	pthread_rwlock_t *rw;
	int		write;
	volatile int	held;
	volatile int	release;
};

static void *
hold(void *arg)
{
	struct holder *h = arg;

	if (h->write)
		PTHREAD_REQUIRE(pthread_rwlock_wrlock(h->rw));
	else
		PTHREAD_REQUIRE(pthread_rwlock_rdlock(h->rw));
	h->held = 1;
	while (!h->release)
		usleep(1000);
	PTHREAD_REQUIRE(pthread_rwlock_unlock(h->rw));
	return NULL;
}

static void
expect_timeout(int error, clockid_t clock, const struct timespec *dl)
{
	struct timespec now;

	ATF_CHECK_EQ(error, ETIMEDOUT);
	ATF_REQUIRE(clock_gettime(clock, &now) == 0);
	ATF_CHECK_MSG(timespeccmp(&now, dl, >=), "woke before the deadline");
}

static void
clock_case(int pshared)
{
	static const clockid_t clocks[] = { CLOCK_REALTIME, CLOCK_MONOTONIC };
	pthread_rwlock_t rw;
	struct holder h;
	struct timespec dl;
	pthread_t t;
	size_t i;

	rwlock_init(&rw, pshared);
	h.rw = &rw;
	h.write = 1;
	h.held = 0;
	h.release = 0;
	PTHREAD_REQUIRE(pthread_create(&t, NULL, hold, &h));
	while (!h.held)
		usleep(1000);
	for (i = 0; i < __arraycount(clocks); i++) {
		dl = deadline_in(clocks[i], 150);
		expect_timeout(pthread_rwlock_clockrdlock(&rw, clocks[i], &dl),
		    clocks[i], &dl);
		dl = deadline_in(clocks[i], 150);
		expect_timeout(pthread_rwlock_clockwrlock(&rw, clocks[i], &dl),
		    clocks[i], &dl);
	}
	dl = deadline_in(CLOCK_REALTIME, 150);
	expect_timeout(pthread_rwlock_timedrdlock(&rw, &dl), CLOCK_REALTIME,
	    &dl);
	dl = deadline_in(CLOCK_REALTIME, 150);
	expect_timeout(pthread_rwlock_timedwrlock(&rw, &dl), CLOCK_REALTIME,
	    &dl);
	ATF_CHECK_EQ(pthread_rwlock_clockrdlock(&rw,
	    CLOCK_PROCESS_CPUTIME_ID, &dl), EINVAL);
	ATF_CHECK_EQ(pthread_rwlock_clockwrlock(&rw,
	    CLOCK_THREAD_CPUTIME_ID, &dl), EINVAL);
	h.release = 1;
	PTHREAD_REQUIRE(pthread_join(t, NULL));

	/* Free: taken at once, whatever the deadline. */
	dl.tv_sec = 0;
	dl.tv_nsec = 0;
	PTHREAD_REQUIRE(pthread_rwlock_clockwrlock(&rw, CLOCK_MONOTONIC, &dl));
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&rw));
	PTHREAD_REQUIRE(pthread_rwlock_clockrdlock(&rw, CLOCK_REALTIME, &dl));
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&rw));
	PTHREAD_REQUIRE(pthread_rwlock_destroy(&rw));
}

ATF_TC(clocklock_private);
ATF_TC_HEAD(clocklock_private, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pthread_rwlock_clockrdlock/clockwrlock on a private rwlock");
}
ATF_TC_BODY(clocklock_private, tc)
{

	clock_case(PTHREAD_PROCESS_PRIVATE);
}

ATF_TC(clocklock_shared);
ATF_TC_HEAD(clocklock_shared, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "pthread_rwlock_clockrdlock/clockwrlock on a shared rwlock");
}
ATF_TC_BODY(clocklock_shared, tc)
{

	clock_case(PTHREAD_PROCESS_SHARED);
}

/*
 * A writer that gives up lets the readers it held back in: a reader
 * blocked behind a waiting writer gets the lock once that writer times
 * out, while the first reader still holds it.
 */
static pthread_rwlock_t gu_rw;
static volatile int gu_writer_error = -1, gu_reader_done;

static void *
gu_writer(void *arg)
{
	struct timespec dl = deadline_in(CLOCK_MONOTONIC, 400);

	gu_writer_error = pthread_rwlock_clockwrlock(&gu_rw, CLOCK_MONOTONIC,
	    &dl);
	return NULL;
}

static void *
gu_reader(void *arg)
{

	PTHREAD_REQUIRE(pthread_rwlock_rdlock(&gu_rw));
	gu_reader_done = 1;
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&gu_rw));
	return NULL;
}

ATF_TC(pshared_writer_gives_up);
ATF_TC_HEAD(pshared_writer_gives_up, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "readers held back by a writer proceed when it times out");
	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(pshared_writer_gives_up, tc)
{
	pthread_t w, r;
	int i;

	rwlock_init(&gu_rw, PTHREAD_PROCESS_SHARED);
	PTHREAD_REQUIRE(pthread_rwlock_rdlock(&gu_rw));
	PTHREAD_REQUIRE(pthread_create(&w, NULL, gu_writer, NULL));
	usleep(100000);
	PTHREAD_REQUIRE(pthread_create(&r, NULL, gu_reader, NULL));
	PTHREAD_REQUIRE(pthread_join(w, NULL));
	ATF_CHECK_EQ(gu_writer_error, ETIMEDOUT);
	for (i = 0; i < 5000 && !gu_reader_done; i++)
		usleep(1000);
	ATF_CHECK_MSG(gu_reader_done, "reader still blocked");
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&gu_rw));
	PTHREAD_REQUIRE(pthread_join(r, NULL));
	PTHREAD_REQUIRE(pthread_rwlock_destroy(&gu_rw));
}

/*
 * No wakeup is lost.  In each round two writers and two readers take the
 * lock a few times each; nobody holds it for long, so a thread that
 * cannot get it within STUCK_MS sleeps on a free lock.  The rounds are
 * short because any later unlock wakes the sleeper and hides the loss.
 */
enum { LW_THREADS = 4, LW_ROUNDS = 20000, LW_LOCKS = 20, STUCK_MS = 10000 };

static struct {
	pthread_rwlock_t rw;
	unsigned int	round;
	unsigned int	ready;
	unsigned int	stuck;
} lw;

static void
lw_meet(unsigned int round)
{

	if (__atomic_add_fetch(&lw.ready, 1, __ATOMIC_ACQ_REL) == LW_THREADS) {
		__atomic_store_n(&lw.ready, 0, __ATOMIC_RELAXED);
		__atomic_store_n(&lw.round, round + 1, __ATOMIC_RELEASE);
		return;
	}
	for (unsigned int n = 0;
	    __atomic_load_n(&lw.round, __ATOMIC_ACQUIRE) == round; n++)
		if (n > 1000)
			sched_yield();
}

static int
lw_lock(unsigned int me)
{
	struct timespec dl = deadline_in(CLOCK_MONOTONIC, STUCK_MS);
	int error;

	if (me % 2 == 0)
		error = pthread_rwlock_clockwrlock(&lw.rw, CLOCK_MONOTONIC,
		    &dl);
	else
		error = pthread_rwlock_clockrdlock(&lw.rw, CLOCK_MONOTONIC,
		    &dl);
	return error != 0 ? error : pthread_rwlock_unlock(&lw.rw);
}

static void *
lw_thread(void *arg)
{
	const unsigned int me = (unsigned int)(uintptr_t)arg;
	unsigned int i, n;

	for (i = 0; i < LW_ROUNDS; i++) {
		lw_meet(2 * i);
		for (n = 0; n < LW_LOCKS; n++) {
			/* Vary who comes late. */
			for (volatile unsigned int d = (i + n) * (me + 3) % 64;
			    d > 0; d--)
				continue;
			if (lw_lock(me) != 0) {
				__atomic_store_n(&lw.stuck, i + 1,
				    __ATOMIC_RELAXED);
				break;
			}
		}
		/* All see the same answer here, and stop together. */
		lw_meet(2 * i + 1);
		if (__atomic_load_n(&lw.stuck, __ATOMIC_RELAXED) != 0)
			break;
	}
	return NULL;
}

ATF_TC(pshared_lost_wakeup);
ATF_TC_HEAD(pshared_lost_wakeup, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "nobody sleeps on a shared rwlock that is free");
	atf_tc_set_md_var(tc, "timeout", "300");
}
ATF_TC_BODY(pshared_lost_wakeup, tc)
{
	pthread_t t[LW_THREADS];
	size_t i;

	rwlock_init(&lw.rw, PTHREAD_PROCESS_SHARED);
	for (i = 0; i < LW_THREADS; i++)
		PTHREAD_REQUIRE(pthread_create(&t[i], NULL, lw_thread,
		    (void *)i));
	for (i = 0; i < LW_THREADS; i++)
		PTHREAD_REQUIRE(pthread_join(t[i], NULL));
	ATF_CHECK_MSG(lw.stuck == 0, "a thread slept on a free lock in round "
	    "%u", lw.stuck - 1);
	PTHREAD_REQUIRE(pthread_rwlock_destroy(&lw.rw));
}

/*
 * The last user of a lock destroys and unmaps it as soon as it has
 * unlocked it; the unlock of the one before must not touch it any more.
 */
enum { UD_ROUNDS = 20000 };

struct ud {
	pthread_rwlock_t rw;
	int		users;
};

static struct ud *ud_page[UD_ROUNDS];

static void *
ud_thread(void *arg)
{
	struct ud *u;
	int i, left;

	for (i = 0; i < UD_ROUNDS; i++) {
		u = ud_page[i];
		PTHREAD_REQUIRE(pthread_rwlock_wrlock(&u->rw));
		left = --u->users;
		PTHREAD_REQUIRE(pthread_rwlock_unlock(&u->rw));
		if (left == 0) {
			PTHREAD_REQUIRE(pthread_rwlock_destroy(&u->rw));
			ATF_REQUIRE(munmap(u, sizeof(*u)) == 0);
		}
	}
	return NULL;
}

ATF_TC(pshared_unlock_destroy);
ATF_TC_HEAD(pshared_unlock_destroy, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a shared rwlock is destroyed and unmapped by its last user");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(pshared_unlock_destroy, tc)
{
	pthread_t t[2];
	int i;

	for (i = 0; i < UD_ROUNDS; i++) {
		ud_page[i] = mmap(NULL, sizeof(struct ud),
		    PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
		ATF_REQUIRE(ud_page[i] != MAP_FAILED);
		rwlock_init(&ud_page[i]->rw, PTHREAD_PROCESS_SHARED);
		ud_page[i]->users = 2;
	}
	for (i = 0; i < 2; i++)
		PTHREAD_REQUIRE(pthread_create(&t[i], NULL, ud_thread, NULL));
	for (i = 0; i < 2; i++)
		PTHREAD_REQUIRE(pthread_join(t[i], NULL));
}

ATF_TC(pshared_invalid_time);
ATF_TC_HEAD(pshared_invalid_time, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a wait with nanoseconds out of range fails with EINVAL");
	atf_tc_set_md_var(tc, "timeout", "30");
}
ATF_TC_BODY(pshared_invalid_time, tc)
{
	static const long bad[] = { -1, 1000000000L };
	pthread_rwlock_t rw;
	struct timespec ts;
	size_t i;

	rwlock_init(&rw, PTHREAD_PROCESS_SHARED);
	PTHREAD_REQUIRE(pthread_rwlock_rdlock(&rw));
	for (i = 0; i < __arraycount(bad); i++) {
		ts = deadline_in(CLOCK_REALTIME, 1000);
		ts.tv_nsec = bad[i];
		ATF_CHECK_EQ(pthread_rwlock_timedwrlock(&rw, &ts), EINVAL);
	}
	/* The writer that gave up holds no reader back. */
	PTHREAD_REQUIRE(pthread_rwlock_tryrdlock(&rw));
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&rw));
	PTHREAD_REQUIRE(pthread_rwlock_unlock(&rw));
	PTHREAD_REQUIRE(pthread_rwlock_destroy(&rw));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, attributes);
	ATF_TP_ADD_TC(tp, pshared_exclusion);
	ATF_TP_ADD_TC(tp, pshared_writer_preferred);
	ATF_TP_ADD_TC(tp, pshared_errors);
	ATF_TP_ADD_TC(tp, clocklock_private);
	ATF_TP_ADD_TC(tp, clocklock_shared);
	ATF_TP_ADD_TC(tp, pshared_writer_gives_up);
	ATF_TP_ADD_TC(tp, pshared_lost_wakeup);
	ATF_TP_ADD_TC(tp, pshared_unlock_destroy);
	ATF_TP_ADD_TC(tp, pshared_invalid_time);

	return atf_no_error();
}
