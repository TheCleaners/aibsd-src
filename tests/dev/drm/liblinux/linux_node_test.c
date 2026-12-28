/*-
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Kernel-side tests of what drivers build tables on: memory nodes that agree
 * with each other, allocations of size 0, and the sysctl names and texts of
 * module parameters; see drm_linux_tests.h.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/sysctl.h>

#include <linux/kthread.h>
#include <linux/mm.h>
#include <linux/moduleparam.h>
#include <linux/nodemask.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/topology.h>
#include <linux/vmalloc.h>

#include <drm/drm_sysctl.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

const char *
drm_linux_test_node_numbers(void)
{
	static struct page page;
	nodemask_t some;
	int node, n, seen = 0;

	/*
	 * Tables have num_possible_nodes() entries.  The index of a node is
	 * the number of possible nodes below it: each entry is used once.
	 */
	CHECK(num_possible_nodes() >= 1);
	CHECK(num_possible_nodes() <= nr_node_ids);
	CHECK(nr_node_ids <= MAX_NUMNODES);
	CHECK(nodes_weight(node_possible_map) == num_possible_nodes());
	CHECK(nodes_weight(node_online_map) == num_online_nodes());
	for_each_node_mask(node, node_possible_map) {
		CHECK(node >= 0 && node < nr_node_ids);
		CHECK(node_isset(node, node_possible_map));
		CHECK(__nodes_weight(&node_possible_map, node) == seen);
		CHECK(node_distance(node, node) == LOCAL_DISTANCE);
		seen++;
	}
	CHECK(seen == num_possible_nodes());
	n = 0;
	for_each_node(node)
		n++;
	CHECK(n == num_possible_nodes());

	/* Walks end at MAX_NUMNODES exactly; callers compare with it. */
	CHECK(node == MAX_NUMNODES);
	CHECK(next_node(MAX_NUMNODES - 1, node_possible_map) == MAX_NUMNODES);
	nodes_clear(some);
	CHECK(nodes_empty(some));
	CHECK(first_node(some) == MAX_NUMNODES);
	CHECK(first_node(node_possible_map) == next_node(-1,
	    node_possible_map));

	/* Whatever names a node names a possible one with memory. */
	CHECK(node_isset(page_to_nid(&page), node_possible_map));
	CHECK(node_isset(numa_node_id(), node_online_map));
	CHECK(node_isset(numa_mem_id(), node_online_map));
	CHECK(node_state(numa_mem_id(), N_MEMORY));
	CHECK(node_isset(first_online_node, node_online_map));
	CHECK(!node_isset(NUMA_NO_NODE, node_possible_map));
	CHECK(!node_isset(MAX_NUMNODES, node_possible_map));

	some = node_possible_map;
	CHECK(nodes_equal(some, node_possible_map));
	node_clear(first_node(some), some);
	CHECK(nodes_weight(some) == num_possible_nodes() - 1);
	node_set(0, some);
	CHECK(node_isset(0, some));
	return NULL;
}

const char *
drm_linux_test_node_zero_size(void)
{
	char *p;

	CHECK(kmalloc(0, GFP_KERNEL) == ZERO_SIZE_PTR);
	CHECK(kzalloc(0, GFP_ATOMIC) == ZERO_SIZE_PTR);
	CHECK(kcalloc(0, 8, GFP_KERNEL) == ZERO_SIZE_PTR);
	CHECK(kmalloc_array(8, 0, GFP_KERNEL) == ZERO_SIZE_PTR);
	CHECK(ZERO_OR_NULL_PTR(ZERO_SIZE_PTR) && ZERO_OR_NULL_PTR(NULL));
	CHECK(ksize(ZERO_SIZE_PTR) == 0);
	kfree(ZERO_SIZE_PTR);

	/* From nothing to something and back. */
	p = krealloc(ZERO_SIZE_PTR, 10, GFP_KERNEL);
	CHECK(!ZERO_OR_NULL_PTR(p) && ksize(p) >= 10);
	memset(p, 1, 10);
	CHECK(krealloc(p, 0, GFP_KERNEL) == ZERO_SIZE_PTR);
	CHECK(krealloc(NULL, 0, GFP_KERNEL) == ZERO_SIZE_PTR);
	return NULL;
}

static volatile bool go, other_ran;

static int
other(void *cookie)
{

	while (!go)
		schedule_timeout_uninterruptible(1);
	other_ran = true;
	while (!kthread_should_stop())
		schedule_timeout_uninterruptible(1);
	return 0;
}

/* To run with one CPU: only if schedule gives it away, the other gets it. */
const char *
drm_linux_test_node_schedule(void)
{
	struct task_struct *t;
	unsigned i;

	CHECK(linux_rcu_gc_init() == 0);
	CHECK(linux_sched_init() == 0);
	go = other_ran = false;
	t = kthread_run(other, NULL, "other");
	CHECK(!IS_ERR(t));
	/*
	 * Let it reach its loop; then only schedule can hand over.  The
	 * clock may need this CPU too: count, do not look at the time.
	 */
	schedule_timeout_uninterruptible(2);
	go = true;
	for (i = 0; i < 10*1000*1000 && !other_ran; i++)
		schedule();
	CHECK(other_ran);
	kthread_stop(t);
	return NULL;
}

DRM_SYSCTL_DEF(no_parameters);

/* drm_module.c has it. */
void
drm_sysctl_changed(const void *ptr)
{
}

static const struct sysctlnode *
child(const struct sysctlnode *node, const char *name)
{

	if (node == NULL || SYSCTL_TYPE(node->sysctl_flags) != CTLTYPE_NODE)
		return NULL;
	for (u_int i = 0; i < node->sysctl_clen; i++) {
		if (strcmp(node->sysctl_child[i].sysctl_name, name) == 0)
			return &node->sysctl_child[i];
	}
	return NULL;
}

const char *
drm_linux_test_node_sysctl_names(void)
{
	static int v[6];
#define	PARAM(n, i)	{ .dname = n, .name = n, .ptr = &v[i],		      \
			  .type = MTYPE_int, .mode = 0644, .modname = "long" }
	static const struct linux_module_param_info info[] = {
		PARAM("short", 0),
		/* 31 bytes fit, 32 do not. */
		PARAM("a23456789_123456789_123456789_1", 1),
		PARAM("b2345678_b23456789_123456789_123", 2),
		PARAM("uvm_perf_dynamic_threshold_max_rate_mib_per_sec", 3),
		PARAM("uvm_perf_dynamic_threshold_min_rate_mib_per_sec", 4),
		PARAM("nounderscoreinthefirst31bytesofit_x", 5),
	};
	static const void *p[__arraycount(info)];
	struct drm_sysctl_def def = no_parameters;
	const struct sysctlnode *m;

	for (size_t i = 0; i < __arraycount(info); i++)
		p[i] = &info[i];
	def.bp = p;
	def.ep = p + __arraycount(p);
	drm_sysctl_init(&def);
	m = child(child(child(&sysctl_root, "hw"), "drm2"), "long");
	CHECK(m != NULL);
#define	IS(node, i)	((node) != NULL && (node)->sysctl_data == &v[i])
	CHECK(IS(child(m, "short"), 0));
	CHECK(IS(child(m, "a23456789_123456789_123456789_1"), 1));
	CHECK(IS(child(child(m, "b2345678"),
	    "b23456789_123456789_123"), 2));
	CHECK(IS(child(child(m, "uvm_perf_dynamic_threshold_max"),
	    "rate_mib_per_sec"), 3));
	CHECK(IS(child(child(m, "uvm_perf_dynamic_threshold_min"),
	    "rate_mib_per_sec"), 4));
	CHECK(m->sysctl_clen == 5);	/* the last has no place to cut */
	drm_sysctl_fini(&def);
	return NULL;
}

/* Read (if old != NULL) and write (if new != NULL) hw.drm2.text.<name>. */
static int
text_sysctl(const char *name, char *old, size_t oldlen, const char *new)
{
	const struct sysctlnode *hw, *drm2, *mod, *n;
	int mib[4], error;

	sysctl_lock(new != NULL);
	hw = child(&sysctl_root, "hw");
	drm2 = child(hw, "drm2");
	mod = child(drm2, "text");
	n = child(mod, name);
	if (n == NULL) {
		sysctl_unlock();
		return ENOENT;
	}
	mib[0] = hw->sysctl_num;
	mib[1] = drm2->sysctl_num;
	mib[2] = mod->sysctl_num;
	mib[3] = n->sysctl_num;
	error = sysctl_dispatch(mib, __arraycount(mib), old, &oldlen,
	    new, new != NULL ? strlen(new) + 1 : 0, mib, NULL, NULL);
	sysctl_unlock();
	return error;
}

const char *
drm_linux_test_node_sysctl_text(void)
{
	static char initial[] = "auto";
	static char *writable = initial, *fixed = initial, *none = NULL;
#define	TEXT(v, m)	{ .dname = #v, .name = #v, .ptr = &v,		      \
			  .type = MTYPE_charp, .mode = m, .modname = "text" }
	static const struct linux_module_param_info info[] = {
		TEXT(writable, 0644), TEXT(fixed, 0444), TEXT(none, 0444),
	};
	static const void *p[__arraycount(info)];
	struct drm_sysctl_def def = no_parameters;
	prop_dictionary_t props;
	const char *first;
	char buf[64];

	for (size_t i = 0; i < __arraycount(info); i++)
		p[i] = &info[i];
	def.bp = p;
	def.ep = p + __arraycount(p);
	drm_sysctl_init(&def);

	/* What the driver has: its text, or nothing. */
	CHECK(text_sysctl("writable", buf, sizeof(buf), NULL) == 0);
	CHECK(strcmp(buf, "auto") == 0);
	CHECK(text_sysctl("fixed", buf, sizeof(buf), NULL) == 0);
	CHECK(strcmp(buf, "auto") == 0);
	memset(buf, 'x', sizeof(buf));
	CHECK(text_sysctl("none", buf, sizeof(buf), NULL) == 0);
	CHECK(buf[0] == '\0');

	/* A write gives the driver a new text and leaves its own alone. */
	CHECK(text_sysctl("writable", NULL, 0, "a longer text") == 0);
	CHECK(strcmp(writable, "a longer text") == 0);
	CHECK(strcmp(initial, "auto") == 0);
	CHECK(fixed == initial);
	CHECK(text_sysctl("writable", buf, sizeof(buf), NULL) == 0);
	CHECK(strcmp(buf, "a longer text") == 0);
	/* A driver may still look at the earlier one. */
	first = writable;
	CHECK(text_sysctl("writable", NULL, 0, "") == 0);
	CHECK(writable[0] == '\0');
	CHECK(strcmp(first, "a longer text") == 0);
	CHECK(text_sysctl("writable", NULL, 0, "a longer text") == 0);
	CHECK(writable == first);
	CHECK(text_sysctl("fixed", NULL, 0, "no") == EPERM);
	CHECK(fixed == initial);

	/* Loading a module sets any of them. */
	props = prop_dictionary_create();
	CHECK(prop_dictionary_set_string(props, "none", "sys"));
	CHECK(prop_dictionary_set_string(props, "fixed", "vid"));
	drm_sysctl_apply(&def, props, "text");
	prop_object_release(props);
	CHECK(none != NULL && strcmp(none, "sys") == 0);
	CHECK(strcmp(fixed, "vid") == 0);
	CHECK(text_sysctl("none", buf, sizeof(buf), NULL) == 0);
	CHECK(strcmp(buf, "sys") == 0);

	/* The copies go with the parameters. */
	drm_sysctl_fini(&def);
	CHECK(writable == initial && fixed == initial && none == NULL);
	return NULL;
}
