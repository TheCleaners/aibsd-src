/*
 * Copyright (c) 2027 The aiBSD contributors
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The routing sysctls: replies into memory that is not resident yet, and
 * into buffers that are too small.
 */

#include <sys/param.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/sysctl.h>

#include <net/route.h>

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <atf-c.h>

static const int ops[] = { NET_RT_DUMP, NET_RT_IFLIST };

static size_t
reply_size(const int *mib)
{
	size_t len = 0;

	ATF_REQUIRE_EQ(0, sysctl(mib, 6, NULL, &len, NULL, 0));
	ATF_REQUIRE(len > 0);
	return len;
}

ATF_TC(fresh_memory);
ATF_TC_HEAD(fresh_memory, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "Replies arrive in pages that have not been touched");
}
ATF_TC_BODY(fresh_memory, tc)
{
	const size_t maplen = 8 * 1024 * 1024;

	for (int round = 0; round < 8; round++) {
		int mib[6] = { CTL_NET, PF_ROUTE, 0, 0, ops[round % 2], 0 };
		char *p, *dst;
		size_t len = maplen / 2;

		p = mmap(NULL, maplen, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		ATF_REQUIRE(p != MAP_FAILED);
		/* Some pages of the address space are in use, not these. */
		p[0] = 1;
		dst = p + maplen / 2;

		ATF_REQUIRE_EQ(0, sysctl(mib, 6, dst, &len, NULL, 0));
		ATF_CHECK(len > 0);
		ATF_CHECK(((struct rt_msghdr *)dst)->rtm_msglen > 0);
		ATF_REQUIRE_EQ(0, munmap(p, maplen));
	}
}

ATF_TC(short_buffer);
ATF_TC_HEAD(short_buffer, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "A short buffer gets whole messages and ENOMEM");
}
ATF_TC_BODY(short_buffer, tc)
{
	const size_t guard = 64;

	for (size_t o = 0; o < __arraycount(ops); o++) {
		int mib[6] = { CTL_NET, PF_ROUTE, 0, AF_INET, ops[o], 0 };
		size_t all = reply_size(mib);
		size_t full = all;
		char *p = malloc(all);

		ATF_REQUIRE(p != NULL);
		ATF_REQUIRE_EQ(0, sysctl(mib, 6, p, &full, NULL, 0));
		free(p);

		const size_t sizes[] = { 0, 1, 100, full / 2, full - 1, full };

		for (size_t i = 0; i < __arraycount(sizes); i++) {
			size_t size = sizes[i], got = size, off;
			int error;

			p = malloc(size + guard);
			ATF_REQUIRE(p != NULL);
			memset(p, 0x5a, size + guard);
			error = sysctl(mib, 6, p, &got, NULL, 0) == -1 ?
			    errno : 0;

			ATF_CHECK_EQ_MSG(size < full ? ENOMEM : 0, error,
			    "size %zu of %zu: error %d", size, full, error);
			ATF_REQUIRE(got <= size);
			for (off = 0; off < got;) {
				struct rt_msghdr h;

				/* rtm_msglen is the first member */
				memcpy(&h.rtm_msglen, p + off,
				    sizeof(h.rtm_msglen));
				ATF_REQUIRE(h.rtm_msglen > 0);
				off += h.rtm_msglen;
			}
			ATF_CHECK_EQ_MSG(got, off,
			    "size %zu: a message is cut", size);
			for (off = got; off < size + guard; off++)
				ATF_REQUIRE_EQ_MSG(0x5a, p[off],
				    "size %zu: wrote at %zu of %zu",
				    size, off, got);
			free(p);
		}
	}
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, fresh_memory);
	ATF_TP_ADD_TC(tp, short_buffer);

	return atf_no_error();
}
