# $NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
#
# SPDX-License-Identifier: BSD-2-Clause
#
# Profiling a program with threads: every call is counted, whichever
# thread makes it, and threads can come and go.

THREADS=8
ROUNDS=20
CALLS=20000

# profile [flags]
profile()
{
	cat > prog.c <<-'END'
	#include <err.h>
	#include <pthread.h>
	#include <stdio.h>
	#include <stdlib.h>

	__attribute__((__noipa__)) static double
	counted(double a, int b, double c)
	{

		return a + b * c;
	}

	static void *
	run(void *arg)
	{
		double sum = 0;
		int i;

		for (i = 0; i < CALLS; i++)
			sum = counted(sum, 2, 0.5);
		/* The first use of malloc in the thread. */
		free(malloc(10000));
		return sum == CALLS ? NULL : arg;
	}

	int
	main(void)
	{
		pthread_t t[THREADS];
		void *ret;
		int e, i, r;

		for (r = 0; r < ROUNDS; r++) {
			for (i = 0; i < THREADS; i++) {
				e = pthread_create(&t[i], NULL, run, t);
				if (e)
					errc(1, e, "pthread_create");
			}
			for (i = 0; i < THREADS; i++) {
				e = pthread_join(t[i], &ret);
				if (e)
					errc(1, e, "pthread_join");
				if (ret != NULL)
					errx(1, "wrong sum");
			}
		}
		printf("ok\n");
		return 0;
	}
	END
	atf_check -o ignore -e ignore cc "$@" -O1 -pg -DCALLS=$CALLS \
	    -DTHREADS=$THREADS -DROUNDS=$ROUNDS -o prog prog.c -pthread
	atf_check -o inline:"ok\n" ./prog
	atf_check -o save:profile -e ignore gprof -b -p prog gmon.out
	cat profile
	atf_check -o inline:"$((THREADS * ROUNDS * CALLS))\n" \
	    awk '$NF == "counted" { print $4 }' profile
}

atf_test_case threads
threads_head()
{
	atf_set descr "all calls of all threads are counted"
	atf_set require.progs "cc gprof"
	atf_set timeout 60
}
threads_body()
{
	profile
}

atf_test_case threads_32
threads_32_head()
{
	atf_set descr "the same in a 32-bit program"
	atf_set require.progs "cc gprof"
	atf_set timeout 60
}
threads_32_body()
{
	if ! cc -dM -E - < /dev/null | grep -q _LP64; then
		atf_skip "not a 64-bit system"
	fi
	if ! cc -m32 -dM -E - < /dev/null > def32 2> /dev/null ||
	    grep -q _LP64 def32; then
		atf_skip "cc -m32 not supported"
	fi
	profile -m32
}

atf_init_test_cases()
{
	atf_add_test_case threads
	atf_add_test_case threads_32
}
