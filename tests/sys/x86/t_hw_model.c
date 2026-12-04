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
 * hw.model on x86: the CPU's name on amd64, the CPU class on i386 (which
 * programs such as OpenSSL's Configure parse).
 */

#include <sys/param.h>
#include <sys/sysctl.h>

#include <atf-c.h>
#include <errno.h>
#include <string.h>

static void
get(const char *name, char *buf, size_t len)
{

	ATF_REQUIRE_MSG(sysctlbyname(name, buf, &len, NULL, 0) == 0,
	    "sysctl %s: %s", name, strerror(errno));
}

ATF_TC(hw_model);
ATF_TC_HEAD(hw_model, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "hw.model names the CPU on amd64 and its class on i386");
}

ATF_TC_BODY(hw_model, tc)
{
	char model[256], brand[256];
	size_t n;

	get("hw.model", model, sizeof(model));
	get("machdep.cpu_brand", brand, sizeof(brand));

	/* the brand comes without the CPU's padding */
	n = strlen(brand);
	ATF_CHECK_MSG(n > 0 && brand[0] != ' ' && brand[n - 1] != ' ',
	    "machdep.cpu_brand \"%s\" is padded", brand);

#ifdef __x86_64__
	/* the brand, or the class where the CPU names none (then equal) */
	ATF_CHECK_STREQ(model, brand);
#else
	n = strlen(model);
	ATF_CHECK_MSG(n > 8 && strcmp(model + n - 8, "86-class") == 0,
	    "hw.model \"%s\" does not end in a CPU class", model);
#endif
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, hw_model);
	return atf_no_error();
}
