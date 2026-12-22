/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <stdio.h>
#include <string.h>

static char out[256];
static size_t outlen;

/* Takes three bytes at a time. */
static int
write3(void *cookie, const char *buf, int len)
{

	if (len > 3)
		len = 3;
	memcpy(out + outlen, buf, (size_t)len);
	outlen += (size_t)len;
	return len;
}

static int
write0(void *cookie, const char *buf, int len)
{

	return 0;
}

static const char text[] = "The quick brown fox jumps over the lazy dog";

ATF_TC(short_write);
ATF_TC_HEAD(short_write, tc)
{
	atf_tc_set_md_var(tc, "descr", "After a short write of the function "
	    "of funopen(3), the rest of the data follows");
}
ATF_TC_BODY(short_write, tc)
{
	static const int modes[] = { _IOFBF, _IOLBF, _IONBF };
	FILE *fp;

	for (size_t i = 0; i < __arraycount(modes); i++) {
		outlen = 0;
		memset(out, 0, sizeof(out));
		ATF_REQUIRE((fp = funopen(NULL, NULL, write3, NULL, NULL))
		    != NULL);
		ATF_REQUIRE_EQ(setvbuf(fp, NULL, modes[i], modes[i] == _IONBF
			? 0 : BUFSIZ), 0);
		ATF_CHECK_EQ(fwrite(text, 1, sizeof(text), fp), sizeof(text));
		ATF_CHECK_EQ(fclose(fp), 0);
		ATF_CHECK_EQ(outlen, sizeof(text));
		ATF_CHECK_STREQ(out, text);
	}
}

ATF_TC(no_progress);
ATF_TC_HEAD(no_progress, tc)
{
	atf_tc_set_md_var(tc, "descr", "A function of funopen(3) that writes "
	    "nothing is an error, not a loop");
	atf_tc_set_md_var(tc, "timeout", "10");
}
ATF_TC_BODY(no_progress, tc)
{
	FILE *fp;

	ATF_REQUIRE((fp = funopen(NULL, NULL, write0, NULL, NULL)) != NULL);
	ATF_CHECK(fputs(text, fp) != EOF);
	ATF_CHECK_EQ(fflush(fp), EOF);
	ATF_CHECK(ferror(fp));
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, short_write);
	ATF_TP_ADD_TC(tp, no_progress);
	return atf_no_error();
}
