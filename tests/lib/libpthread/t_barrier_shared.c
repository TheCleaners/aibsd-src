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
 * Process-shared barriers.
 */

#include <sys/cdefs.h>

#include <sys/mman.h>
#include <sys/wait.h>

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

#include <atf-c.h>

#include "h_common.h"

static void
barrier_init(pthread_barrier_t *b, int pshared, unsigned int count)
{
	pthread_barrierattr_t ba;

	PTHREAD_REQUIRE(pthread_barrierattr_init(&ba));
	PTHREAD_REQUIRE(pthread_barrierattr_setpshared(&ba, pshared));
	PTHREAD_REQUIRE(pthread_barrier_init(b, &ba, count));
	PTHREAD_REQUIRE(pthread_barrierattr_destroy(&ba));
}

static void *
shared_map(size_t size)
{
	void *p;

	p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON,
	    -1, 0);
	ATF_REQUIRE(p != MAP_FAILED);
	return p;
}

ATF_TC(attributes);
ATF_TC_HEAD(attributes, tc)
{
	atf_tc_set_md_var(tc, "descr", "barrier process-shared attribute");
}
ATF_TC_BODY(attributes, tc)
{
	pthread_barrierattr_t ba;
	int v;

	PTHREAD_REQUIRE(pthread_barrierattr_init(&ba));
	PTHREAD_REQUIRE(pthread_barrierattr_getpshared(&ba, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_PRIVATE);
	PTHREAD_REQUIRE(pthread_barrierattr_setpshared(&ba,
	    PTHREAD_PROCESS_SHARED));
	PTHREAD_REQUIRE(pthread_barrierattr_getpshared(&ba, &v));
	ATF_CHECK_EQ(v, PTHREAD_PROCESS_SHARED);
	ATF_CHECK_EQ(pthread_barrierattr_setpshared(&ba, 7), EINVAL);
	PTHREAD_REQUIRE(pthread_barrierattr_destroy(&ba));
}

/*
 * Four processes pass the barrier 2000 times.  After each pass no
 * process may be behind, and exactly one process per pass is the
 * serial one.
 */
struct rounds {
	pthread_barrier_t b;
	volatile int	round[4];
	volatile int	serial;
	volatile int	bad;
};

ATF_TC(pshared_rounds);
ATF_TC_HEAD(pshared_rounds, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "a shared barrier holds four processes together");
	atf_tc_set_md_var(tc, "timeout", "120");
}
ATF_TC_BODY(pshared_rounds, tc)
{
	enum { NPROC = 4, ROUNDS = 2000 };
	struct rounds *sh = shared_map(sizeof(*sh));
	pid_t pid[NPROC];
	int i, j, k, error, status;

	barrier_init(&sh->b, PTHREAD_PROCESS_SHARED, NPROC);
	for (i = 0; i < NPROC; i++) {
		ATF_REQUIRE((pid[i] = fork()) != -1);
		if (pid[i] != 0)
			continue;
		for (j = 1; j <= ROUNDS; j++) {
			sh->round[i] = j;
			error = pthread_barrier_wait(&sh->b);
			if (error == PTHREAD_BARRIER_SERIAL_THREAD)
				__atomic_fetch_add(&sh->serial, 1,
				    __ATOMIC_SEQ_CST);
			else if (error != 0)
				_exit(1);
			for (k = 0; k < NPROC; k++)
				if (sh->round[k] < j)
					sh->bad = 1;
		}
		_exit(0);
	}
	for (i = 0; i < NPROC; i++) {
		ATF_REQUIRE_EQ(waitpid(pid[i], &status, 0), pid[i]);
		ATF_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	}
	ATF_CHECK_EQ(sh->bad, 0);
	ATF_CHECK_EQ(sh->serial, ROUNDS);
	PTHREAD_REQUIRE(pthread_barrier_destroy(&sh->b));
}

/*
 * The serial thread destroys and unmaps the barrier as soon as it
 * returns; the other waiters must not touch it afterwards.
 */
enum { NTHR = 6 };
static pthread_barrier_t *volatile du_b;

static void *
du_wait(void *arg)
{
	pthread_barrier_t *b = arg;
	int error;

	error = pthread_barrier_wait(b);
	if (error == PTHREAD_BARRIER_SERIAL_THREAD) {
		PTHREAD_REQUIRE(pthread_barrier_destroy(b));
		ATF_REQUIRE(munmap(b, sizeof(*b)) == 0);
	} else {
		PTHREAD_REQUIRE(error);
	}
	return NULL;
}

ATF_TC(pshared_destroy_unmap);
ATF_TC_HEAD(pshared_destroy_unmap, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "destroying and unmapping a shared barrier right after it opens");
	atf_tc_set_md_var(tc, "timeout", "60");
}
ATF_TC_BODY(pshared_destroy_unmap, tc)
{
	pthread_t t[NTHR];
	pthread_barrier_t *b;
	int i, n;

	for (n = 0; n < 300; n++) {
		b = shared_map(sizeof(*b));
		barrier_init(b, PTHREAD_PROCESS_SHARED, NTHR);
		for (i = 0; i < NTHR; i++)
			PTHREAD_REQUIRE(pthread_create(&t[i], NULL, du_wait,
			    b));
		for (i = 0; i < NTHR; i++)
			PTHREAD_REQUIRE(pthread_join(t[i], NULL));
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, attributes);
	ATF_TP_ADD_TC(tp, pshared_rounds);
	ATF_TP_ADD_TC(tp, pshared_destroy_unmap);

	return atf_no_error();
}
