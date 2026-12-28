/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <atf-c.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>

#include "h_common.h"

ATF_TC(deleted);
ATF_TC_HEAD(deleted, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "A key that was deleted is EINVAL, and does not end the program");
}
ATF_TC_BODY(deleted, tc)
{
	pthread_key_t key;
	int x;

	PTHREAD_REQUIRE(pthread_key_create(&key, NULL));
	PTHREAD_REQUIRE(pthread_setspecific(key, &x));
	ATF_CHECK_EQ(pthread_getspecific(key), &x);
	PTHREAD_REQUIRE(pthread_key_delete(key));

	ATF_CHECK_EQ(pthread_setspecific(key, &x), EINVAL);
	ATF_CHECK_EQ(pthread_setspecific(key, NULL), EINVAL);
	ATF_CHECK_EQ(pthread_key_delete(key), EINVAL);
	ATF_CHECK_EQ(pthread_setspecific((pthread_key_t)-1, &x), EINVAL);
	ATF_CHECK_EQ(pthread_key_delete((pthread_key_t)-1), EINVAL);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, deleted);
	return atf_no_error();
}
