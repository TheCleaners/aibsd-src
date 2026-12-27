/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef	_LINUX_NODEMASK_H_
#define	_LINUX_NODEMASK_H_

#include <linux/bitmap.h>
#include <linux/bitops.h>
#include <linux/numa.h>

/*
 * Sets of memory nodes, of which there is one (<linux/numa.h>).  Drivers
 * size tables by num_possible_nodes() and index them by the number of
 * possible nodes below a node, __nodes_weight(&node_possible_map, node), so
 * the length given to a function counts even with a single node.  The end of
 * a walk is MAX_NUMNODES.
 */
typedef struct {
	DECLARE_BITMAP(bits, MAX_NUMNODES);
} nodemask_t;

#define	NODE_MASK_NONE	((nodemask_t){ .bits = { 0 } })
#define	NODE_MASK_ALL	((nodemask_t){ .bits = { __BITS(MAX_NUMNODES - 1, 0) } })

/* Node 0 is there from the start, and stays.  */
static const nodemask_t linux_node_map __unused =
    { .bits = { __BITS(MAX_NUMNODES - 1, 0) } };
#define	node_possible_map	linux_node_map
#define	node_online_map		linux_node_map

#define	nr_node_ids		MAX_NUMNODES

/* What a node may have.  Node 0 has everything.  */
enum node_states {
	N_POSSIBLE,
	N_ONLINE,
	N_NORMAL_MEMORY,
	N_HIGH_MEMORY,
	N_MEMORY,
	N_CPU,
	NR_NODE_STATES
};

static inline bool
__linux_node_valid(int node)
{

	return node >= 0 && node < MAX_NUMNODES;
}

#define	node_isset(node, mask)	__linux_node_isset((node), &(mask))
static inline bool
__linux_node_isset(int node, const nodemask_t *mask)
{

	return __linux_node_valid(node) && test_bit(node, mask->bits);
}

static inline bool
node_state(int node, enum node_states state __unused)
{

	return node_isset(node, node_possible_map);
}
#define	node_online(node)	node_state((node), N_ONLINE)
#define	node_possible(node)	node_state((node), N_POSSIBLE)

#define	node_set(node, mask)	__linux_node_set((node), &(mask))
static inline void
__linux_node_set(int node, nodemask_t *mask)
{

	KASSERT(__linux_node_valid(node));
	set_bit(node, mask->bits);
}

#define	node_clear(node, mask)	__linux_node_clear((node), &(mask))
static inline void
__linux_node_clear(int node, nodemask_t *mask)
{

	KASSERT(__linux_node_valid(node));
	clear_bit(node, mask->bits);
}

#define	nodes_clear(mask)	bitmap_zero((mask).bits, MAX_NUMNODES)
#define	nodes_setall(mask)	bitmap_fill((mask).bits, MAX_NUMNODES)
#define	nodes_empty(mask)	bitmap_empty((mask).bits, MAX_NUMNODES)
#define	nodes_equal(a, b)	bitmap_equal((a).bits, (b).bits, MAX_NUMNODES)
#define	nodes_and(d, a, b)						      \
	bitmap_and((d).bits, (a).bits, (b).bits, MAX_NUMNODES)
#define	nodes_or(d, a, b)						      \
	bitmap_or((d).bits, (a).bits, (b).bits, MAX_NUMNODES)

/* How many of the first nbits nodes are in the set.  */
#define	nodes_weight(mask)	__nodes_weight(&(mask), MAX_NUMNODES)
static inline int
__nodes_weight(const nodemask_t *mask, unsigned nbits)
{

	return bitmap_weight(mask->bits, nbits);
}

/* The first node in the set, or after node; MAX_NUMNODES if none.  */
#define	first_node(mask)	__first_node(&(mask))
static inline int
__first_node(const nodemask_t *mask)
{

	return find_first_bit(mask->bits, MAX_NUMNODES);
}

#define	next_node(node, mask)	__next_node((node), &(mask))
static inline int
__next_node(int node, const nodemask_t *mask)
{

	KASSERT(node >= -1);
	if (node >= MAX_NUMNODES - 1)
		return MAX_NUMNODES;
	return find_next_bit(mask->bits, MAX_NUMNODES, node + 1);
}

#define	for_each_node_mask(node, mask)					      \
	for ((node) = first_node(mask);					      \
	    (node) < MAX_NUMNODES;					      \
	    (node) = next_node((node), (mask)))

#endif	/* _LINUX_NODEMASK_H_ */
