/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

/*
 * Threads.  A pthread_t, a key and an attribute are ours, and what is in
 * them fits in the space there is.  Mutexes and the like don't: glibc's are
 * smaller, and may be initialized by a constant.  Those are done here with
 * __futex(2), which works as it does on Linux, in the space of glibc's.
 */

#include "glibc.h"

#include <sys/param.h>
#include <sys/futex.h>
#include <sys/sched.h>
#include <sys/syscall.h>

#include <limits.h>
#include <lwp.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern int __isthreaded;

static _Thread_local int tid [[gnu::tls_model("initial-exec")]];

static void
child(void)
{

	tid = 0;
}

static void __attribute__((__constructor__))
init(void)
{

	pthread_atfork(NULL, NULL, child);
}

/* What gettid(2) returns; it is unique in the system. */
int
gl_tid(void)
{

	if (__predict_false(tid == 0))
		tid = (int)_lwp_self();
	return tid;
}

/* Returns what woke it, or an error number of ours, negative. */
int
gl_futex(const volatile void *p, int op, int val, const struct timespec *ts, int val3)
{
	const int e = errno;
	int r;

	r = syscall(SYS___futex, p, op, val, ts, NULL, 0, val3);
	if (r == -1)
		r = -errno;
	errno = e;
	return r;
}

/*
 * Wait while *p is val, until the time ts of the clock given.  Returns 0
 * also if woken for no reason, or ETIMEDOUT.
 */
static int
fwait(_Atomic(int) *p, int val, bool shared, clockid_t clock,
    const struct timespec *ts)
{
	int op = FUTEX_WAIT_BITSET, r;

	if (ts != NULL && (ts->tv_nsec < 0 || ts->tv_nsec >= 1000000000))
		return EINVAL;
	if (ts != NULL && ts->tv_sec < 0)
		return ETIMEDOUT;
	if (!shared)
		op |= FUTEX_PRIVATE_FLAG;
	if (clock == CLOCK_REALTIME)
		op |= FUTEX_CLOCK_REALTIME;
	r = gl_futex(p, op, val, ts, FUTEX_BITSET_MATCH_ANY);
	return r == -ETIMEDOUT ? ETIMEDOUT : 0;
}

static int
fwake(_Atomic(int) *p, int n, bool shared)
{

	return gl_futex(p, FUTEX_WAKE |
	    (shared ? 0 : FUTEX_PRIVATE_FLAG), n, NULL, 0);
}

/* Mutexes: 40 bytes, with the type where glibc's initializers have it. */
struct lmutex {
	_Atomic(int)	lock;		/* 0, 1, or 2 with waiters */
	int		count;
	_Atomic(int)	owner;
	int		pad;
	int		kind;
	int		pad2[5];
};
__CTASSERT(sizeof(struct lmutex) == 40);

#define	M_NORMAL	0
#define	M_RECURSIVE	1
#define	M_ERRORCHECK	2
#define	M_ADAPTIVE	3
#define	M_TYPE		3
#define	M_SHARED	0x80
#define	A_SHARED	0x80000000	/* in an attribute */

static int
mlock_slow(struct lmutex *m, clockid_t clock, const struct timespec *ts)
{
	const bool shared = (m->kind & M_SHARED) != 0;
	int r;

	for (int i = 0; i < 100; i++) {
		int o = 0;

		if (atomic_compare_exchange_weak_explicit(&m->lock, &o, 1,
		    memory_order_acquire, memory_order_relaxed))
			return 0;
		if (o == 2)
			break;
		__builtin_ia32_pause();
	}
	while (atomic_exchange_explicit(&m->lock, 2, memory_order_acquire)
	    != 0) {
		if ((r = fwait(&m->lock, 2, shared, clock, ts)) != 0)
			return r;
	}
	return 0;
}

static int
mlock_(struct lmutex *m, bool try, clockid_t clock, const struct timespec *ts)
{
	const int type = m->kind & M_TYPE;
	const bool owned = type == M_RECURSIVE || type == M_ERRORCHECK;
	int o = 0, r;

	if (owned && atomic_load_explicit(&m->owner, memory_order_relaxed) ==
	    gl_tid()) {
		if (type == M_ERRORCHECK)
			return try ? EBUSY : EDEADLK;
		if (m->count == INT_MAX)
			return EAGAIN;
		m->count++;
		return 0;
	}
	if (!atomic_compare_exchange_strong_explicit(&m->lock, &o, 1,
	    memory_order_acquire, memory_order_relaxed)) {
		if (try)
			return EBUSY;
		if ((r = mlock_slow(m, clock, ts)) != 0)
			return r;
	}
	if (owned)
		atomic_store_explicit(&m->owner, gl_tid(),
		    memory_order_relaxed);
	return 0;
}

GLIBC(int, pthread_mutex_lock, (struct lmutex *m))
{

	return gl_from_errno(mlock_(m, false, CLOCK_REALTIME, NULL));
}

GLIBC(int, pthread_mutex_trylock, (struct lmutex *m))
{

	return gl_from_errno(mlock_(m, true, CLOCK_REALTIME, NULL));
}

GLIBC(int, pthread_mutex_timedlock, (struct lmutex *m,
    const struct timespec *ts))
{

	return gl_from_errno(mlock_(m, false, CLOCK_REALTIME, ts));
}

GLIBC(int, pthread_mutex_unlock, (struct lmutex *m))
{
	const int type = m->kind & M_TYPE;
	const bool shared = (m->kind & M_SHARED) != 0;

	if (type == M_RECURSIVE || type == M_ERRORCHECK) {
		if (atomic_load_explicit(&m->owner, memory_order_relaxed) !=
		    gl_tid())
			return LINUX_EPERM;
		if (m->count > 0) {
			m->count--;
			return 0;
		}
		atomic_store_explicit(&m->owner, 0, memory_order_relaxed);
	}
	/* It may be gone as soon as it is free. */
	if (atomic_exchange_explicit(&m->lock, 0, memory_order_release) == 2)
		(void)fwake(&m->lock, 1, shared);
	return 0;
}

GLIBC(int, pthread_mutex_init, (struct lmutex *m, const unsigned int *a))
{

	memset(m, 0, sizeof(*m));
	if (a != NULL)
		m->kind = (int)(*a & M_TYPE) |
		    (*a & A_SHARED ? M_SHARED : 0);
	return 0;
}

GLIBC(int, pthread_mutex_destroy, (struct lmutex *m))
{

	return atomic_load(&m->lock) != 0 ? LINUX_EBUSY : 0;
}

GLIBC(int, pthread_mutexattr_init, (unsigned int *a))
{

	*a = 0;
	return 0;
}

GLIBC(int, pthread_mutexattr_destroy, (unsigned int *a))
{

	return 0;
}

GLIBC(int, pthread_mutexattr_settype, (unsigned int *a, int type))
{

	if (type < 0 || type > M_ADAPTIVE)
		return LINUX_EINVAL;
	*a = (*a & A_SHARED) | (unsigned int)type;
	return 0;
}

GLIBC(int, pthread_mutexattr_gettype, (const unsigned int *a, int *type))
{

	*type = (int)(*a & M_TYPE);
	return 0;
}

GLIBC(int, pthread_mutexattr_setpshared, (unsigned int *a, int shared))
{

	if (shared != 0 && shared != 1)
		return LINUX_EINVAL;
	*a = (*a & ~A_SHARED) | (shared ? A_SHARED : 0);
	return 0;
}

/* PTHREAD_PRIO_NONE is all there is. */
GLIBC(int, pthread_mutexattr_setprotocol, (unsigned int *a, int p))
{

	return p == 0 ? 0 : p == 1 || p == 2 ? LINUX_ENOTSUP : LINUX_EINVAL;
}

/* Likewise PTHREAD_MUTEX_STALLED. */
GLIBC(int, pthread_mutexattr_setrobust, (unsigned int *a, int r))
{

	return r == 0 ? 0 : r == 1 ? LINUX_ENOTSUP : LINUX_EINVAL;
}

/*
 * Condition variables: 48 bytes.  seq has bit 0 set while anybody may be
 * waiting, and otherwise counts.  Who begins to wait counts too, so that
 * nobody takes the bit away from him: see gl_pthread_cond_signal().  Waiters
 * leave without touching it, as it may be gone by then.
 */
struct lcond {
	_Atomic(int)	seq;
	int		clock;		/* Linux's number */
	int		shared;
	int		pad[9];
};
__CTASSERT(sizeof(struct lcond) == 48);

static int
cwait(struct lcond *c, struct lmutex *m, clockid_t clock,
    const struct timespec *ts)
{
	const bool shared = c->shared != 0;
	const int type = m->kind & M_TYPE;
	int seq, old, count = 0, r;

	if (ts != NULL && (ts->tv_nsec < 0 || ts->tv_nsec >= 1000000000))
		return LINUX_EINVAL;
	pthread_testcancel();
	if (type == M_RECURSIVE || type == M_ERRORCHECK) {
		if (atomic_load_explicit(&m->owner, memory_order_relaxed) !=
		    gl_tid())
			return LINUX_EPERM;
		count = m->count;
		m->count = 0;
	}

	old = atomic_load_explicit(&c->seq, memory_order_relaxed);
	do {
		seq = (int)(((unsigned int)old + 2) | 1);
	} while (!atomic_compare_exchange_weak(&c->seq, &old, seq));

	(void)gl_pthread_mutex_unlock(m);
	r = fwait(&c->seq, seq, shared, clock, ts);
	(void)mlock_(m, false, CLOCK_REALTIME, NULL);
	m->count = count;
	pthread_testcancel();
	return gl_from_errno(r);
}

GLIBC(int, pthread_cond_wait, (struct lcond *c, struct lmutex *m))
{

	return cwait(c, m, CLOCK_REALTIME, NULL);
}

GLIBC(int, pthread_cond_timedwait, (struct lcond *c, struct lmutex *m,
    const struct timespec *ts))
{

	return cwait(c, m, gl_to_clock(c->clock), ts);
}

GLIBC(int, pthread_cond_clockwait, (struct lcond *c, struct lmutex *m,
    int clock, const struct timespec *ts))
{

	if (clock != 0 && clock != 1)
		return LINUX_EINVAL;
	return cwait(c, m, gl_to_clock(clock), ts);
}

GLIBC(int, pthread_cond_signal, (struct lcond *c))
{
	const bool shared = c->shared != 0;
	int seq;

	seq = atomic_load(&c->seq);
	if ((seq & 1) == 0)
		return 0;
	seq = (int)((unsigned int)atomic_fetch_add(&c->seq, 2) + 2);
	if (fwake(&c->seq, 1, shared) == 0 && (seq & 1) != 0)
		/* Nobody there, unless seq has changed since. */
		(void)atomic_compare_exchange_strong(&c->seq, &seq, seq & ~1);
	return 0;
}

GLIBC(int, pthread_cond_broadcast, (struct lcond *c))
{
	const bool shared = c->shared != 0;
	int seq;

	seq = atomic_load(&c->seq);
	do {
		if ((seq & 1) == 0)
			return 0;
	} while (!atomic_compare_exchange_weak(&c->seq, &seq,
	    (int)(((unsigned int)seq + 2) & ~1U)));
	(void)fwake(&c->seq, INT_MAX, shared);
	return 0;
}

/* An attribute: bit 0 for shared, and the clock. */
GLIBC(int, pthread_cond_init, (struct lcond *c, const int *a))
{

	memset(c, 0, sizeof(*c));
	if (a != NULL) {
		c->shared = *a & 1;
		c->clock = *a >> 1;
	}
	return 0;
}

GLIBC(int, pthread_cond_destroy, (struct lcond *c))
{

	return 0;
}

GLIBC(int, pthread_condattr_init, (int *a))
{

	*a = 0;
	return 0;
}

GLIBC(int, pthread_condattr_destroy, (int *a))
{

	return 0;
}

GLIBC(int, pthread_condattr_setclock, (int *a, int clock))
{

	if (clock != 0 && clock != 1)
		return LINUX_EINVAL;
	*a = (*a & 1) | clock << 1;
	return 0;
}

GLIBC(int, pthread_condattr_setpshared, (int *a, int shared))
{

	if (shared != 0 && shared != 1)
		return LINUX_EINVAL;
	*a = (*a & ~1) | shared;
	return 0;
}

/*
 * Read-write locks: 56 bytes.  Whether anybody waits is in the same word,
 * as the lock may be gone once it is free.
 */
struct lrwlock {
	_Atomic(int)	state;		/* readers, or RW_WRITER */
	_Atomic(int)	writer;
	int		pad[5];
	int		shared;		/* where glibc has it */
	int		pad2[6];
};
__CTASSERT(sizeof(struct lrwlock) == 56);

#define	RW_WAITERS	INT_MIN
#define	RW_COUNT	INT_MAX
#define	RW_WRITER	INT_MAX

static int
rwlock(struct lrwlock *l, bool write, bool try, const struct timespec *ts)
{
	const bool shared = l->shared != 0;
	int s, n, r = 0;

	for (;;) {
		s = atomic_load_explicit(&l->state, memory_order_relaxed);
		n = s & RW_COUNT;
		if (write ? n == 0 : n != RW_WRITER) {
			if (!write && n == RW_WRITER - 1)
				return EAGAIN;
			if (!atomic_compare_exchange_weak_explicit(&l->state,
			    &s, write ? s | RW_WRITER : s + 1,
			    memory_order_acquire, memory_order_relaxed))
				continue;
			if (write)
				l->writer = gl_tid();
			return 0;
		}
		if (try)
			return EBUSY;
		if (n == RW_WRITER && l->writer == gl_tid())
			return EDEADLK;
		if (r != 0)
			return r;
		if ((s & RW_WAITERS) == 0 &&
		    !atomic_compare_exchange_weak(&l->state, &s,
		    s | RW_WAITERS))
			continue;
		r = fwait(&l->state, s | RW_WAITERS, shared, CLOCK_REALTIME,
		    ts);
	}
}

GLIBC(int, pthread_rwlock_rdlock, (struct lrwlock *l))
{

	return gl_from_errno(rwlock(l, false, false, NULL));
}

GLIBC(int, pthread_rwlock_tryrdlock, (struct lrwlock *l))
{

	return gl_from_errno(rwlock(l, false, true, NULL));
}

GLIBC(int, pthread_rwlock_timedrdlock, (struct lrwlock *l,
    const struct timespec *ts))
{

	return gl_from_errno(rwlock(l, false, false, ts));
}

GLIBC(int, pthread_rwlock_wrlock, (struct lrwlock *l))
{

	return gl_from_errno(rwlock(l, true, false, NULL));
}

GLIBC(int, pthread_rwlock_trywrlock, (struct lrwlock *l))
{

	return gl_from_errno(rwlock(l, true, true, NULL));
}

GLIBC(int, pthread_rwlock_timedwrlock, (struct lrwlock *l,
    const struct timespec *ts))
{

	return gl_from_errno(rwlock(l, true, false, ts));
}

GLIBC(int, pthread_rwlock_unlock, (struct lrwlock *l))
{
	const bool shared = l->shared != 0;
	int s, n;

	s = atomic_load_explicit(&l->state, memory_order_relaxed);
	if ((s & RW_COUNT) == 0)
		return LINUX_EPERM;
	if ((s & RW_COUNT) == RW_WRITER)
		l->writer = 0;
	do {
		n = (s & RW_COUNT) == RW_WRITER || (s & RW_COUNT) == 1 ? 0 :
		    s - 1;
	} while (!atomic_compare_exchange_weak_explicit(&l->state, &s, n,
	    memory_order_release, memory_order_relaxed));
	if (n == 0 && (s & RW_WAITERS) != 0)
		(void)fwake(&l->state, INT_MAX, shared);
	return 0;
}

/* An attribute has two integers, the type and if it is shared. */
GLIBC(int, pthread_rwlock_init, (struct lrwlock *l, const int *a))
{

	memset(l, 0, sizeof(*l));
	if (a != NULL)
		l->shared = a[1];
	return 0;
}

GLIBC(int, pthread_rwlock_destroy, (struct lrwlock *l))
{

	return (atomic_load(&l->state) & RW_COUNT) != 0 ? LINUX_EBUSY : 0;
}

GLIBC(int, pthread_rwlockattr_init, (int *a))
{

	a[0] = a[1] = 0;
	return 0;
}

GLIBC(int, pthread_rwlockattr_destroy, (int *a))
{

	return 0;
}

GLIBC(int, pthread_rwlockattr_setpshared, (int *a, int shared))
{

	if (shared != 0 && shared != 1)
		return LINUX_EINVAL;
	a[1] = shared;
	return 0;
}

GLIBC(int, pthread_rwlockattr_setkind_np, (int *a, int kind))
{

	if (kind < 0 || kind > 2)
		return LINUX_EINVAL;
	a[0] = kind;
	return 0;
}

/* Spin locks: an integer.  With one CPU, somebody has to let go of it. */
GLIBC(int, pthread_spin_init, (_Atomic(int) *l, int shared))
{

	atomic_store(l, 0);
	return 0;
}

GLIBC(int, pthread_spin_destroy, (_Atomic(int) *l))
{

	return 0;
}

GLIBC(int, pthread_spin_trylock, (_Atomic(int) *l))
{

	return atomic_exchange_explicit(l, 1, memory_order_acquire) == 0 ?
	    0 : LINUX_EBUSY;
}

GLIBC(int, pthread_spin_lock, (_Atomic(int) *l))
{
	unsigned int n = 0;

	while (gl_pthread_spin_trylock(l) != 0) {
		while (atomic_load_explicit(l, memory_order_relaxed) != 0) {
			if (++n % 1024 == 0)
				(void)sched_yield();
			__builtin_ia32_pause();
		}
	}
	return 0;
}

GLIBC(int, pthread_spin_unlock, (_Atomic(int) *l))
{

	atomic_store_explicit(l, 0, memory_order_release);
	return 0;
}

/* pthread_once(): an integer, 0 at first. */
#define	ONCE_RUNNING	1
#define	ONCE_WAITERS	2
#define	ONCE_DONE	3

static void
once_undo(void *p)
{
	_Atomic(int) *o = p;

	if (atomic_exchange(o, 0) == ONCE_WAITERS)
		(void)fwake(o, INT_MAX, false);
}

GLIBC(int, pthread_once, (_Atomic(int) *o, void (*fn)(void)))
{
	int s = atomic_load_explicit(o, memory_order_acquire);

	while (s != ONCE_DONE) {
		if (s == 0) {
			if (!atomic_compare_exchange_strong(o, &s,
			    ONCE_RUNNING))
				continue;
			pthread_cleanup_push(once_undo, o);
			fn();
			pthread_cleanup_pop(0);
			if (atomic_exchange(o, ONCE_DONE) == ONCE_WAITERS)
				(void)fwake(o, INT_MAX, false);
			return 0;
		}
		if (s == ONCE_RUNNING && !atomic_compare_exchange_strong(o,
		    &s, ONCE_WAITERS))
			continue;
		(void)fwait(o, ONCE_WAITERS, false, CLOCK_REALTIME, NULL);
		s = atomic_load_explicit(o, memory_order_acquire);
	}
	return 0;
}

/* Barriers: 32 bytes. */
struct lbarrier {
	_Atomic(int)	round;
	unsigned int	count;
	int		shared;
	_Atomic(unsigned int) in;
	_Atomic(unsigned int) out;
	int		pad[3];
};
__CTASSERT(sizeof(struct lbarrier) == 32);

GLIBC(int, pthread_barrier_init, (struct lbarrier *b, const int *a,
    unsigned int n))
{

	if (n == 0)
		return LINUX_EINVAL;
	memset(b, 0, sizeof(*b));
	b->count = n;
	b->shared = a != NULL ? *a : 0;
	return 0;
}

GLIBC(int, pthread_barrier_wait, (struct lbarrier *b))
{
	const bool shared = b->shared != 0;
	const int round = atomic_load(&b->round);
	int r = 0;

	if (atomic_fetch_add(&b->in, 1) + 1 == b->count) {
		atomic_store(&b->in, 0);
		atomic_fetch_add(&b->round, 1);
		(void)fwake(&b->round, INT_MAX, shared);
		r = -1;		/* PTHREAD_BARRIER_SERIAL_THREAD */
	} else {
		while (atomic_load(&b->round) == round)
			(void)fwait(&b->round, round, shared, CLOCK_REALTIME,
			    NULL);
	}
	atomic_fetch_add(&b->out, 1);
	return r;
}

/* Everybody has to have left it. */
GLIBC(int, pthread_barrier_destroy, (struct lbarrier *b))
{

	while (atomic_load(&b->out) !=
	    (unsigned int)atomic_load(&b->round) * b->count)
		(void)sched_yield();
	return 0;
}

GLIBC(int, pthread_barrierattr_init, (int *a))
{

	*a = 0;
	return 0;
}

GLIBC(int, pthread_barrierattr_destroy, (int *a))
{

	return 0;
}

GLIBC(int, pthread_barrierattr_setpshared, (int *a, int shared))
{

	if (shared != 0 && shared != 1)
		return LINUX_EINVAL;
	*a = shared;
	return 0;
}

/* Semaphores: 32 bytes.  Whether anybody waits is in the same word, too. */
struct lsem {
	_Atomic(int)	value;
	int		shared;
	int		pad[6];
};
__CTASSERT(sizeof(struct lsem) == 32);

#define	SEM_WAITERS	INT_MIN
#define	SEM_COUNT	INT_MAX

GLIBC(int, sem_init, (struct lsem *s, int shared, unsigned int v))
{

	if (v > INT_MAX)
		return FAIL(EINVAL);
	memset(s, 0, sizeof(*s));
	s->value = (int)v;
	s->shared = shared != 0;
	return 0;
}

GLIBC(int, sem_destroy, (struct lsem *s))
{

	return 0;
}

GLIBC(int, sem_getvalue, (struct lsem *s, int *v))
{

	*v = atomic_load(&s->value) & SEM_COUNT;
	return 0;
}

GLIBC(int, sem_trywait, (struct lsem *s))
{
	int v = atomic_load_explicit(&s->value, memory_order_relaxed);

	while ((v & SEM_COUNT) != 0) {
		if (atomic_compare_exchange_weak(&s->value, &v, v - 1))
			return 0;
	}
	return FAIL(EAGAIN);
}

static int
semwait(struct lsem *s, const struct timespec *ts)
{
	const bool shared = s->shared != 0;
	const int e = gl_errno;
	int v, r;

	pthread_testcancel();
	while (gl_sem_trywait(s) != 0) {
		if (ts != NULL && (ts->tv_nsec < 0 ||
		    ts->tv_nsec >= 1000000000))
			return FAIL(EINVAL);
		v = 0;
		if (!atomic_compare_exchange_strong(&s->value, &v,
		    SEM_WAITERS) && v != SEM_WAITERS)
			continue;
		r = gl_futex(&s->value, FUTEX_WAIT_BITSET |
		    (shared ? 0 : FUTEX_PRIVATE_FLAG) | FUTEX_CLOCK_REALTIME,
		    SEM_WAITERS, ts, FUTEX_BITSET_MATCH_ANY);
		pthread_testcancel();
		if (r == -ETIMEDOUT)
			return FAIL(ETIMEDOUT);
		if (r == -EINTR)
			return FAIL(EINTR);
	}
	gl_errno = e;
	return 0;
}

GLIBC(int, sem_wait, (struct lsem *s))
{

	return semwait(s, NULL);
}

GLIBC(int, sem_timedwait, (struct lsem *s, const struct timespec *ts))
{

	return semwait(s, ts);
}

/* All are woken, and those that get nothing say again that they wait. */
GLIBC(int, sem_post, (struct lsem *s))
{
	const bool shared = s->shared != 0;
	int v = atomic_load(&s->value);

	do {
		if ((v & SEM_COUNT) == SEM_COUNT)
			return FAIL(EOVERFLOW);
	} while (!atomic_compare_exchange_weak(&s->value, &v,
	    (v & SEM_COUNT) + 1));
	if (v & SEM_WAITERS)
		(void)fwake(&s->value, INT_MAX, shared);
	return 0;
}

/*
 * Threads themselves, and what goes with them.  An attribute has 56 bytes
 * for our 24.
 */
#define	P1(name, a)							\
	GLIBC(int, name, (a x)) { return gl_from_errno(name(x)); }
#define	P2(name, a, b)							\
	GLIBC(int, name, (a x, b y)) { return gl_from_errno(name(x, y)); }
#define	P3(name, a, b, c)						\
	GLIBC(int, name, (a x, b y, c z))				\
	{ return gl_from_errno(name(x, y, z)); }

typedef void (*fn_t)(void);
typedef void (*dtor_t)(void *);

__CTASSERT(sizeof(pthread_attr_t) <= 56);
__CTASSERT(sizeof(pthread_key_t) == 4);

GLIBC(int, pthread_create, (pthread_t *t, const pthread_attr_t *a,
    void *(*fn)(void *), void *arg))
{
	const int r = pthread_create(t, a, fn, arg);

	/*
	 * libpthread replaces a part of libc, for which it has to be there
	 * from the start.
	 */
	if (r != 0 && __isthreaded == 0)
		MISSING("pthread_create: the program is not linked with "
		    "-pthread");
	return gl_from_errno(r);
}

P1(pthread_detach, pthread_t)

/* What a thread that was canceled returned: -1. */
GLIBC(int, pthread_join, (pthread_t t, void **res))
{
	void *v;
	const int r = pthread_join(t, &v);

	if (r == 0 && res != NULL)
		*res = v == PTHREAD_CANCELED ? (void *)-1 : v;
	return gl_from_errno(r);
}

P1(pthread_cancel, pthread_t)
P1(pthread_attr_init, pthread_attr_t *)
P1(pthread_attr_destroy, pthread_attr_t *)
P2(pthread_attr_setdetachstate, pthread_attr_t *, int)
P2(pthread_attr_getdetachstate, const pthread_attr_t *, int *)
P2(pthread_attr_setinheritsched, pthread_attr_t *, int)
P2(pthread_attr_setschedparam, pthread_attr_t *, const struct sched_param *)
P2(pthread_attr_setschedpolicy, pthread_attr_t *, int)
P2(pthread_attr_setscope, pthread_attr_t *, int)
P3(pthread_attr_setstack, pthread_attr_t *, void *, size_t)
P3(pthread_attr_getstack, const pthread_attr_t *, void **, size_t *)
P2(pthread_attr_setstacksize, pthread_attr_t *, size_t)
P2(pthread_attr_getstacksize, const pthread_attr_t *, size_t *)
P2(pthread_attr_setguardsize, pthread_attr_t *, size_t)
P2(pthread_attr_getguardsize, const pthread_attr_t *, size_t *)
P2(pthread_getattr_np, pthread_t, pthread_attr_t *)
P3(pthread_setschedparam, pthread_t, int, const struct sched_param *)
P3(pthread_getschedparam, pthread_t, int *, struct sched_param *)
P2(pthread_setcancelstate, int, int *)
P2(pthread_setcanceltype, int, int *)
P2(pthread_key_create, pthread_key_t *, dtor_t)
GLIBC_ALIAS(__pthread_key_create, pthread_key_create);
P1(pthread_key_delete, pthread_key_t)
P2(pthread_setspecific, pthread_key_t, const void *)
P3(pthread_atfork, fn_t, fn_t, fn_t)

GLIBC(int, __register_atfork, (void (*pre)(void), void (*parent)(void),
    void (*ch)(void), void *dso))
{

	return gl_pthread_atfork(pre, parent, ch);
}

GLIBC(int, pthread_setname_np, (pthread_t t, const char *name))
{

	if (strlen(name) > 15)
		return LINUX_ERANGE;
	return gl_from_errno(pthread_setname_np(t, "%s", __UNCONST(name)));
}

P3(pthread_getname_np, pthread_t, char *, size_t)

/* CPU sets are bits in both; ours has as many as there can be CPUs. */
static int
affinity(pthread_t t, size_t len, uint8_t *set, bool put)
{
	const long ncpu = sysconf(_SC_NPROCESSORS_CONF);
	cpuset_t *cs;
	bool any = false;
	int r;

	if ((cs = cpuset_create()) == NULL)
		return ENOMEM;
	if (put) {
		for (long i = 0; i < ncpu; i++) {
			if ((size_t)i / 8 < len &&
			    (set[i / 8] & 1 << (i % 8)) != 0) {
				cpuset_set((cpuid_t)i, cs);
				any = true;
			}
		}
		r = any ? pthread_setaffinity_np(t, cpuset_size(cs), cs) :
		    EINVAL;
	} else {
		r = pthread_getaffinity_np(t, cpuset_size(cs), cs);
		memset(set, 0, len);
		for (long i = 0; r == 0 && i < ncpu; i++) {
			if (cpuset_isset((cpuid_t)i, cs) == 1)
				any = true;
		}
		/* An empty set is what a thread has that may use any. */
		for (long i = 0; r == 0 && i < ncpu; i++) {
			if (any && cpuset_isset((cpuid_t)i, cs) != 1)
				continue;
			if ((size_t)i / 8 >= len)
				r = EINVAL;
			else
				set[i / 8] |= (uint8_t)(1 << (i % 8));
		}
	}
	cpuset_destroy(cs);
	return r;
}

GLIBC(int, pthread_getaffinity_np, (pthread_t t, size_t len, void *set))
{

	return gl_from_errno(affinity(t, len, set, false));
}

GLIBC(int, pthread_setaffinity_np, (pthread_t t, size_t len, const void *set))
{

	return gl_from_errno(affinity(t, len, __UNCONST(set), true));
}

/* Of a process, or of a thread by gettid(2)'s number. */
GLIBC(int, sched_getaffinity, (pid_t id, size_t len, void *set))
{

	return E(sched_getaffinity(id == getpid() ? 0 : id, len, set));
}

GLIBC(int, sched_setaffinity, (pid_t id, size_t len, const void *set))
{

	return E(sched_setaffinity(id == getpid() ? 0 : id, len, set));
}
