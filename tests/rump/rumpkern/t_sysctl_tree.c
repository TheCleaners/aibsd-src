/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The tree of sysctl nodes while nodes come and go.  Children point at
 * their parent, and parents move when an earlier sibling is deleted.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/sysctl.h>

#include <atf-c.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <rump/rump.h>
#include <rump/rump_syscalls.h>

#include "h_macros.h"

/* Create NAME below PATH; return its number. */
static int
create(const int *path, u_int len, const char *name, int type)
{
	struct sysctlnode node, new;
	int mib[CTL_MAXNAME];
	size_t sz = sizeof(new);

	memcpy(mib, path, len * sizeof(mib[0]));
	mib[len] = CTL_CREATE;
	memset(&node, 0, sizeof(node));
	node.sysctl_flags = SYSCTL_VERSION | CTLFLAG_READWRITE | type;
	if (type == CTLTYPE_INT) {
		node.sysctl_flags |= CTLFLAG_IMMEDIATE;
		node.sysctl_size = sizeof(int);
	}
	node.sysctl_num = CTL_CREATE;
	strlcpy(node.sysctl_name, name, sizeof(node.sysctl_name));
	RL(rump_sys___sysctl(mib, len + 1, &new, &sz, &node, sizeof(node)));
	return new.sysctl_num;
}

static void
destroy(const int *path, u_int len, int num)
{
	struct sysctlnode node;
	int mib[CTL_MAXNAME];

	memcpy(mib, path, len * sizeof(mib[0]));
	mib[len] = CTL_DESTROY;
	memset(&node, 0, sizeof(node));
	node.sysctl_flags = SYSCTL_VERSION;
	node.sysctl_num = num;
	RL(rump_sys___sysctl(mib, len + 1, NULL, NULL, &node, sizeof(node)));
}

/* The version of node NUM below PATH: that of the last change below it. */
static uint32_t
version(const int *path, u_int len, int num)
{
	struct sysctlnode q, *nodes;
	int mib[CTL_MAXNAME];
	uint32_t ver = 0;
	size_t sz = 0, i;

	memcpy(mib, path, len * sizeof(mib[0]));
	mib[len] = CTL_QUERY;
	memset(&q, 0, sizeof(q));
	q.sysctl_flags = SYSCTL_VERSION;
	RL(rump_sys___sysctl(mib, len + 1, NULL, &sz, &q, sizeof(q)));
	ATF_REQUIRE((nodes = malloc(sz)) != NULL);
	RL(rump_sys___sysctl(mib, len + 1, nodes, &sz, &q, sizeof(q)));
	for (i = 0; i < sz / sizeof(*nodes); i++)
		if (nodes[i].sysctl_num == num)
			ver = nodes[i].sysctl_ver;
	free(nodes);
	ATF_REQUIRE(ver != 0);
	return ver;
}

ATF_TC(child_after_move);
ATF_TC_HEAD(child_after_move, tc)
{
	atf_tc_set_md_var(tc, "descr", "a child created after its parent "
	    "moved down belongs to that parent");
}
ATF_TC_BODY(child_after_move, tc)
{
	int path[3], first, second, one, two;
	uint32_t before, after;

	RZ(rump_init());

	path[0] = create(path, 0, "treetest", CTLTYPE_NODE);
	first = create(path, 1, "first", CTLTYPE_NODE);
	second = create(path, 1, "second", CTLTYPE_NODE);
	path[1] = second;
	one = create(path, 2, "one", CTLTYPE_INT);

	/* "second" moves into the place of "first" */
	destroy(path, 1, first);

	/* A new child changes the version of all nodes above it. */
	before = version(path, 1, second);
	two = create(path, 2, "two", CTLTYPE_INT);
	after = version(path, 1, second);
	ATF_CHECK_MSG(after != before, "\"second\" stays at version %u: "
	    "its new child has another parent", before);

	if (after != before) {
		destroy(path, 2, two);
		destroy(path, 2, one);
		destroy(path, 1, second);
		destroy(path, 0, path[0]);
	}
}

ATF_TP_ADD_TCS(tp)
{
	ATF_TP_ADD_TC(tp, child_after_move);
	return atf_no_error();
}
