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
 * Randomized tests of the drm2 Linux red-black tree, augmented tree and
 * interval tree code (linux_rbtree.c), run in a rump kernel.  After
 * each operation we check the red-black invariants, parent links,
 * ordering and iterators, cached subtree maxima and leftmost nodes, and
 * compare interval-tree queries against brute force.
 */

#include <sys/cdefs.h>

#include <atf-c.h>
#include <stdlib.h>
#include <string.h>

#include <rump/rump.h>

/* The kernel side lives in the rump kernel's namespace.  */
#define	linux_rb_insert_color		rumpns_linux_rb_insert_color
#define	linux_rb_erase			rumpns_linux_rb_erase
#define	linux_rb_first			rumpns_linux_rb_first
#define	linux_rb_last			rumpns_linux_rb_last
#define	linux_rb_next			rumpns_linux_rb_next
#define	linux_rb_prev			rumpns_linux_rb_prev
#define	linux_rb_replace_node		rumpns_linux_rb_replace_node
#define	linux_rb_first_postorder	rumpns_linux_rb_first_postorder
#define	linux_rb_next_postorder		rumpns_linux_rb_next_postorder
#define	linux_rb_insert_augmented	rumpns_linux_rb_insert_augmented
#define	linux_rb_erase_augmented	rumpns_linux_rb_erase_augmented
#define	linux_interval_tree_insert	rumpns_linux_interval_tree_insert
#define	linux_interval_tree_remove	rumpns_linux_interval_tree_remove
#define	linux_interval_tree_iter_first	rumpns_linux_interval_tree_iter_first
#define	linux_interval_tree_iter_next	rumpns_linux_interval_tree_iter_next

#include <linux/interval_tree.h>
#include <linux/rbtree_augmented.h>

#define	NNODES	2000
#define	NSEEDS	8

struct tnode {
	struct rb_node	rb;
	long		key;
	long		val;
	long		maxval;		/* augmented: max val in subtree */
	bool		in;
};

#define	TNODE_VAL(n)	((n)->val)
RB_DECLARE_CALLBACKS_MAX(static, tnode_augment, struct tnode, rb, long,
    maxval, TNODE_VAL);

static struct tnode nodes[NNODES];

static bool
node_black(const struct rb_node *n)
{

	return n == NULL || (n->rb_info & 1) != 0;
}

/* Recursively check invariants; return black height.  */
static int
check_subtree(struct rb_node *x, struct rb_node *parent, bool augmented,
    int *countp)
{
	struct tnode *t;
	int lh, rh;

	if (x == NULL)
		return 1;
	ATF_REQUIRE_MSG(rb_parent(x) == parent, "bad parent link");
	if (!node_black(x)) {
		ATF_REQUIRE_MSG(node_black(x->rb_left) &&
		    node_black(x->rb_right), "red node with red child");
	}
	t = rb_entry(x, struct tnode, rb);
	(*countp)++;
	lh = check_subtree(x->rb_left, x, augmented, countp);
	rh = check_subtree(x->rb_right, x, augmented, countp);
	ATF_REQUIRE_EQ_MSG(lh, rh, "unequal black heights");
	if (augmented) {
		long m = t->val;

		if (x->rb_left != NULL &&
		    rb_entry(x->rb_left, struct tnode, rb)->maxval > m)
			m = rb_entry(x->rb_left, struct tnode, rb)->maxval;
		if (x->rb_right != NULL &&
		    rb_entry(x->rb_right, struct tnode, rb)->maxval > m)
			m = rb_entry(x->rb_right, struct tnode, rb)->maxval;
		ATF_REQUIRE_EQ_MSG(m, t->maxval,
		    "augmented value %ld, expected %ld", t->maxval, m);
	}
	return lh + (node_black(x) ? 1 : 0);
}

static void
check_tree(struct rb_root *root, int expect, bool augmented)
{
	struct rb_node *p, *prev = NULL;
	struct tnode *a, *b;
	int count = 0, n = 0;

	ATF_REQUIRE_MSG(node_black(root->rb_node), "red root");
	(void)check_subtree(root->rb_node, NULL, augmented, &count);
	ATF_REQUIRE_EQ(count, expect);

	for (p = rb_first(root); p != NULL; prev = p, p = rb_next(p)) {
		n++;
		ATF_REQUIRE(rb_prev(p) == prev);
		if (prev != NULL) {
			ATF_REQUIRE(rb_entry(prev, struct tnode, rb)->key <=
			    rb_entry(p, struct tnode, rb)->key);
		}
	}
	ATF_REQUIRE_EQ(n, expect);
	ATF_REQUIRE(rb_last(root) == prev);

	n = 0;
	rbtree_postorder_for_each_entry_safe(a, b, root, rb)
		n++;
	ATF_REQUIRE_EQ(n, expect);
}

static void
tnode_insert(struct rb_root *root, struct tnode *t, bool augmented)
{
	struct rb_node **link = &root->rb_node, *parent = NULL;

	t->maxval = t->val;
	while (*link != NULL) {
		struct tnode *pt;

		parent = *link;
		pt = rb_entry(parent, struct tnode, rb);
		if (augmented && pt->maxval < t->val)
			pt->maxval = t->val;
		link = t->key < pt->key ? &parent->rb_left : &parent->rb_right;
	}
	rb_link_node(&t->rb, parent, link);
	if (augmented)
		rb_insert_augmented(&t->rb, root, &tnode_augment);
	else
		rb_insert_color(&t->rb, root);
	t->in = true;
}

static void
random_tree(unsigned seed, bool augmented)
{
	struct rb_root root = RB_ROOT;
	int count = 0, step;

	srandom(seed);
	memset(nodes, 0, sizeof(nodes));
	for (step = 0; step < 40000; step++) {
		struct tnode *t = &nodes[random() % NNODES];

		if (!t->in) {
			t->key = random() % 500;
			t->val = random() % 100000;
			tnode_insert(&root, t, augmented);
			count++;
		} else {
			if (augmented)
				rb_erase_augmented(&t->rb, &root,
				    &tnode_augment);
			else
				rb_erase(&t->rb, &root);
			t->in = false;
			count--;
		}
		if (step % 97 == 0 || count < 20)
			check_tree(&root, count, augmented);
	}
	check_tree(&root, count, augmented);
}

ATF_TC(rbtree);
ATF_TC_HEAD(rbtree, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Random inserts/erases keep red-black invariants and order");
}
ATF_TC_BODY(rbtree, tc)
{
	unsigned seed;

	rump_init();
	rump_schedule();
	for (seed = 1; seed <= NSEEDS; seed++)
		random_tree(seed, false);
	rump_unschedule();
}

ATF_TC(rbtree_augmented);
ATF_TC_HEAD(rbtree_augmented, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Augmented trees keep subtree maxima through inserts/erases");
}
ATF_TC_BODY(rbtree_augmented, tc)
{
	unsigned seed;

	rump_init();
	rump_schedule();
	for (seed = 1; seed <= NSEEDS; seed++)
		random_tree(seed, true);
	rump_unschedule();
}

ATF_TC(rbtree_cached);
ATF_TC_HEAD(rbtree_cached, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Cached-leftmost trees keep the leftmost node right");
}
ATF_TC_BODY(rbtree_cached, tc)
{
	struct rb_root_cached root = RB_ROOT_CACHED;
	int count = 0, step;

	rump_init();
	rump_schedule();
	srandom(1);
	memset(nodes, 0, sizeof(nodes));
	for (step = 0; step < 20000; step++) {
		struct tnode *t = &nodes[random() % NNODES];

		if (!t->in) {
			struct rb_node **link = &root.rb_root.rb_node;
			struct rb_node *parent = NULL;
			bool leftmost = true;

			t->key = random() % 1000;
			while (*link != NULL) {
				parent = *link;
				if (t->key <
				    rb_entry(parent, struct tnode, rb)->key) {
					link = &parent->rb_left;
				} else {
					link = &parent->rb_right;
					leftmost = false;
				}
			}
			rb_link_node(&t->rb, parent, link);
			rb_insert_color_cached(&t->rb, &root, leftmost);
			t->in = true;
			count++;
		} else {
			rb_erase_cached(&t->rb, &root);
			t->in = false;
			count--;
		}
		ATF_REQUIRE(rb_first_cached(&root) == rb_first(&root.rb_root));
	}
	check_tree(&root.rb_root, count, false);
	rump_unschedule();
}

static struct interval_tree_node itnodes[NNODES];
static bool itin[NNODES];

static bool
overlaps(const struct interval_tree_node *x, unsigned long s, unsigned long l)
{

	return x->start <= l && s <= x->last;
}

ATF_TC(interval_tree);
ATF_TC_HEAD(interval_tree, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "Interval tree overlap queries match brute force");
}
ATF_TC_BODY(interval_tree, tc)
{
	struct rb_root_cached root = RB_ROOT_CACHED;
	int step, i;

	rump_init();
	rump_schedule();
	srandom(1);
	for (step = 0; step < 30000; step++) {
		i = random() % NNODES;
		if (!itin[i]) {
			itnodes[i].start = random() % 100000;
			itnodes[i].last = itnodes[i].start + random() % 3000;
			interval_tree_insert(&itnodes[i], &root);
			itin[i] = true;
		} else {
			interval_tree_remove(&itnodes[i], &root);
			itin[i] = false;
		}
		if (step % 13 == 0) {
			unsigned long s = random() % 104000;
			unsigned long l = s + random() % 5000;
			unsigned long prevstart = 0;
			struct interval_tree_node *x;
			int expect = 0, got = 0, j;

			for (j = 0; j < NNODES; j++) {
				if (itin[j] && overlaps(&itnodes[j], s, l))
					expect++;
			}
			for (x = interval_tree_iter_first(&root, s, l); x != NULL;
			     x = interval_tree_iter_next(x, s, l)) {
				ATF_REQUIRE_MSG(overlaps(x, s, l),
				    "returned [%lu,%lu] for query [%lu,%lu]",
				    x->start, x->last, s, l);
				ATF_REQUIRE(x->start >= prevstart);
				prevstart = x->start;
				got++;
			}
			ATF_REQUIRE_EQ_MSG(got, expect,
			    "query [%lu,%lu]: %d found, %d expected",
			    s, l, got, expect);
		}
	}
	rump_unschedule();
}

/*
 * The case the old rb_tree(3)-based interval tree got wrong: an
 * interval starting before the query must still be found.
 */
ATF_TC(interval_tree_starts_before);
ATF_TC_HEAD(interval_tree_starts_before, tc)
{

	atf_tc_set_md_var(tc, "descr",
	    "An interval starting before the query range is found");
}
ATF_TC_BODY(interval_tree_starts_before, tc)
{
	struct rb_root_cached root = RB_ROOT_CACHED;
	struct interval_tree_node a = { .start = 0, .last = 100 };

	rump_init();
	rump_schedule();
	interval_tree_insert(&a, &root);
	ATF_REQUIRE(interval_tree_iter_first(&root, 50, 60) == &a);
	ATF_REQUIRE(interval_tree_iter_first(&root, 100, 200) == &a);
	ATF_REQUIRE(interval_tree_iter_first(&root, 101, 200) == NULL);
	interval_tree_remove(&a, &root);
	rump_unschedule();
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, rbtree);
	ATF_TP_ADD_TC(tp, rbtree_augmented);
	ATF_TP_ADD_TC(tp, rbtree_cached);
	ATF_TP_ADD_TC(tp, interval_tree);
	ATF_TP_ADD_TC(tp, interval_tree_starts_before);

	return atf_no_error();
}
