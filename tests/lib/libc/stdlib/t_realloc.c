/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * realloc(p, 0) and reallocarray(p, n, 0): C23 leaves them undefined,
 * POSIX.1-2024 defines them.  Either a null pointer is returned with
 * errno EINVAL and the old object kept, or the old object is freed and
 * a pointer to a new object is returned.  libc does the latter.
 */

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

ATF_TC_WITHOUT_HEAD(realloc_zero);
ATF_TC_BODY(realloc_zero, tc)
{
	char *p, *q;

	p = malloc(16);
	ATF_REQUIRE(p != NULL);
	memset(p, 'x', 16);
	errno = 0;
	q = realloc(p, 0);
	if (q == NULL) {
		ATF_CHECK_EQ(errno, EINVAL);
		free(p);
	} else {
		/* p is freed; q is a new object of size 0 */
		free(q);
	}
	/* the libc choice: a new object, as before */
	p = malloc(1);
	ATF_REQUIRE(p != NULL);
	q = realloc(p, 0);
	ATF_CHECK(q != NULL);
	free(q);

	/* realloc(NULL, 0) is malloc(0) */
	q = realloc(NULL, 0);
	ATF_CHECK(q != NULL);
	free(q);
}

ATF_TC_WITHOUT_HEAD(reallocarray_zero);
ATF_TC_BODY(reallocarray_zero, tc)
{
	char *p, *q;

	p = malloc(16);
	ATF_REQUIRE(p != NULL);
	errno = 0;
	q = reallocarray(p, 0, 8);
	if (q == NULL) {
		ATF_CHECK_EQ(errno, EINVAL);
		free(p);
	} else
		free(q);

	p = malloc(16);
	ATF_REQUIRE(p != NULL);
	errno = 0;
	q = reallocarray(p, 8, 0);
	if (q == NULL) {
		ATF_CHECK_EQ(errno, EINVAL);
		free(p);
	} else
		free(q);

	/* overflow in the multiplication is ENOMEM, the object kept */
	p = malloc(16);
	ATF_REQUIRE(p != NULL);
	/*
	 * Through a volatile pointer: a compiler may drop an allocation
	 * whose result is only compared with NULL, and then libc is
	 * never asked.
	 */
	void *(*volatile ra)(void *, size_t, size_t) = reallocarray;
	errno = 0;
	ATF_CHECK(ra(p, SIZE_MAX / 2, 4) == NULL);
	ATF_CHECK_EQ(errno, ENOMEM);
	free(p);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, realloc_zero);
	ATF_TP_ADD_TC(tp, reallocarray_zero);

	return atf_no_error();
}
