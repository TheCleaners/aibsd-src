/*	$NetBSD: pdsim.h,v 1.1 2006/10/09 12:32:46 yamt Exp $	*/

/*-
 * Copyright (c)2006 YAMAMOTO Takashi,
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/types.h>
#include <sys/queue.h>
#include <assert.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * What the page replacement policies (sys/uvm/uvm_pdpolicy_*.c, built
 * with PDSIM) need of the kernel, for one thread on one CPU.
 */

#ifndef __unused
#define	__unused		__attribute__((__unused__))
#endif
#ifndef __diagused
#define	__diagused		__unused
#endif
#ifndef __cacheline_aligned
#define	__cacheline_aligned
#endif
#ifndef __read_mostly
#define	__read_mostly
#endif
#ifndef __aligned
#define	__aligned(x)
#endif
#ifndef COHERENCY_UNIT
#define	COHERENCY_UNIT		64
#endif
#ifndef howmany
#define	howmany(x, y)		(((x) + ((y) - 1)) / (y))
#endif
#ifndef __predict_true
#define	__predict_true(x)	__builtin_expect((x) != 0, 1)
#define	__predict_false(x)	__builtin_expect((x) != 0, 0)
#endif
#ifndef __arraycount
#define	__arraycount(a)		(sizeof(a) / sizeof((a)[0]))
#endif
#ifndef __UNCONST
#define	__UNCONST(a)		((void *)(uintptr_t)(const void *)(a))
#endif
#ifndef MAX
#define	MAX(a,b)	(((a) > (b)) ? (a) : (b))
#define	MIN(a,b)	(((a) < (b)) ? (a) : (b))
#endif

#define	PAGE_SHIFT	12
#define	PAGE_SIZE	(1 << PAGE_SHIFT)
#define	PAGE_MASK	(PAGE_SIZE - 1)

typedef off_t voff_t;

static void panic(const char *, ...) __unused;
static void
panic(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	abort();
}

#define	KASSERT(x)		assert(x)
#define	KASSERTMSG(x, ...)	assert(x)
#define	KDASSERT(x)		assert(x)

/*
 * Locks.  Nobody else is there to take them, but who holds what is
 * kept, so that the policies' assertions about it are checked.
 */
typedef struct kmutex { int held; } kmutex_t;
typedef struct krwlock { int held; } krwlock_t;

#define	MUTEX_DEFAULT	0
#define	IPL_NONE	0
#define	IPL_VM		0
#define	RW_READER	0
#define	RW_WRITER	1

static inline void
mutex_init(kmutex_t *m, int type __unused, int ipl __unused)
{
	m->held = 0;
}
static inline void
mutex_enter(kmutex_t *m)
{
	assert(!m->held);
	m->held = 1;
}
static inline bool
mutex_tryenter(kmutex_t *m)
{
	if (m->held)
		return false;
	m->held = 1;
	return true;
}
static inline void
mutex_exit(kmutex_t *m)
{
	assert(m->held);
	m->held = 0;
}
static inline bool
mutex_owned(const kmutex_t *m)
{
	return m->held;
}
static inline void
rw_enter(krwlock_t *l, int op __unused)
{
	assert(!l->held);
	l->held = 1;
}
static inline void
rw_exit(krwlock_t *l)
{
	assert(l->held);
	l->held = 0;
}

#define	splsoftbio()		0
#define	splvm()			0
#define	splx(s)			((void)(s))
#define	kpreempt_disable()	/* nothing */
#define	kpreempt_enable()	/* nothing */
#define	kpreempt_disabled()	true

#define	KM_SLEEP		0
#define	kmem_alloc(sz, fl)	calloc(1, (sz))
#define	kmem_zalloc(sz, fl)	calloc(1, (sz))
#define	kmem_free(p, sz)	free(p)

#define	atomic_load_relaxed(p)		(*(p))
#define	atomic_store_relaxed(p, v)	(*(p) = (v))

/* Pages. */
struct uvm_object;
struct vm_anon {
	struct vm_page *an_page;
};

struct vm_page {
	TAILQ_ENTRY(vm_page) pageq;	/* the simulator's free list */
	TAILQ_ENTRY(vm_page) pdqueue;	/* the policy's queues */
	kmutex_t interlock;
	struct uvm_object *uobject;
	struct vm_anon *uanon;
	off_t offset;
	uint32_t flags;
	uint32_t pqflags;
	int wire_count;
	int loan_count;
	int _mdflags;
#define	MDPG_REFERENCED		1
#define	MDPG_SPECULATIVE	2
};

TAILQ_HEAD(pglist, vm_page);

/* As in uvm/uvm_page.h. */
#define	PG_BUSY		0x00000004
#define	PG_AOBJ		0x00000400
#define	PG_ANON		0x00000800
#define	PG_FILE		0x00001000
#define	PG_READAHEAD	0x00002000
#define	PG_MARKER	0x00008000
#define	PG_STAT		(PG_ANON|PG_AOBJ|PG_FILE)
#define	PG_SWAPBACKED	(PG_ANON|PG_AOBJ)

#define	PQ_INTENT_A		0x00000000
#define	PQ_INTENT_I		0x00000001
#define	PQ_INTENT_E		0x00000002
#define	PQ_INTENT_D		0x00000003
#define	PQ_INTENT_MASK		0x00000003
#define	PQ_INTENT_SET		0x00000004
#define	PQ_INTENT_QUEUED	0x00000008
#define	PQ_PRIVATE		0x00000ff0

#define	uvm_pagelock(pg)	mutex_enter(&(pg)->interlock)
#define	uvm_pageunlock(pg)	mutex_exit(&(pg)->interlock)
#define	uvm_page_owner_locked_p(pg, excl)	true

bool pmap_clear_reference(struct vm_page *);
bool pmap_is_referenced(struct vm_page *);
#define	_pmap_is_referenced(pg)	pmap_is_referenced(pg)

/* Every page is a page of the one object, a file. */
#define	MAXID	102400

struct uvm_object {
	struct vm_page *pages[MAXID];
};

#define	UVM_OBJ_IS_VTEXT(o)	false
#define	UVM_OBJ_IS_AOBJ(o)	false
#define	UVM_OBJ_IS_VNODE(o)	true

/* The page daemon's side. */
struct uvmexp {
	int npages;
	int free;
	int freetarg;
	int pdscans;
	int pddeact;
	int pdreact;
	int filepages;
};
extern struct uvmexp uvmexp;

#define	uvm_availmem(cached)	(uvmexp.free)
#define	uvm_swapisfull()	true
#define	uvmpd_dropswap(pg)	false

krwlock_t *uvmpd_trylockowner(struct vm_page *);

enum {
	CPU_COUNT_ANONCLEAN, CPU_COUNT_ANONDIRTY, CPU_COUNT_ANONUNKNOWN,
	CPU_COUNT_FILECLEAN, CPU_COUNT_FILEDIRTY, CPU_COUNT_FILEUNKNOWN,
	CPU_COUNT_EXECPAGES
};
#define	cpu_count_get(c) \
	((c) == CPU_COUNT_FILECLEAN ? (int64_t)uvmexp.filepages : (int64_t)0)

/* The one CPU. */
struct uvm_cpu {
	struct vm_page	**pdq;
	u_int		pdqhead;
	u_int		pdqtail;
	int		pdqtime;
};
struct cpu_info {
	struct {
		struct uvm_cpu *cpu_uvm;
	} ci_data;
	int ci_want_resched;
};
extern struct cpu_info pdsim_cpu;
#define	curcpu()		(&pdsim_cpu)
typedef int CPU_INFO_ITERATOR;
#define	CPU_INFO_FOREACH(cii, ci) \
	for ((cii) = 0, (ci) = &pdsim_cpu; (cii) < 1; (cii)++)

extern int pdsim_ticks;
#define	getticks()		(pdsim_ticks)
#define	hz			100

/* Tunables shown as percentages. */
#define	UVM_PCTPARAM_SHIFT	8
#define	UVM_PCTPARAM_SCALE	(1 << UVM_PCTPARAM_SHIFT)
#define	UVM_PCTPARAM_APPLY(pct, x) \
	(((uint64_t)(x) * (pct)->pct_scaled) >> UVM_PCTPARAM_SHIFT)
struct uvm_pctparam {
	int pct_pct;
	int pct_scaled;
};
#define	uvm_pctparam_init(pct, val, check) do {			\
	(pct)->pct_pct = (val);						\
	(pct)->pct_scaled = (val) * UVM_PCTPARAM_SCALE / 100;		\
} while (0)
#define	uvm_pctparam_get(pct)	((pct)->pct_pct)

/* As in sys/hash.h. */
#define	HASH32_BUF_INIT	5381
static inline uint32_t
hash32_buf(const void *buf, size_t len, uint32_t hash)
{
	const uint8_t *s = buf;

	while (len-- != 0)
		hash = hash * 257 + *s++;
	return hash * 257;
}

#define	PDPOL_EVCNT_DEFINE(name)	int pdpol_evcnt_##name = 0;
#define	PDPOL_EVCNT_INCR(ev)		pdpol_evcnt_##ev++

#define	WARN(...)	fprintf(stderr, __VA_ARGS__)
#if defined(DEBUG)
#define	DPRINTF(...)	printf(__VA_ARGS__)
#define	dump(s)		pdsim_dump(s)
void dump(const char *);
#else
#define	DPRINTF(...)	/* nothing */
#define	dump(s)		/* nothing */
#endif

/* The policy's interface, as in uvm/uvm_pdpolicy.h. */
struct uvm_cpu;

void uvmpdpol_idle(struct uvm_cpu *);
void uvmpdpol_init(void);
void uvmpdpol_init_cpu(struct uvm_cpu *);
void uvmpdpol_reinit(void);
void uvmpdpol_estimatepageable(int *, int *);
bool uvmpdpol_needsscan_p(void);

void uvmpdpol_pageactivate(struct vm_page *);
void uvmpdpol_pagedeactivate(struct vm_page *);
void uvmpdpol_pagedequeue(struct vm_page *);
void uvmpdpol_pageenqueue(struct vm_page *);
bool uvmpdpol_pageactivate_p(struct vm_page *);
bool uvmpdpol_pageisqueued_p(struct vm_page *);
void uvmpdpol_pagerealize(struct vm_page *);
void uvmpdpol_anfree(struct vm_anon *);

void uvmpdpol_tune(void);
void uvmpdpol_scaninit(void);
void uvmpdpol_scanfini(void);
struct vm_page *uvmpdpol_selectvictim(struct krwlock **);
void uvmpdpol_balancequeue(int);

static inline void
uvmpdpol_set_intent(struct vm_page *pg, uint32_t i)
{

	KASSERT(mutex_owned(&pg->interlock));
	pg->pqflags = PQ_INTENT_SET | (pg->pqflags & ~PQ_INTENT_MASK) | i;
}

