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
#include <sys/wait.h>

#include <pwd.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <atf-c.h>

#define	VAR	"T_SECURE_GETENV"

ATF_TC(secure_getenv_plain);
ATF_TC_HEAD(secure_getenv_plain, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "secure_getenv is getenv in an untainted process");
}
ATF_TC_BODY(secure_getenv_plain, tc)
{
	const char *v;

	ATF_REQUIRE(issetugid() == 0);
	ATF_REQUIRE(setenv(VAR, "value", 1) == 0);
	ATF_REQUIRE((v = secure_getenv(VAR)) != NULL);
	ATF_CHECK_STREQ(v, "value");
	ATF_CHECK_EQ(v, getenv(VAR));
	ATF_REQUIRE(unsetenv(VAR) == 0);
	ATF_CHECK(secure_getenv(VAR) == NULL);
}

ATF_TC(secure_getenv_tainted);
ATF_TC_HEAD(secure_getenv_tainted, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "secure_getenv finds nothing after a change of credentials");
	atf_tc_set_md_var(tc, "require.user", "root");
}
ATF_TC_BODY(secure_getenv_tainted, tc)
{
	struct passwd *pw;
	uid_t uid;
	pid_t pid;
	int status;

	pw = getpwnam("nobody");
	uid = pw != NULL ? pw->pw_uid : 32767;
	ATF_REQUIRE(setenv(VAR, "value", 1) == 0);

	ATF_REQUIRE((pid = fork()) != -1);
	if (pid == 0) {
		/* Giving up root marks the process as tainted. */
		if (setuid(uid) != 0)
			_exit(2);
		if (issetugid() == 0)
			_exit(3);
		if (getenv(VAR) == NULL)
			_exit(4);
		_exit(secure_getenv(VAR) == NULL ? 0 : 1);
	}
	ATF_REQUIRE(waitpid(pid, &status, 0) == pid);
	ATF_REQUIRE(WIFEXITED(status));
	ATF_CHECK_EQ_MSG(WEXITSTATUS(status), 0, "child exit %d",
	    WEXITSTATUS(status));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, secure_getenv_plain);
	ATF_TP_ADD_TC(tp, secure_getenv_tainted);

	return atf_no_error();
}
