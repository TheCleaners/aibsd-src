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
 * Kernel-side tests of the drm2 Linux dma_fence emulation
 * (linux_dma_fence.c); see drm_linux_tests.h.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/kthread.h>
#include <sys/systm.h>

#include <linux/tasklet.h>
#include <linux/device.h>
#include <linux/dma-fence.h>
#include <linux/dma-fence-array.h>
#include <linux/dma-fence-chain.h>
#include <linux/dma-fence-unwrap.h>
#include <linux/idr.h>
#include <linux/fs.h>
#include <linux/irq_work.h>
#include <linux/hwmon.h>
#include <linux/sched.h>
#include <linux/sysfs.h>
#include <linux/workqueue.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/slab.h>

#include <linux/static_init_netbsd.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

static const char *
test_name(struct dma_fence *f)
{

	return "test";
}

/* No release: freed with dma_fence_free, and detaches on signal.  */
static const struct dma_fence_ops test_ops = {
	.get_driver_name = test_name,
	.get_timeline_name = test_name,
};

static struct dma_fence *
new_fence(spinlock_t *lock, uint64_t seqno, bool seq64)
{
	struct dma_fence *f = kzalloc(sizeof(*f), GFP_KERNEL);

	if (seq64)
		dma_fence_init64(f, &test_ops, lock, 1, seqno);
	else
		dma_fence_init(f, &test_ops, lock, 1, seqno);
	return f;
}

void
drm_linux_test_setup(void)
{
	static bool done;

	if (done)
		return;
	LINUX_STATIC_INIT_RUN();	/* first, as linux_module.c does */
	linux_rcu_gc_init();
	linux_bus_init();
	linux_workqueue_init();
	linux_sched_init();
	linux_file_init();
	linux_idr_module_init();
	linux_sysfs_init();
	linux_hwmon_init();
	linux_irq_work_init();
	linux_tasklets_init();
	linux_dma_fences_init();
	done = true;
}

struct cbrec {
	struct dma_fence_cb	cb;
	int			order;
	bool			locked;
};
static volatile unsigned cbseq;

static void
record_cb(struct dma_fence *f, struct dma_fence_cb *cb)
{
	struct cbrec *r = container_of(cb, struct cbrec, cb);

	r->order = atomic_inc_uint_nv(&cbseq);
	r->locked = spin_is_locked(dma_fence_spinlock(f));
}

const char *
drm_linux_test_fence_callbacks(void)
{
	struct dma_fence *f;
	struct cbrec r[4];
	int i;

	drm_linux_test_setup();
	f = new_fence(NULL, 1, false);	/* inline lock */
	cbseq = 0;
	for (i = 0; i < 4; i++) {
		r[i].order = 0;
		CHECK(dma_fence_add_callback(f, &r[i].cb, record_cb) == 0);
	}
	/* Removing a queued callback works, and it is not run.  */
	CHECK(dma_fence_remove_callback(f, &r[2].cb));
	CHECK(!dma_fence_is_signaled(f));
	dma_fence_signal(f);
	CHECK(dma_fence_is_signaled(f));
	CHECK(r[0].order == 1 && r[1].order == 2 && r[3].order == 3);
	CHECK(r[2].order == 0);
	CHECK(r[0].locked && r[1].locked && r[3].locked);
	/* After signalling: adding fails, removing reports nothing.  */
	CHECK(dma_fence_add_callback(f, &r[2].cb, record_cb) == -ENOENT);
	CHECK(!dma_fence_remove_callback(f, &r[2].cb));
	CHECK(!dma_fence_remove_callback(f, &r[0].cb));
	dma_fence_put(f);
	return NULL;
}

/*
 * i915 signals its fences itself, many at a time: it takes the callbacks
 * away with list_replace, which leaves the head pointing at them, and
 * calls them.  Releasing the fence after that is fine.
 */
const char *
drm_linux_test_fence_by_hand(void)
{
	struct dma_fence *f;
	struct dma_fence_cb *cb, *next;
	struct list_head cbs;
	struct cbrec r[2];
	int i;

	drm_linux_test_setup();
	f = new_fence(NULL, 1, false);
	cbseq = 0;
	for (i = 0; i < 2; i++) {
		r[i].order = 0;
		CHECK(dma_fence_add_callback(f, &r[i].cb, record_cb) == 0);
	}
	spin_lock_irq(dma_fence_spinlock(f));
	CHECK(!test_and_set_bit(DMA_FENCE_FLAG_SIGNALED_BIT, &f->flags));
	list_replace(&f->cb_list, &cbs);
	f->timestamp = ktime_get();
	set_bit(DMA_FENCE_FLAG_TIMESTAMP_BIT, &f->flags);
	list_for_each_entry_safe(cb, next, &cbs, node) {
		INIT_LIST_HEAD(&cb->node);
		cb->func(f, cb);
	}
	spin_unlock_irq(dma_fence_spinlock(f));
	CHECK(r[0].order == 1 && r[1].order == 2);
	CHECK(dma_fence_is_signaled(f));
	CHECK(!list_empty(&f->cb_list));	/* as it was left */
	CHECK(dma_fence_wait(f, false) == 0);
	CHECK(!dma_fence_remove_callback(f, &r[0].cb));
	dma_fence_put(f);
	return NULL;
}

const char *
drm_linux_test_fence_status(void)
{
	struct dma_fence *f, *g;
	spinlock_t lock;
	ktime_t ts;

	drm_linux_test_setup();
	spin_lock_init(&lock);
	f = new_fence(&lock, 1, false);	/* external lock */
	g = new_fence(&lock, 2, false);
	CHECK(dma_fence_spinlock(f) == &lock);
	CHECK(dma_fence_was_initialized(f));
	CHECK(dma_fence_get_status(f) == 0);
	dma_fence_set_error(f, -EIO);
	CHECK(!dma_fence_check_and_signal(f));	/* newly signalled */
	CHECK(dma_fence_check_and_signal(f));	/* already */
	CHECK(dma_fence_get_status(f) == -EIO);

	ts = ktime_set(1234, 5678);
	dma_fence_signal_timestamp(g, ts);
	CHECK(dma_fence_get_status(g) == 1);
	CHECK(ktime_compare(dma_fence_timestamp(g), ts) == 0);
	dma_fence_signal(g);			/* no effect a second time */
	CHECK(ktime_compare(dma_fence_timestamp(g), ts) == 0);

	/* No release op: detached from its ops after signalling.  */
	rcu_read_lock();
	CHECK(strcmp(dma_fence_driver_name(g), "detached-driver") == 0);
	rcu_read_unlock();

	dma_fence_put(f);
	dma_fence_put(g);
	rcu_barrier();
	spin_lock_destroy(&lock);
	return NULL;
}

const char *
drm_linux_test_fence_seqno(void)
{
	struct dma_fence *a, *b, *c, *d;

	drm_linux_test_setup();
	/* 32-bit: 1 comes after 0xffffffff (wraparound).  */
	a = new_fence(NULL, 1, false);
	b = new_fence(NULL, 0xffffffffu, false);
	CHECK(dma_fence_is_later(a, b));
	CHECK(!dma_fence_is_later(b, a));
	CHECK(!dma_fence_is_later(a, a));
	CHECK(dma_fence_is_later_or_same(a, a));
	CHECK(dma_fence_later(a, b) == a);
	/* 64-bit: no wraparound.  */
	c = new_fence(NULL, 1, true);
	d = new_fence(NULL, 0xffffffffu, true);
	CHECK(dma_fence_is_later(d, c));
	CHECK(!dma_fence_is_later(c, d));
	dma_fence_put(a);
	dma_fence_put(b);
	dma_fence_put(c);
	dma_fence_put(d);
	return NULL;
}

const char *
drm_linux_test_fence_stubs(void)
{
	struct dma_fence *s, *p;
	ktime_t ts = ktime_set(42, 0);

	drm_linux_test_setup();
	s = dma_fence_get_stub();
	CHECK(dma_fence_is_signaled(s));
	dma_fence_put(s);
	p = dma_fence_allocate_private_stub(ts);
	CHECK(p != NULL);
	CHECK(dma_fence_is_signaled(p));
	CHECK(ktime_compare(dma_fence_timestamp(p), ts) == 0);
	CHECK(p != dma_fence_get_stub());
	dma_fence_put(dma_fence_get_stub());
	dma_fence_put(p);
	return NULL;
}

struct signaller {
	struct dma_fence	*fence;
	int			delay;		/* ticks */
};

static void
signaller(void *cookie)
{
	struct signaller *s = cookie;

	kpause("fsig", false, s->delay, NULL);
	dma_fence_signal(s->fence);
	kthread_exit(0);
}

static int
start_signaller(struct signaller *s, struct lwp **lp)
{

	return kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
	    signaller, s, lp, "fsig");
}

const char *
drm_linux_test_fence_wait(void)
{
	struct dma_fence *f;
	struct signaller s;
	struct lwp *l;
	long ret;

	drm_linux_test_setup();
	f = new_fence(NULL, 1, false);
	/* Times out: 0.  */
	CHECK(dma_fence_wait_timeout(f, false, 1) == 0);
	/* Polling an unsignalled fence: 0.  */
	CHECK(dma_fence_wait_timeout(f, false, 0) == 0);
	/* Signalled by another thread while we wait forever.  */
	s.fence = f;
	s.delay = 2;
	CHECK(start_signaller(&s, &l) == 0);
	ret = dma_fence_wait_timeout(f, false, MAX_SCHEDULE_TIMEOUT);
	CHECK(ret > 0);
	CHECK(kthread_join(l) == 0);
	/* Already signalled: returns time left, at least 1.  */
	CHECK(dma_fence_wait_timeout(f, false, 0) >= 1);
	CHECK(dma_fence_wait_timeout(f, false, 100) >= 1);
	dma_fence_put(f);
	return NULL;
}

/*
 * dma_fence_wait_any_timeout used to check the wrong (out-of-range)
 * array element after waking.
 */
const char *
drm_linux_test_fence_wait_any(void)
{
	struct dma_fence *f[3];
	struct signaller s;
	struct lwp *l;
	uint32_t idx = UINT32_MAX;
	long ret;
	int i;

	drm_linux_test_setup();
	for (i = 0; i < 3; i++)
		f[i] = new_fence(NULL, i + 1, false);
	CHECK(dma_fence_wait_any_timeout(f, 3, false, 1, &idx) == 0);
	s.fence = f[1];
	s.delay = 2;
	CHECK(start_signaller(&s, &l) == 0);
	ret = dma_fence_wait_any_timeout(f, 3, false, MAX_SCHEDULE_TIMEOUT,
	    &idx);
	CHECK(kthread_join(l) == 0);
	CHECK(ret > 0);
	CHECK(idx == 1);
	for (i = 0; i < 3; i++)
		dma_fence_put(f[i]);
	return NULL;
}

/*
 * Many threads add callbacks while one signals: every add that
 * succeeded runs exactly once, and none that failed runs.
 */
#define	NADDERS		8
#define	NPERADDER	200

struct stress {
	struct dma_fence	*fence;
	struct cbrec		rec[NPERADDER];
	int			added[NPERADDER];
};

static volatile unsigned stress_runs;

static void
stress_cb(struct dma_fence *f, struct dma_fence_cb *cb)
{
	struct cbrec *r = container_of(cb, struct cbrec, cb);

	r->order++;
	atomic_inc_uint(&stress_runs);
}

static void
adder(void *cookie)
{
	struct stress *st = cookie;
	int i;

	for (i = 0; i < NPERADDER; i++) {
		st->rec[i].order = 0;
		st->added[i] = dma_fence_add_callback(st->fence,
		    &st->rec[i].cb, stress_cb);
	}
	kthread_exit(0);
}

const char *
drm_linux_test_fence_stress(void)
{
	static struct stress st[NADDERS];
	struct lwp *l[NADDERS], *sl;
	struct signaller s;
	struct dma_fence *f;
	unsigned expected = 0;
	int i, j;

	drm_linux_test_setup();
	f = new_fence(NULL, 1, false);
	stress_runs = 0;
	s.fence = f;
	s.delay = 1;
	for (i = 0; i < NADDERS; i++) {
		st[i].fence = f;
		CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN,
			NULL, adder, &st[i], &l[i], "fadd") == 0);
	}
	CHECK(start_signaller(&s, &sl) == 0);
	for (i = 0; i < NADDERS; i++)
		CHECK(kthread_join(l[i]) == 0);
	CHECK(kthread_join(sl) == 0);

	for (i = 0; i < NADDERS; i++) {
		for (j = 0; j < NPERADDER; j++) {
			if (st[i].added[j] == 0) {
				CHECK(st[i].rec[j].order == 1);
				expected++;
			} else {
				CHECK(st[i].added[j] == -ENOENT);
				CHECK(st[i].rec[j].order == 0);
			}
		}
	}
	CHECK(stress_runs == expected);
	dma_fence_put(f);
	return NULL;
}

/*
 * Unwrapping containers (a chain whose newer link holds an array),
 * deduplication per context, and merging: signalled fences left out,
 * one fence per context kept (the later), a single remaining fence
 * returned itself, none remaining a signalled stub.
 */
static struct dma_fence *
ctx_fence(spinlock_t *lock, uint64_t context, uint64_t seqno)
{
	struct dma_fence *f = kzalloc(sizeof(*f), GFP_KERNEL);

	dma_fence_init(f, &test_ops, lock, context, seqno);
	return f;
}

const char *
drm_linux_test_fence_unwrap(void)
{
	static spinlock_t lock;
	struct dma_fence *a1, *a2, *b1, *c1, **elems, *seen[4], *f, *m;
	struct dma_fence_array *arr;
	struct dma_fence_chain *link1, *link2;
	struct dma_fence_unwrap cursor;
	uint64_t ctx;
	int n;

	drm_linux_test_setup();
	spin_lock_init(&lock);
	ctx = dma_fence_context_alloc(3);
	a1 = ctx_fence(&lock, ctx, 1);
	a2 = ctx_fence(&lock, ctx, 2);
	b1 = ctx_fence(&lock, ctx + 1, 1);
	c1 = ctx_fence(&lock, ctx + 2, 1);

	/* chain: link2 (array of a1, b1) -> link1 (a2) */
	elems = kmalloc_array(2, sizeof(*elems), GFP_KERNEL);
	elems[0] = dma_fence_get(a1);
	elems[1] = dma_fence_get(b1);
	arr = dma_fence_array_create(2, elems, dma_fence_context_alloc(1), 1);
	CHECK(arr != NULL);
	link1 = dma_fence_chain_alloc();
	dma_fence_chain_init(link1, NULL, dma_fence_get(a2), 1);
	link2 = dma_fence_chain_alloc();
	dma_fence_chain_init(link2, &link1->base, &arr->base, 2);

	n = 0;
	dma_fence_unwrap_for_each(f, &cursor, &link2->base) {
		CHECK(n < 4);
		seen[n++] = f;
	}
	CHECK(n == 3);
	CHECK(seen[0] == a1 && seen[1] == b1 && seen[2] == a2);

	/* Dedup: a1 and a2 share a context, the later (a2) stays.  */
	elems = kmalloc_array(3, sizeof(*elems), GFP_KERNEL);
	elems[0] = dma_fence_get(a2);
	elems[1] = dma_fence_get(b1);
	elems[2] = dma_fence_get(a1);
	n = dma_fence_dedup_array(elems, 3);
	CHECK(n == 2);
	CHECK((elems[0] == a2 && elems[1] == b1) ||
	    (elems[0] == b1 && elems[1] == a2));
	dma_fence_put(elems[0]);
	dma_fence_put(elems[1]);
	kfree(elems);

	/* Merge the chain with c1: a2 (a1 deduped), b1, c1 in an array.  */
	m = dma_fence_unwrap_merge(&link2->base, c1);
	CHECK(m != NULL);
	CHECK(to_dma_fence_array(m) != NULL);
	CHECK(to_dma_fence_array(m)->num_fences == 3);
	CHECK(!dma_fence_is_signaled(m));
	dma_fence_signal(a1);
	dma_fence_signal(a2);
	dma_fence_signal(b1);
	CHECK(!dma_fence_is_signaled(m));
	dma_fence_signal(c1);
	CHECK(dma_fence_is_signaled(m));
	dma_fence_put(m);

	/* All signalled: a signalled stub.  One left: that fence.  */
	m = dma_fence_unwrap_merge(&link2->base, c1);
	CHECK(m != NULL && dma_fence_is_signaled(m));
	dma_fence_put(m);
	f = ctx_fence(&lock, ctx + 2, 5);
	m = dma_fence_unwrap_merge(c1, f);
	CHECK(m == f);
	dma_fence_put(m);
	dma_fence_signal(f);
	dma_fence_put(f);

	dma_fence_put(&link2->base);
	dma_fence_put(a1);
	dma_fence_put(a2);
	dma_fence_put(b1);
	dma_fence_put(c1);
	return NULL;
}

/*
 * Waiting for a chain: the callback runs once every link's fence has
 * signalled, in whatever order they do, and not before.
 */
static volatile unsigned chain_called;

static void
chain_cb(struct dma_fence *f, struct dma_fence_cb *cb)
{

	atomic_inc_uint(&chain_called);
}

static bool
chain_called_within(int ticks)
{

	while (chain_called == 0 && ticks-- > 0)
		kpause("chaincb", false, 1, NULL);
	return chain_called != 0;
}

const char *
drm_linux_test_fence_chain_wait(void)
{
	struct dma_fence *a, *b;
	struct dma_fence_chain *link1, *link2;
	struct dma_fence_cb cb;
	int newer_first;

	drm_linux_test_setup();
	for (newer_first = 0; newer_first < 2; newer_first++) {
		a = new_fence(NULL, 1, false);
		b = new_fence(NULL, 2, false);
		link1 = dma_fence_chain_alloc();
		dma_fence_chain_init(link1, NULL, dma_fence_get(a), 1);
		link2 = dma_fence_chain_alloc();
		dma_fence_chain_init(link2, &link1->base, dma_fence_get(b), 2);

		chain_called = 0;
		CHECK(dma_fence_add_callback(&link2->base, &cb, chain_cb)
		    == 0);
		CHECK(!chain_called_within(3));

		dma_fence_signal(newer_first ? b : a);
		CHECK(!chain_called_within(5));
		CHECK(!dma_fence_is_signaled(&link2->base));

		dma_fence_signal(newer_first ? a : b);
		CHECK(chain_called_within(500));
		CHECK(dma_fence_is_signaled(&link2->base));
		CHECK(chain_called == 1);

		/* Nothing left to wait for.  */
		CHECK(dma_fence_add_callback(&link2->base, &cb, chain_cb)
		    == -ENOENT);

		dma_fence_put(&link2->base);
		/* The chain has let go of the fences.  */
		CHECK(kref_read(&a->refcount) == 1);
		CHECK(kref_read(&b->refcount) == 1);
		dma_fence_put(a);
		dma_fence_put(b);
	}
	return NULL;
}
