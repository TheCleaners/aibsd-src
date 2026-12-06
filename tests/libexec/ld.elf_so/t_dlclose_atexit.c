/*	$NetBSD$	*/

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

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <atf-c.h>
#include <dlfcn.h>
#include <link.h>
#include <stdlib.h>

int	__dl_iterate_phdr(int (*)(struct dl_phdr_info *, size_t, void *),
	    void *);

static int
count_object(struct dl_phdr_info *info, size_t size, void *arg)
{

	(*(int *)arg)++;
	return 0;
}

ATF_TC(dl_iterate_phdr_internal);
ATF_TC_HEAD(dl_iterate_phdr_internal, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "__dl_iterate_phdr, the name libc uses internally, "
	    "comes from the dynamic linker and sees every object");
}
ATF_TC_BODY(dl_iterate_phdr_internal, tc)
{
	int pub = 0, internal = 0;

	(void)dl_iterate_phdr(count_object, &pub);
	(void)__dl_iterate_phdr(count_object, &internal);
	ATF_CHECK_MSG(pub > 1, "dl_iterate_phdr saw %d objects", pub);
	ATF_CHECK_EQ_MSG(internal, pub,
	    "__dl_iterate_phdr saw %d objects, dl_iterate_phdr %d",
	    internal, pub);
}

static int main_ran;

static void
main_handler(void)
{

	main_ran++;
}

ATF_TC(dlclose_atexit);
ATF_TC_HEAD(dlclose_atexit, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "An atexit handler registered by a shared object runs "
	    "when it is unloaded, and only that object's");
}
ATF_TC_BODY(dlclose_atexit, tc)
{
	void (*reg)(int *);
	void *handle;
	int ran = 0;

	ATF_REQUIRE(atexit(main_handler) == 0);

	handle = dlopen("libh_helper_atexit_dso.so", RTLD_NOW);
	ATF_REQUIRE_MSG(handle != NULL, "dlopen: %s", dlerror());
	reg = (void (*)(int *))dlsym(handle, "register_atexit");
	ATF_REQUIRE_MSG(reg != NULL, "dlsym: %s", dlerror());
	(*reg)(&ran);
	ATF_CHECK_EQ(ran, 0);

	ATF_REQUIRE_EQ_MSG(dlclose(handle), 0, "dlclose: %s", dlerror());
	ATF_CHECK_EQ_MSG(ran, 1, "the object's handler ran %d times", ran);
	ATF_CHECK_EQ_MSG(main_ran, 0, "the program's handler ran early");
}

ATF_TC(dlclose_cxa_atexit_arg);
ATF_TC_HEAD(dlclose_cxa_atexit_arg, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A handler registered by a shared object with __cxa_atexit "
	    "and no DSO handle runs with its argument when the object is "
	    "unloaded");
}
ATF_TC_BODY(dlclose_cxa_atexit_arg, tc)
{
	void (*reg)(int *);
	void *handle;
	int ran = 0;

	handle = dlopen("libh_helper_atexit_dso.so", RTLD_NOW);
	ATF_REQUIRE_MSG(handle != NULL, "dlopen: %s", dlerror());
	reg = (void (*)(int *))dlsym(handle, "register_cxa_atexit");
	ATF_REQUIRE_MSG(reg != NULL, "dlsym: %s", dlerror());
	(*reg)(&ran);
	ATF_CHECK_EQ(ran, 0);

	ATF_REQUIRE_EQ_MSG(dlclose(handle), 0, "dlclose: %s", dlerror());
	ATF_CHECK_EQ_MSG(ran, 1, "the handler ran %d times", ran);
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, dl_iterate_phdr_internal);
	ATF_TP_ADD_TC(tp, dlclose_atexit);
	ATF_TP_ADD_TC(tp, dlclose_cxa_atexit_arg);
	return atf_no_error();
}
