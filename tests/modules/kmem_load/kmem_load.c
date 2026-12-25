/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * A load for kmem(9): threads on CPUs of their own that allocate and free
 * for a given time.  h_kmem_load(1) asks for it and tells the result.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/atomic.h>
#include <sys/condvar.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/lock.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <sys/time.h>

#include "../h_tester_run.h"
#include "kmem_load.h"

#define	KL_BATCH	8		/* KL_SAME */
#define	KL_WINDOW	64		/* KL_MIXED */
#define	KL_RING		256		/* KL_CROSS; a power of two */
#define	KL_MAXBURST	100000
#define	KL_MAXSIZE	(1024 * 1024)
#define	KL_MAXMS	60000

/* What a pair hands over, the indices on lines of their own. */
struct kl_ring {
	volatile u_int	head __aligned(COHERENCY_UNIT);	/* producer's */
	volatile bool	done;
	volatile u_int	tail __aligned(COHERENCY_UNIT);	/* consumer's */
	void		*slot[KL_RING] __aligned(COHERENCY_UNIT);
};

struct kl_thread {
	const struct kmem_load_req *req;
	struct lwp	*lwp;
	struct kl_ring	*ring;
	void		**obj;		/* KL_BURST */
	bool		consumer;
	uint32_t	rnd;
	uint64_t	ops;
	uint64_t	ns;
} __aligned(COHERENCY_UNIT);

/* For the threads of a run that cannot have them all. */
static const struct kmem_load_req kl_nothing = {
	.kq_pattern = KL_NPATTERN
};

static kmutex_t kl_run_lock;		/* one run at a time */
static kmutex_t kl_lock;
static kcondvar_t kl_cv;
static bool kl_go;

/* Asked every so often: is it time to stop?  Lets others run too. */
static inline bool
kl_stop(const struct kl_thread *t, int start)
{

	preempt_point();
	return (u_int)(getticks() - start) >= mstohz(t->req->kq_ms);
}

/* Use the object a little, each of its pages. */
static inline void *
kl_alloc(size_t size)
{
	char *p;
	size_t off;

	p = kmem_alloc(size, KM_SLEEP);
	for (off = 0; off < size; off += PAGE_SIZE)
		*(volatile char *)(p + off) = 1;
	return p;
}

static inline void
kl_free(void *p, size_t size)
{
	size_t off;

	for (off = 0; off < size; off += PAGE_SIZE)
		(void)*(volatile char *)((char *)p + off);
	kmem_free(p, size);
}

static void
kl_same(struct kl_thread *t, int start)
{
	const size_t size = t->req->kq_size;
	void *p[KL_BATCH];
	u_int i, j;

	do {
		for (j = 0; j < 64; j++) {
			for (i = 0; i < KL_BATCH; i++)
				p[i] = kl_alloc(size);
			for (i = 0; i < KL_BATCH; i++)
				kl_free(p[i], size);
		}
		t->ops += 64 * KL_BATCH;
	} while (!kl_stop(t, start));
}

static void
kl_burst(struct kl_thread *t, int start)
{
	const size_t size = t->req->kq_size;
	const u_int n = t->req->kq_burst;
	u_int i;

	do {
		for (i = 0; i < n; i++)
			t->obj[i] = kl_alloc(size);
		for (i = 0; i < n; i++)
			kl_free(t->obj[i], size);
		t->ops += n;
	} while (!kl_stop(t, start));
}

static inline uint32_t
kl_random(struct kl_thread *t)
{

	/* xorshift32 */
	t->rnd ^= t->rnd << 13;
	t->rnd ^= t->rnd >> 17;
	t->rnd ^= t->rnd << 5;
	return t->rnd;
}

static void
kl_mixed(struct kl_thread *t, int start)
{
	void *p[KL_WINDOW];
	uint32_t size[KL_WINDOW], r, max;
	u_int i, j;

	memset(p, 0, sizeof(p));
	do {
		for (j = 0; j < 256; j++) {
			i = kl_random(t) % KL_WINDOW;
			if (p[i] != NULL)
				kl_free(p[i], size[i]);
			/* Each doubling half as often as the one before. */
			r = kl_random(t);
			max = 16U << MIN(ffs(r) - 1, 16);
			max = MIN(max, t->req->kq_size);
			size[i] = 1 + kl_random(t) % max;
			p[i] = kl_alloc(size[i]);
		}
		t->ops += 256;
	} while (!kl_stop(t, start));
	for (i = 0; i < KL_WINDOW; i++) {
		if (p[i] != NULL)
			kmem_free(p[i], size[i]);
	}
}

static void
kl_produce(struct kl_thread *t, int start)
{
	const size_t size = t->req->kq_size;
	struct kl_ring *r = t->ring;
	u_int head = 0, n = 0;
	void *p;

	for (;;) {
		p = kl_alloc(size);
		while (head - atomic_load_acquire(&r->tail) == KL_RING) {
			SPINLOCK_BACKOFF_HOOK;
			preempt_point();
		}
		r->slot[head % KL_RING] = p;
		atomic_store_release(&r->head, ++head);
		if (++n % 512 == 0 && kl_stop(t, start))
			break;
	}
	atomic_store_release(&r->done, true);
}

static void
kl_consume(struct kl_thread *t)
{
	const size_t size = t->req->kq_size;
	struct kl_ring *r = t->ring;
	u_int head, tail = 0;
	bool done;

	for (;;) {
		done = atomic_load_acquire(&r->done);
		head = atomic_load_acquire(&r->head);
		if (head == tail) {
			if (done)
				break;
			SPINLOCK_BACKOFF_HOOK;
			preempt_point();
			continue;
		}
		do {
			kl_free(r->slot[tail % KL_RING], size);
			atomic_store_release(&r->tail, ++tail);
			t->ops++;
		} while (tail != head);
		preempt_point();
	}
}

static void
kl_thread(void *arg)
{
	struct kl_thread *t = arg;
	struct timespec t0, t1;
	int start;

	mutex_enter(&kl_lock);
	while (!kl_go)
		cv_wait(&kl_cv, &kl_lock);
	mutex_exit(&kl_lock);

	start = getticks();
	nanouptime(&t0);
	switch (t->req->kq_pattern) {
	case KL_SAME:
		kl_same(t, start);
		break;
	case KL_CROSS:
		if (t->consumer)
			kl_consume(t);
		else
			kl_produce(t, start);
		break;
	case KL_BURST:
		kl_burst(t, start);
		break;
	case KL_MIXED:
		kl_mixed(t, start);
		break;
	}
	nanouptime(&t1);
	timespecsub(&t1, &t0, &t1);
	t->ns = (uint64_t)t1.tv_sec * 1000000000 + t1.tv_nsec;
	kthread_exit(0);
}

static int
kl_check(const struct kmem_load_req *q)
{
	u_int i;

	if (q->kq_pattern >= KL_NPATTERN ||
	    q->kq_nthread == 0 || q->kq_nthread > KL_MAXTHREAD ||
	    (q->kq_pattern == KL_CROSS && q->kq_nthread % 2 != 0) ||
	    q->kq_ms == 0 || q->kq_ms > KL_MAXMS ||
	    q->kq_size == 0 || q->kq_size > KL_MAXSIZE ||
	    q->kq_burst == 0 || q->kq_burst > KL_MAXBURST ||
	    (uint64_t)q->kq_burst * q->kq_size * q->kq_nthread >
		ptoa((uint64_t)uvmexp.npages) / 4)
		return EINVAL;
	for (i = 0; i < q->kq_nthread; i++) {
		if (cpu_lookup(q->kq_cpu[i]) == NULL)
			return EINVAL;
	}
	return 0;
}

static int
kl_run(const struct kmem_load_req *q, struct kmem_load_res *res)
{
	struct kl_thread *ts, *t;
	const size_t tsize = q->kq_nthread * sizeof(*ts);
	u_int i, made;
	int error = 0;

	memset(res, 0, sizeof(*res));
	ts = kmem_zalloc(tsize, KM_SLEEP);
	kl_go = false;
	for (made = 0; made < q->kq_nthread; made++) {
		t = &ts[made];
		t->req = q;
		t->rnd = 2463534242U + made;
		if (q->kq_pattern == KL_BURST) {
			t->obj = kmem_alloc(q->kq_burst * sizeof(void *),
			    KM_SLEEP);
		}
		if (q->kq_pattern == KL_CROSS) {
			t->consumer = made % 2 != 0;
			t->ring = t->consumer ? ts[made - 1].ring :
			    kmem_zalloc(sizeof(*t->ring), KM_SLEEP);
		}
	}
	for (made = 0; made < q->kq_nthread; made++) {
		t = &ts[made];
		error = kthread_create(PRI_NONE,
		    KTHREAD_MPSAFE | KTHREAD_MUSTJOIN,
		    cpu_lookup(q->kq_cpu[made]), kl_thread, t, &t->lwp,
		    "kmemload/%u", made);
		if (error != 0)
			break;
	}
	if (error != 0) {
		/* A consumer without its producer would never end. */
		for (i = 0; i < made; i++)
			ts[i].req = &kl_nothing;
	}
	mutex_enter(&kl_lock);
	kl_go = true;
	cv_broadcast(&kl_cv);
	mutex_exit(&kl_lock);

	res->kr_min_ops = UINT64_MAX;
	for (i = 0; i < made; i++) {
		t = &ts[i];
		(void)kthread_join(t->lwp);
		res->kr_cpu_ns += t->ns;
		res->kr_wall_ns = MAX(res->kr_wall_ns, t->ns);
		if (q->kq_pattern == KL_CROSS && !t->consumer)
			continue;
		res->kr_ops += t->ops;
		res->kr_min_ops = MIN(res->kr_min_ops, t->ops);
		res->kr_max_ops = MAX(res->kr_max_ops, t->ops);
	}
	for (i = 0; i < q->kq_nthread; i++) {
		t = &ts[i];
		if (t->obj != NULL)
			kmem_free(t->obj, q->kq_burst * sizeof(void *));
		if (t->ring != NULL && !t->consumer)
			kmem_free(t->ring, sizeof(*t->ring));
	}
	kmem_free(ts, tsize);
	return error;
}

static int
sysctl_run(SYSCTLFN_ARGS)
{
	struct kmem_load_req *q;
	struct kmem_load_res res;
	int error;

	if (newp == NULL || newlen != sizeof(*q) ||
	    oldp == NULL || *oldlenp < sizeof(res))
		return EINVAL;
	q = kmem_alloc(sizeof(*q), KM_SLEEP);
	error = sysctl_copyin(l, newp, q, sizeof(*q));
	if (error == 0)
		error = kl_check(q);
	if (error == 0 && !tester_begin())
		error = ENXIO;
	if (error == 0) {
		mutex_enter(&kl_run_lock);
		error = kl_run(q, &res);
		mutex_exit(&kl_run_lock);
		tester_end();
	}
	if (error == 0)
		error = sysctl_copyout(l, &res, oldp, sizeof(res));
	*oldlenp = error == 0 ? sizeof(res) : 0;
	kmem_free(q, sizeof(*q));
	return error;
}

static struct sysctllog *clog;

MODULE(MODULE_CLASS_MISC, kmem_load, NULL);

static int
kmem_load_modcmd(modcmd_t cmd, void *arg __unused)
{
	const struct sysctlnode *rnode;
	int error;

	switch (cmd) {
	case MODULE_CMD_INIT:
		mutex_init(&kl_run_lock, MUTEX_DEFAULT, IPL_NONE);
		mutex_init(&kl_lock, MUTEX_DEFAULT, IPL_NONE);
		cv_init(&kl_cv, "kmemload");
		error = sysctl_createv(&clog, 0, NULL, &rnode,
		    CTLFLAG_PERMANENT, CTLTYPE_NODE, "kmem_load",
		    SYSCTL_DESCR("Load for kmem(9)"),
		    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
		if (error == 0)
			error = sysctl_createv(&clog, 0, &rnode, NULL,
			    CTLFLAG_PERMANENT | CTLFLAG_READWRITE,
			    CTLTYPE_STRUCT, "run", SYSCTL_DESCR("Run it"),
			    sysctl_run, 0, NULL, 0, CTL_CREATE, CTL_EOL);
		if (error == 0)
			return 0;
		break;
	case MODULE_CMD_FINI:
		tester_close();
		error = 0;
		break;
	default:
		return ENOTTY;
	}
	sysctl_teardown(&clog);
	cv_destroy(&kl_cv);
	mutex_destroy(&kl_lock);
	mutex_destroy(&kl_run_lock);
	return error;
}
