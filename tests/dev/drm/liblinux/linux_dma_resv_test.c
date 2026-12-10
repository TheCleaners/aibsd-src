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
 * Kernel-side tests of the drm2 Linux reservation objects and fence
 * arrays (linux_dma_resv.c, linux_dma_fence_array.c); see
 * drm_linux_tests.h.
 */

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/kthread.h>
#include <sys/proc.h>
#include <sys/systm.h>

#include <linux/dma-fence.h>
#include <linux/dma-fence-array.h>
#include <linux/dma-resv.h>
#include <linux/errno.h>
#include <linux/kref.h>
#include <linux/sched.h>
#include <linux/slab.h>

#include "drm_linux_tests.h"

#define	CHECK(cond)							      \
	do {								      \
		if (!(cond))						      \
			return __FILE__ ":" ___STRING(__LINE__) ": " #cond;   \
	} while (0)

/*
 * Test fences: a liveness magic, cleared on release, and a count of
 * live fences.  A reader that gets a reference to a released fence, or
 * any reference leaked or dropped twice, shows up as a bad magic, a
 * nonzero count at the end, or a KASSERT in the fence code.
 */
#define	TF_LIVE		0x6c697665u
#define	TF_DEAD		0x64656164u

struct tfence {
	struct dma_fence	base;	/* first: freed with kfree */
	volatile unsigned	magic;
};

static volatile unsigned tf_live;

static const char *
tf_name(struct dma_fence *f)
{

	return "resvtest";
}

static void
tf_release(struct dma_fence *f)
{
	struct tfence *tf = container_of(f, struct tfence, base);

	KASSERT(tf->magic == TF_LIVE);
	tf->magic = TF_DEAD;
	atomic_dec_uint(&tf_live);
	dma_fence_free(f);
}

static const struct dma_fence_ops tf_ops = {
	.get_driver_name = tf_name,
	.get_timeline_name = tf_name,
	.release = tf_release,
};

static struct dma_fence *
tf_new(uint64_t context, uint64_t seqno)
{
	struct tfence *tf = kzalloc(sizeof(*tf), GFP_KERNEL);

	tf->magic = TF_LIVE;
	atomic_inc_uint(&tf_live);
	dma_fence_init(&tf->base, &tf_ops, NULL, context, seqno);
	return &tf->base;
}

/* The fence is one we can use: live and referenced.  */
static bool
tf_ok(struct dma_fence *f)
{

	if (kref_read(&f->refcount) == 0)
		return false;
	if (atomic_load_relaxed(&f->ops) == &tf_ops)
		return container_of(f, struct tfence, base)->magic == TF_LIVE;
	return dma_fence_is_array(f);
}

/* Lock without a ww_acquire_ctx; cannot fail.  */
static void
lock(struct dma_resv *obj)
{

	(void)dma_resv_lock(obj, NULL);
}

/* Fences of obj visible to `usage', counted with the lock held.  */
static unsigned
count_locked(struct dma_resv *obj, enum dma_resv_usage usage)
{
	struct dma_resv_iter cursor;
	struct dma_fence *f;
	unsigned n = 0;

	dma_resv_for_each_fence(&cursor, obj, usage, f)
		n++;
	return n;
}

/* Unsignalled fences of obj visible to `usage', counted without it.  */
static unsigned
count_unlocked(struct dma_resv *obj, enum dma_resv_usage usage)
{
	struct dma_resv_iter cursor;
	struct dma_fence *f;
	unsigned n = 0;

	dma_resv_iter_begin(&cursor, obj, usage);
	dma_resv_for_each_fence_unlocked(&cursor, f) {
		if (dma_resv_iter_is_restarted(&cursor))
			n = 0;
		n++;
	}
	dma_resv_iter_end(&cursor);
	return n;
}

/*
 * Which entries add_fence replaces, usage filtering, snapshots,
 * waiting, replace/copy, and list growth.
 */
const char *
drm_linux_test_resv_basic(void)
{
	struct dma_resv obj, dst;
	struct dma_fence *f1, *f2, *f3, *f4, *f5, *rep, *s;
	struct dma_fence **fences;
	struct dma_fence *f, *g[8];
	struct dma_resv_iter cursor;
	unsigned n, i, idx;
	uint64_t ca, cb, cr;

	drm_linux_test_setup();
	tf_live = 0;
	ca = dma_fence_context_alloc(3);
	cb = ca + 1;
	cr = ca + 2;

	dma_resv_init(&obj);
	CHECK(count_unlocked(&obj, DMA_RESV_USAGE_BOOKKEEP) == 0);
	CHECK(dma_resv_test_signaled(&obj, DMA_RESV_USAGE_BOOKKEEP));

	lock(&obj);
	CHECK(dma_resv_held(&obj));
	CHECK(dma_resv_reserve_fences(&obj, 4) == 0);
	f1 = tf_new(ca, 1);
	f2 = tf_new(ca, 2);
	f3 = tf_new(cb, 1);
	f4 = tf_new(ca, 3);
	dma_resv_add_fence(&obj, f1, DMA_RESV_USAGE_WRITE);
	CHECK(kref_read(&f1->refcount) == 2);
	/* Same context, later: replaces f1, dropping its reference.  */
	dma_resv_add_fence(&obj, f2, DMA_RESV_USAGE_WRITE);
	CHECK(kref_read(&f1->refcount) == 1);
	CHECK(count_locked(&obj, DMA_RESV_USAGE_BOOKKEEP) == 1);
	/* Other context: appended.  */
	dma_resv_add_fence(&obj, f3, DMA_RESV_USAGE_READ);
	/* Same context but weaker usage than the entry: appended.  */
	dma_resv_add_fence(&obj, f4, DMA_RESV_USAGE_BOOKKEEP);
	CHECK(count_locked(&obj, DMA_RESV_USAGE_KERNEL) == 0);
	CHECK(count_locked(&obj, DMA_RESV_USAGE_WRITE) == 1);
	CHECK(count_locked(&obj, DMA_RESV_USAGE_READ) == 2);
	CHECK(count_locked(&obj, DMA_RESV_USAGE_BOOKKEEP) == 3);
	n = 0;
	dma_resv_for_each_fence(&cursor, &obj, DMA_RESV_USAGE_BOOKKEEP, f) {
		if (f == f2)
			CHECK(dma_resv_iter_usage(&cursor) ==
			    DMA_RESV_USAGE_WRITE);
		if (f == f4)
			CHECK(dma_resv_iter_usage(&cursor) ==
			    DMA_RESV_USAGE_BOOKKEEP);
		n++;
	}
	CHECK(n == 3);
	dma_resv_unlock(&obj);
	CHECK(!dma_resv_is_locked(&obj));

	/* The same, without the lock.  */
	CHECK(count_unlocked(&obj, DMA_RESV_USAGE_WRITE) == 1);
	CHECK(count_unlocked(&obj, DMA_RESV_USAGE_READ) == 2);
	CHECK(count_unlocked(&obj, DMA_RESV_USAGE_BOOKKEEP) == 3);
	CHECK(dma_resv_get_fences(&obj, DMA_RESV_USAGE_READ, &n,
		&fences) == 0);
	CHECK(n == 2);
	for (i = 0; i < n; i++) {
		CHECK(fences[i] == f2 || fences[i] == f3);
		dma_fence_put(fences[i]);
	}
	kfree(fences);

	/* Signalled fences drop out of unlocked iteration.  */
	CHECK(!dma_resv_test_signaled(&obj, DMA_RESV_USAGE_WRITE));
	CHECK(dma_resv_wait_timeout(&obj, DMA_RESV_USAGE_WRITE, false, 0)
	    == 0);
	CHECK(dma_resv_wait_timeout(&obj, DMA_RESV_USAGE_WRITE, false, 1)
	    == 0);
	dma_fence_signal(f2);
	CHECK(dma_resv_test_signaled(&obj, DMA_RESV_USAGE_WRITE));
	CHECK(!dma_resv_test_signaled(&obj, DMA_RESV_USAGE_READ));
	CHECK(dma_resv_wait_timeout(&obj, DMA_RESV_USAGE_WRITE, false, 0)
	    == 1);
	CHECK(dma_resv_wait_timeout(&obj, DMA_RESV_USAGE_WRITE, false, 100)
	    > 0);
	CHECK(count_unlocked(&obj, DMA_RESV_USAGE_BOOKKEEP) == 2);
	CHECK(dma_resv_get_fences(&obj, DMA_RESV_USAGE_WRITE, &n,
		&fences) == 0);
	CHECK(n == 0 && fences == NULL);

	/* Singleton: the fence itself if one, else an array.  */
	CHECK(dma_resv_get_singleton(&obj, DMA_RESV_USAGE_WRITE, &s) == 0);
	CHECK(s == NULL);
	CHECK(dma_resv_get_singleton(&obj, DMA_RESV_USAGE_READ, &s) == 0);
	CHECK(s == f3);
	dma_fence_put(s);
	CHECK(dma_resv_get_singleton(&obj, DMA_RESV_USAGE_BOOKKEEP, &s) == 0);
	CHECK(s != NULL && dma_fence_is_array(s));
	CHECK(to_dma_fence_array(s)->num_fences == 2);
	CHECK(!dma_fence_match_context(s, ca));
	n = 0;
	dma_fence_array_for_each(f, idx, s)
		n++;
	CHECK(n == 2 && idx == 2);
	CHECK(!dma_fence_is_signaled(s));
	dma_fence_set_error(f3, -EIO);
	dma_fence_signal(f3);
	CHECK(!dma_fence_is_signaled(s));
	dma_fence_signal(f4);
	CHECK(dma_fence_wait_timeout(s, false, 100) > 0);
	CHECK(dma_fence_get_status(s) == -EIO);
	dma_fence_put(s);
	CHECK(dma_resv_test_signaled(&obj, DMA_RESV_USAGE_BOOKKEEP));

	/* A signalled entry is reused by the next add.  */
	lock(&obj);
	n = count_locked(&obj, DMA_RESV_USAGE_BOOKKEEP);
	CHECK(dma_resv_reserve_fences(&obj, 1) == 0);
	f5 = tf_new(cr, 1);
	dma_resv_add_fence(&obj, f5, DMA_RESV_USAGE_KERNEL);
	CHECK(count_locked(&obj, DMA_RESV_USAGE_BOOKKEEP) == n);
	CHECK(count_locked(&obj, DMA_RESV_USAGE_KERNEL) == 1);

	/* Growing the list leaves the signalled fences behind.  */
	for (i = 0; i < __arraycount(g); i++)
		g[i] = tf_new(dma_fence_context_alloc(1), 1);
	CHECK(dma_resv_reserve_fences(&obj, 64) == 0);
	CHECK(count_locked(&obj, DMA_RESV_USAGE_BOOKKEEP) == 1);
	for (i = 0; i < __arraycount(g); i++)
		dma_resv_add_fence(&obj, g[i], DMA_RESV_USAGE_READ);
	CHECK(count_locked(&obj, DMA_RESV_USAGE_BOOKKEEP) == 9);

	/* Replace every fence of a context.  */
	rep = tf_new(dma_fence_context_alloc(1), 1);
	dma_resv_replace_fences(&obj, g[0]->context, rep,
	    DMA_RESV_USAGE_BOOKKEEP);
	CHECK(kref_read(&g[0]->refcount) == 1);
	CHECK(count_locked(&obj, DMA_RESV_USAGE_READ) == 8);
	dma_resv_unlock(&obj);

	/* Copy the unsignalled fences, with their usages.  */
	dma_resv_init(&dst);
	lock(&dst);
	CHECK(dma_resv_reserve_fences(&dst, 1) == 0);
	dma_resv_add_fence(&dst, f1, DMA_RESV_USAGE_WRITE);
	CHECK(dma_resv_copy_fences(&dst, &obj) == 0);
	CHECK(count_locked(&dst, DMA_RESV_USAGE_KERNEL) == 1);
	CHECK(count_locked(&dst, DMA_RESV_USAGE_READ) == 8);
	CHECK(count_locked(&dst, DMA_RESV_USAGE_BOOKKEEP) == 9);
	CHECK(kref_read(&f1->refcount) == 1);
	dma_resv_unlock(&dst);
	dma_resv_fini(&dst);

	dma_resv_fini(&obj);
	for (i = 0; i < __arraycount(g); i++) {
		dma_fence_signal(g[i]);
		dma_fence_put(g[i]);
	}
	dma_fence_signal(rep);
	dma_fence_signal(f5);
	dma_fence_signal(f1);
	dma_fence_put(rep);
	dma_fence_put(f1);
	dma_fence_put(f2);
	dma_fence_put(f3);
	dma_fence_put(f4);
	dma_fence_put(f5);
	CHECK(tf_live == 0);
	return NULL;
}

/*
 * A lockless walk that sleeps while the list it remembers is replaced
 * and freed, and a later list gets the same memory: the walk must see
 * that the list is another one and start over, not go on at its old
 * place in it.
 */
const char *
drm_linux_test_resv_reuse(void)
{
	struct dma_resv obj, empty;
	struct dma_fence *f[3], *g[3], *x;
	struct dma_resv_iter cursor;
	struct dma_resv_list *first;
	uint64_t c;
	unsigned i, try;
	bool again = false;

	drm_linux_test_setup();
	tf_live = 0;
	c = dma_fence_context_alloc(6);

	dma_resv_init(&obj);
	dma_resv_init(&empty);

	/*
	 * Lists are freed by another thread, and an allocator may keep
	 * what a thread frees for that thread: fill such a cache first,
	 * so that what is freed later can come back to this one.
	 */
	for (i = 0; i < 32; i++) {
		lock(&obj);
		CHECK(dma_resv_reserve_fences(&obj, 4) == 0);
		CHECK(dma_resv_copy_fences(&obj, &empty) == 0);
		dma_resv_unlock(&obj);
	}
	rcu_barrier();

	lock(&obj);
	CHECK(dma_resv_reserve_fences(&obj, 4) == 0);
	for (i = 0; i < 3; i++) {
		f[i] = tf_new(c + i, 1);
		dma_resv_add_fence(&obj, f[i], DMA_RESV_USAGE_WRITE);
	}
	first = obj.fences;
	dma_resv_unlock(&obj);

	dma_resv_iter_begin(&cursor, &obj, DMA_RESV_USAGE_BOOKKEEP);
	CHECK(dma_resv_iter_first_unlocked(&cursor) == f[0]);
	CHECK(dma_resv_iter_next_unlocked(&cursor) == f[1]);

	/* Until a new list of the first one's size has its address.  */
	for (try = 0; try < 64 && !again; try++) {
		lock(&obj);
		CHECK(dma_resv_reserve_fences(&obj, 8) == 0);
		dma_resv_unlock(&obj);
		rcu_barrier();		/* the list before is freed */
		lock(&obj);
		CHECK(dma_resv_copy_fences(&obj, &empty) == 0);
		CHECK(dma_resv_reserve_fences(&obj, 4) == 0);
		again = (obj.fences == first);
		if (again) {
			for (i = 0; i < 3; i++) {
				g[i] = tf_new(c + 3 + i, 1);
				dma_resv_add_fence(&obj, g[i],
				    DMA_RESV_USAGE_WRITE);
			}
		}
		dma_resv_unlock(&obj);
		rcu_barrier();
	}

	if (again) {
		x = dma_resv_iter_next_unlocked(&cursor);
		CHECK(dma_resv_iter_is_restarted(&cursor));
		CHECK(x == g[0]);
		CHECK(dma_resv_iter_next_unlocked(&cursor) == g[1]);
		CHECK(dma_resv_iter_next_unlocked(&cursor) == g[2]);
		CHECK(dma_resv_iter_next_unlocked(&cursor) == NULL);
	} else {
		printf("resv_reuse: the allocator gave no list its old "
		    "address back; nothing tested\n");
	}
	dma_resv_iter_end(&cursor);

	for (i = 0; i < 3; i++) {
		dma_fence_signal(f[i]);
		dma_fence_put(f[i]);
		if (again) {
			dma_fence_signal(g[i]);
			dma_fence_put(g[i]);
		}
	}
	dma_resv_fini(&obj);
	dma_resv_fini(&empty);
	rcu_barrier();
	CHECK(tf_live == 0);
	return NULL;
}

/*
 * Fence arrays.
 */

struct sigthread {
	struct dma_fence	**fences;
	unsigned		first, step, n;
};

static void
sigthread(void *cookie)
{
	struct sigthread *st = cookie;
	unsigned i;

	for (i = st->first; i < st->n; i += st->step)
		dma_fence_signal(st->fences[i]);
	kthread_exit(0);
}

#define	NMEMBERS	256
#define	NSIGTHREADS	4

const char *
drm_linux_test_fence_array(void)
{
	struct dma_fence_array *array;
	struct dma_fence **fences, *f, *single;
	struct sigthread st[NSIGTHREADS];
	struct lwp *l[NSIGTHREADS];
	unsigned i, idx, round;
	uint64_t ctx;

	drm_linux_test_setup();
	tf_live = 0;

	/* Not an array: NULL, and for_each visits the fence itself.  */
	single = tf_new(dma_fence_context_alloc(1), 1);
	CHECK(!dma_fence_is_array(single));
	CHECK(to_dma_fence_array(single) == NULL);
	CHECK(to_dma_fence_array(NULL) == NULL);
	idx = 99;
	dma_fence_array_for_each(f, idx, single)
		CHECK(f == single);
	CHECK(idx == 1);
	CHECK(dma_fence_match_context(single, single->context));

	/* Members signalled before signalling is enabled; first error.  */
	ctx = dma_fence_context_alloc(1);
	fences = kcalloc(3, sizeof(*fences), GFP_KERNEL);
	for (i = 0; i < 3; i++)
		fences[i] = tf_new(ctx, i + 1);
	array = dma_fence_array_create(3, fences, dma_fence_context_alloc(1),
	    7);
	CHECK(array != NULL);
	CHECK(dma_fence_is_array(&array->base));
	CHECK(to_dma_fence_array(&array->base) == array);
	CHECK(array->base.seqno == 7);
	CHECK(dma_fence_match_context(&array->base, ctx));
	dma_fence_set_error(fences[1], -EINVAL);
	dma_fence_signal(fences[0]);
	dma_fence_signal(fences[1]);
	CHECK(!dma_fence_is_signaled(&array->base));
	dma_fence_signal(fences[2]);
	CHECK(dma_fence_is_signaled(&array->base));
	CHECK(dma_fence_get_status(&array->base) == -EINVAL);
	dma_fence_put(&array->base);
	CHECK(tf_live == 1);

	/* Empty array: signalled at once.  */
	array = dma_fence_array_alloc(0);
	CHECK(array != NULL);
	dma_fence_array_init(array, 0, NULL, dma_fence_context_alloc(1), 1);
	CHECK(dma_fence_is_signaled(&array->base));
	CHECK(dma_fence_array_first(&array->base) == NULL);
	dma_fence_put(&array->base);

	/*
	 * Many members, signalled by several threads at once while we
	 * wait: the pending count is decremented concurrently under the
	 * members' locks.
	 */
	for (round = 0; round < 20; round++) {
		ctx = dma_fence_context_alloc(1);
		fences = kcalloc(NMEMBERS, sizeof(*fences), GFP_KERNEL);
		for (i = 0; i < NMEMBERS; i++)
			fences[i] = tf_new(ctx, i + 1);
		array = dma_fence_array_create(NMEMBERS, fences,
		    dma_fence_context_alloc(1), 1);
		CHECK(array != NULL);
		/* Enable signalling before the members start signalling.  */
		dma_fence_enable_sw_signaling(&array->base);
		for (i = 0; i < NSIGTHREADS; i++) {
			st[i].fences = fences;
			st[i].first = i;
			st[i].step = NSIGTHREADS;
			st[i].n = NMEMBERS;
			CHECK(kthread_create(PRI_NONE,
				KTHREAD_MPSAFE|KTHREAD_MUSTJOIN, NULL,
				sigthread, &st[i], &l[i], "asig") == 0);
		}
		CHECK(dma_fence_wait_timeout(&array->base, false,
			MAX_SCHEDULE_TIMEOUT) > 0);
		for (i = 0; i < NSIGTHREADS; i++)
			CHECK(kthread_join(l[i]) == 0);
		CHECK(dma_fence_get_status(&array->base) == 1);
		dma_fence_put(&array->base);
	}

	dma_fence_signal(single);
	dma_fence_put(single);
	CHECK(tf_live == 0);
	return NULL;
}

/*
 * Stress: writers contend on the lock, adding, replacing and
 * signalling fences and forcing the list to be reallocated, while
 * readers iterate without the lock.
 */

#define	NWRITERS	3
#define	NREADERS	4
#define	NITER		3000	/* writer iterations, at least */
#define	MAXITER		300000	/* ... at most */
#define	MINREADS	200	/* reader iterations each, at least */
#define	WINDOW		6

static volatile unsigned stress_done;
static const char *volatile stress_failure;

static void
stress_fail(const char *msg)
{

	(void)atomic_cas_ptr(__UNVOLATILE(&stress_failure), NULL,
	    __UNCONST(msg));
}

static uint32_t
xorshift(uint32_t *s)
{

	*s ^= *s << 13;
	*s ^= *s >> 17;
	*s ^= *s << 5;
	return *s;
}

struct writer {
	struct dma_resv		*obj;
	uint32_t		seed;
};

struct reader {
	struct dma_resv		*obj;
	uint32_t		seed;
	unsigned long		seen;
	volatile unsigned	iters;
};

static struct reader readers[NREADERS];

/* Every reader has done enough passes while writers were running.  */
static bool
readers_done(void)
{
	unsigned i;

	for (i = 0; i < NREADERS; i++) {
		if (atomic_load_relaxed(&readers[i].iters) < MINREADS)
			return false;
	}
	return true;
}

static void
writer(void *cookie)
{
	struct writer *w = cookie;
	struct dma_fence *window[WINDOW] = { NULL };
	uint64_t ctx = dma_fence_context_alloc(2), seq[2] = { 0, 0 };
	unsigned i, k;

	/* Keep the readers company until they have all done enough.  */
	for (i = 0; i < MAXITER && (i < NITER || !readers_done()); i++) {
		uint32_t r = xorshift(&w->seed);
		unsigned c = r & 1;
		enum dma_resv_usage usage = (r >> 1) & 3;
		struct dma_fence *f = tf_new(ctx + c, ++seq[c]);

		lock(w->obj);
		/* Sometimes ask for much more room: a new list.  */
		if (dma_resv_reserve_fences(w->obj,
			(r >> 3) % 16 == 0 ? 32 + (r >> 8) % 64 : 1) != 0) {
			stress_fail("reserve_fences failed");
			dma_resv_unlock(w->obj);
			dma_fence_put(f);
			break;
		}
		dma_resv_add_fence(w->obj, f, usage);
		if ((r >> 10) % 32 == 0) {
			struct dma_fence *rep = tf_new(
			    dma_fence_context_alloc(1), 1);

			dma_resv_replace_fences(w->obj, ctx + !c, rep,
			    DMA_RESV_USAGE_BOOKKEEP);
			dma_fence_signal(rep);
			dma_fence_put(rep);
		}
		dma_resv_unlock(w->obj);

		/* Signal and drop the oldest fence of the window.  */
		k = i % WINDOW;
		if (window[k] != NULL) {
			dma_fence_signal(window[k]);
			dma_fence_put(window[k]);
		}
		window[k] = f;
		if (stress_failure != NULL)
			break;
	}
	for (k = 0; k < WINDOW; k++) {
		if (window[k] != NULL) {
			dma_fence_signal(window[k]);
			dma_fence_put(window[k]);
		}
	}
	kthread_exit(0);
}

static void
reader(void *cookie)
{
	struct reader *rd = cookie;
	unsigned iter = 0;

	while (!atomic_load_relaxed(&stress_done) && stress_failure == NULL) {
		uint32_t r = xorshift(&rd->seed);

		/*
		 * Readers never block otherwise, and a rump kernel does not
		 * preempt.  Sleep briefly now and then: yielding is not
		 * enough, because the scheduler hands the CPU straight back,
		 * starving threads bound to it -- the cross-call threads that
		 * RCU grace periods and thread creation wait for.
		 */
		if ((++iter % 64) == 0)
			(void)kpause("rsvrd", false, 1, NULL);
		atomic_inc_uint(&rd->iters);
		enum dma_resv_usage usage = r & 3;
		struct dma_resv_iter cursor;
		struct dma_fence *f, **fences;
		unsigned n, i;

		switch ((r >> 2) % 4) {
		case 0:
		case 1:
			dma_resv_iter_begin(&cursor, rd->obj, usage);
			dma_resv_for_each_fence_unlocked(&cursor, f) {
				if (!tf_ok(f))
					stress_fail("iterator: dead fence");
				if (dma_resv_iter_usage(&cursor) > usage)
					stress_fail("iterator: wrong usage");
				rd->seen++;
			}
			dma_resv_iter_end(&cursor);
			break;
		case 2:
			if (dma_resv_get_fences(rd->obj, usage, &n,
				&fences) != 0) {
				stress_fail("get_fences failed");
				break;
			}
			for (i = 0; i < n; i++) {
				if (!tf_ok(fences[i]))
					stress_fail("get_fences: dead fence");
				dma_fence_put(fences[i]);
			}
			kfree(fences);
			rd->seen += n;
			break;
		case 3:
			if (dma_resv_get_singleton(rd->obj, usage, &f) != 0) {
				stress_fail("get_singleton failed");
				break;
			}
			if (f != NULL) {
				if (!tf_ok(f))
					stress_fail("singleton: dead fence");
				(void)dma_fence_is_signaled(f);
				dma_fence_put(f);
			}
			(void)dma_resv_test_signaled(rd->obj, usage);
			break;
		}
	}
	kthread_exit(0);
}

const char *
drm_linux_test_resv_stress(void)
{
	static struct writer w[NWRITERS];
	struct reader *rd = readers;
	struct lwp *wl[NWRITERS], *rl[NREADERS];
	struct dma_resv obj;
	unsigned long seen = 0;
	unsigned i;

	drm_linux_test_setup();
	tf_live = 0;
	stress_done = 0;
	stress_failure = NULL;
	dma_resv_init(&obj);

	for (i = 0; i < NREADERS; i++) {
		rd[i].obj = &obj;
		rd[i].seed = 0x9e3779b9u * (i + 1);
		rd[i].seen = 0;
		rd[i].iters = 0;
		CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN,
			NULL, reader, &rd[i], &rl[i], "rsvrd") == 0);
	}
	for (i = 0; i < NWRITERS; i++) {
		w[i].obj = &obj;
		w[i].seed = 0x85ebca6bu * (i + 1);
		CHECK(kthread_create(PRI_NONE, KTHREAD_MPSAFE|KTHREAD_MUSTJOIN,
			NULL, writer, &w[i], &wl[i], "rsvwr") == 0);
	}
	for (i = 0; i < NWRITERS; i++)
		CHECK(kthread_join(wl[i]) == 0);
	atomic_store_relaxed(&stress_done, 1);
	for (i = 0; i < NREADERS; i++) {
		CHECK(kthread_join(rl[i]) == 0);
		seen += rd[i].seen;
	}
	if (stress_failure != NULL)
		return stress_failure;

	/* Everything was signalled by the writers.  */
	CHECK(dma_resv_test_signaled(&obj, DMA_RESV_USAGE_BOOKKEEP));
	CHECK(count_unlocked(&obj, DMA_RESV_USAGE_BOOKKEEP) == 0);
	dma_resv_fini(&obj);
	CHECK(tf_live == 0);
	/* The readers saw fences at all.  */
	CHECK(seen > 0);
	return NULL;
}
