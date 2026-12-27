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

#ifndef	_LINUX_NUMA_H_
#define	_LINUX_NUMA_H_

/*
 * NUMA nodes: NetBSD's page allocator does not expose them, so the
 * compat layer presents one node, 0, holding all memory: per-node
 * tables have one entry, allocations name node 0 or NUMA_NO_NODE.
 */
#define	NUMA_NO_NODE	(-1)
#define	MAX_NUMNODES	1
#define	first_online_node	0

#define	for_each_node(node)						      	for ((node) = 0; (node) < MAX_NUMNODES; (node)++)
#define	for_each_online_node(node)	for_each_node(node)

static inline int
numa_node_id(void)
{
	return 0;
}

/* The nearest node with memory.  */
static inline int
numa_mem_id(void)
{
	return 0;
}

/* As firmware tables have it: 10 is a node's own memory.  */
#define	LOCAL_DISTANCE		10
#define	REMOTE_DISTANCE		20
#define	node_distance(a, b)						      \
	((a) == (b) ? LOCAL_DISTANCE : REMOTE_DISTANCE)

#define	num_online_nodes()	1
#define	num_possible_nodes()	1

#endif	/* _LINUX_NUMA_H_ */
