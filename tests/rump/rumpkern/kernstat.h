/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/kmemstat.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <rump/rump_syscalls.h>

#include <atf-c.h>

#include "h_macros.h"

/* The numbers of nodes in kern are not fixed: look for the name. */
static void __unused
kern_node(const char *name, int mib[2])
{
	struct sysctlnode query, node[256];
	size_t i, len, n;

	mib[0] = CTL_KERN;
	mib[1] = CTL_QUERY;
	memset(&query, 0, sizeof(query));
	query.sysctl_flags = SYSCTL_VERSION;
	len = sizeof(node);
	RL(rump_sys___sysctl(mib, 2, node, &len, &query, sizeof(query)));
	n = len / sizeof(node[0]);
	for (i = 0; i < n; i++) {
		if (strcmp(node[i].sysctl_name, name) == 0)
			break;
	}
	ATF_REQUIRE_MSG(i < n, "no kern.%s", name);
	mib[1] = node[i].sysctl_num;
}

/*
 * A record from an array that says of each how long it is, with the name
 * nameoff bytes into it.
 */
static void __unused
kern_record(const char *node, const char *name, size_t nameoff, void *rec,
    size_t size)
{
	uint32_t reclen;
	size_t i, len;
	char *buf;
	int mib[2];

	kern_node(node, mib);
	RL(rump_sys___sysctl(mib, 2, NULL, &len, NULL, 0));
	ATF_REQUIRE(len > 0);
	len += 10 * size;
	buf = malloc(len);
	ATF_REQUIRE(buf != NULL);
	RL(rump_sys___sysctl(mib, 2, buf, &len, NULL, 0));
	for (i = 0; i < len; i += reclen) {
		memcpy(&reclen, buf + i, sizeof(reclen));
		ATF_REQUIRE_EQ(reclen, size);
		ATF_REQUIRE(reclen <= len - i);
		if (strcmp(buf + i + nameoff, name) == 0) {
			memcpy(rec, buf + i, size);
			free(buf);
			return;
		}
	}
	atf_tc_fail("kern.%s: no %s", node, name);
}
