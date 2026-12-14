/*	$NetBSD: subr_csan.c,v 1.14 2022/07/30 14:13:27 riastradh Exp $	*/

/*
 * Copyright (c) 2019-2020 Maxime Villard, m00nbsd.net
 * All rights reserved.
 *
 * This code is part of the KCSAN subsystem of the NetBSD kernel.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: subr_csan.c,v 1.14 2022/07/30 14:13:27 riastradh Exp $");

#include <sys/param.h>
#include <sys/device.h>
#include <sys/kernel.h>
#include <sys/param.h>
#include <sys/conf.h>
#include <sys/systm.h>
#include <sys/types.h>
#include <sys/csan.h>
#include <sys/cpu.h>
#include <sys/pserialize.h>
#include <sys/sysctl.h>

#ifdef KCSAN_PANIC
#define REPORT panic
#else
#define REPORT printf
#endif

typedef struct {
	uintptr_t addr;
	uint32_t size;
	bool write:1;
	bool atomic:1;
	bool single:1;		/* one load or store instruction */
	uintptr_t pc;
} csan_cell_t;

typedef struct {
	bool inited;
	uint32_t cnt;
	csan_cell_t cell;
} csan_cpu_t;

static csan_cpu_t kcsan_cpus[MAXCPUS];
static bool kcsan_enabled __read_mostly;

#define __RET_ADDR	(uintptr_t)__builtin_return_address(0)

#define KCSAN_NACCESSES	1024
#define KCSAN_DELAY	10	/* 10 microseconds */

/* -------------------------------------------------------------------------- */

/* The MD code. */
#include <machine/csan.h>

/* -------------------------------------------------------------------------- */

void
kcsan_init(void)
{
	kcsan_enabled = true;
}

void
kcsan_cpu_init(struct cpu_info *ci)
{
	kcsan_cpus[cpu_index(ci)].inited = true;
}

/* -------------------------------------------------------------------------- */

/*
 * Each pair of PCs is reported in full once: a hot pair would otherwise
 * print a stack trace on every hit, which on a many-CPU machine slows the
 * system to a crawl and buries every other pair.  Later hits are counted
 * per pair, and a one-line note goes out at 2, 4, 8, ... hits; writing 1
 * to kern.kcsan.dump_pairs lists every pair with its count.  The key is
 * the low 32 bits of both PCs, ordered, which names a PC exactly only if
 * both lie in the top 2 GB, where amd64 keeps kernel and module text; a
 * PC elsewhere, or a full table, is reported every time.
 */
#define	KCSAN_SEEN_SLOTS	1024
#define	KCSAN_TEXT_MIN		((uintptr_t)0 - ((uintptr_t)1 << 31))
#define	KCSAN_PC(low)		(((uintptr_t)-1 << 32) | (uint32_t)(low))
static uint64_t kcsan_seen[KCSAN_SEEN_SLOTS];
static uint64_t kcsan_seen_hits[KCSAN_SEEN_SLOTS];
static bool kcsan_report_once __read_mostly = true;
static uint64_t kcsan_reports;
static uint64_t kcsan_report_repeats;
static uint64_t kcsan_unstable_cells;

/*
 * Count a hit of the pair (pc1, pc2); return the count, or 0 if the pair
 * cannot be kept in the table.  The builtins: atomic_* here would
 * re-enter the checker.
 */
static uint64_t
kcsan_pair_hit(uintptr_t pc1, uintptr_t pc2)
{
	uint32_t lo = (uint32_t)MIN(pc1, pc2), hi = (uint32_t)MAX(pc1, pc2);
	uint64_t key = ((uint64_t)lo << 32) | hi, cur;
	size_t i, n;

	if (pc1 < KCSAN_TEXT_MIN || pc2 < KCSAN_TEXT_MIN)
		return 0;
	i = (size_t)((key * 0x9e3779b97f4a7c15ULL) >> 54) % KCSAN_SEEN_SLOTS;
	for (n = 0; n < KCSAN_SEEN_SLOTS; n++, i = (i + 1) % KCSAN_SEEN_SLOTS) {
		cur = __atomic_load_n(&kcsan_seen[i], __ATOMIC_RELAXED);
		if (cur == 0 && __atomic_compare_exchange_n(&kcsan_seen[i],
		    &cur, key, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
			cur = key;
		if (cur == key)
			return __atomic_add_fetch(&kcsan_seen_hits[i], 1,
			    __ATOMIC_RELAXED);
	}
	return 0;
}

static const char *
kcsan_symname(uintptr_t pc)
{
	const char *sym;

	if (ksyms_getname(NULL, &sym, (vaddr_t)pc, KSYMS_PROC) != 0)
		sym = "Unknown";
	return sym;
}

static inline void
kcsan_report(csan_cell_t *new, cpuid_t newcpu, csan_cell_t *old, cpuid_t oldcpu)
{
	const char *newsym, *oldsym;
	int s;

	uint64_t hits;

	hits = kcsan_report_once ? kcsan_pair_hit(new->pc, old->pc) : 0;
	if (hits > 1) {
		__atomic_fetch_add(&kcsan_report_repeats, 1, __ATOMIC_RELAXED);
		if (powerof2(hits)) {
			s = pserialize_read_enter();
			REPORT("CSan: Racy Access again: %p<%s> %p<%s>, "
			    "%llu times\n",
			    (void *)new->pc, kcsan_symname(new->pc),
			    (void *)old->pc, kcsan_symname(old->pc),
			    (unsigned long long)hits);
			pserialize_read_exit(s);
		}
		return;
	}
	__atomic_fetch_add(&kcsan_reports, 1, __ATOMIC_RELAXED);

	s = pserialize_read_enter();
	newsym = kcsan_symname(new->pc);
	oldsym = kcsan_symname(old->pc);
	REPORT("CSan: Racy Access "
	    "[Cpu%lu %s%s Addr=%p Size=%u PC=%p<%s>] "
	    "[Cpu%lu %s%s Addr=%p Size=%u PC=%p<%s>]\n",
	    newcpu,
	    (new->atomic ? "Atomic " : ""), (new->write ? "Write" : "Read"),
	    (void *)new->addr, new->size, (void *)new->pc, newsym,
	    oldcpu,
	    (old->atomic ? "Atomic " : ""), (old->write ? "Write" : "Read"),
	    (void *)old->addr, old->size, (void *)old->pc, oldsym);
	pserialize_read_exit(s);
	kcsan_md_unwind();
}

/*
 * A plain write of at most a word, naturally aligned, does not race with
 * a marked read (atomic_load_*): the reader has declared that it runs
 * without the writer's lock, and the hardware does not tear such a store.
 * This spares rewriting every locked writer of a field that one lock-free
 * reader looks at.  Plain reads, and any two writes, are still checked:
 * a read-modify-write is a plain read plus a plain write, so two CPUs
 * updating one word without a common lock are still reported.  Only a
 * single store qualifies (__tsan_writeN), not a range write of the same
 * size from memcpy or memset, which may be done piecewise.  Linux's
 * KCSAN makes the same assumption by default
 * (CONFIG_KCSAN_ASSUME_PLAIN_WRITES_ATOMIC), there for any two accesses.
 *
 * The rule hides a real race behind any read marked by mistake, so it is
 * an exception the checker keeps count of: kern.kcsan.plain_write_skips
 * counts the conflicts it suppressed, and kern.kcsan.plain_writes_atomic=0
 * turns it off for a strict run, which reports those pairs again.
 */
static bool kcsan_plain_writes_atomic __read_mostly = true;
static uint64_t kcsan_plain_write_skips;

static inline bool
kcsan_plain_write_ok(const csan_cell_t *w, const csan_cell_t *other)
{
	return kcsan_plain_writes_atomic && w->single &&
	    !other->write && other->atomic &&
	    w->size <= sizeof(long) && powerof2(w->size) &&
	    (w->addr & (w->size - 1)) == 0;
}

/*
 * Two accesses to one location, at least one a write, are a race unless
 * both are marked atomic -- a plain read of a word that another CPU
 * writes atomically is a race too, as the reader is not marked -- or the
 * plain-write exception above applies.
 */
static inline bool
kcsan_rule_no_race(const csan_cell_t *new, const csan_cell_t *old,
    bool *assumed)
{

	if (!new->write && !new->atomic && old->write && old->atomic)
		return false;
	if (!old->write && !old->atomic && new->write && new->atomic)
		return false;
	if (new->write && !new->atomic) {
		if (!kcsan_plain_write_ok(new, old))
			return false;
		*assumed = true;
	}
	if (old->write && !old->atomic) {
		if (!kcsan_plain_write_ok(old, new))
			return false;
		*assumed = true;
	}
	return true;
}

/*
 * Do two watched accesses race: do they overlap, is one a write, and
 * does the rule above not let them pass?  With count, a pass that rests
 * on the plain-write exception is counted.
 */
static inline bool
kcsan_cells_race(const csan_cell_t *new, const csan_cell_t *old, bool count)
{
	bool assumed = false;

	if (old->addr + old->size <= new->addr)
		return false;
	if (new->addr + new->size <= old->addr)
		return false;
	if (__predict_true(!old->write && !new->write))
		return false;
	if (!kcsan_rule_no_race(new, old, &assumed))
		return true;
	if (assumed && count) {
		/* The builtin: atomic_* here would re-enter the checker. */
		__atomic_fetch_add(&kcsan_plain_write_skips, 1,
		    __ATOMIC_RELAXED);
	}
	return false;
}

/*
 * Read another CPU's cell.  That CPU sets and clears it while this one
 * reads, and an interrupt here can stretch the read across several of
 * its watches, so one copy could join the address of one access to the
 * flags of another.  Copy word by word until two copies agree; a real
 * watch holds still for the whole delay.  No memcpy or memcmp: those
 * may be instrumented and would re-enter the checker.
 */
#define	KCSAN_CELL_WORDS	(sizeof(csan_cell_t) / sizeof(uint64_t))
CTASSERT(sizeof(csan_cell_t) == KCSAN_CELL_WORDS * sizeof(uint64_t));

static inline bool
kcsan_cell_read(const csan_cell_t *src, csan_cell_t *dst)
{
	const volatile uint64_t *w = (const volatile uint64_t *)src;
	uint64_t a[KCSAN_CELL_WORDS], b[KCSAN_CELL_WORDS];
	size_t k, try;
	bool same;

	for (k = 0; k < KCSAN_CELL_WORDS; k++)
		a[k] = w[k];
	for (try = 0; try < 4; try++) {
		same = true;
		for (k = 0; k < KCSAN_CELL_WORDS; k++) {
			b[k] = w[k];
			same &= (b[k] == a[k]);
		}
		if (same) {
			for (k = 0; k < KCSAN_CELL_WORDS; k++)
				((uint64_t *)dst)[k] = a[k];
			return true;
		}
		for (k = 0; k < KCSAN_CELL_WORDS; k++)
			a[k] = b[k];
	}
	__atomic_fetch_add(&kcsan_unstable_cells, 1, __ATOMIC_RELAXED);
	return false;
}

/*
 * kern.kcsan.selftest: the repeatable failing variants of the checker.
 * First the race decision on fixed pairs of accesses, each pair in both
 * orders, with the verdict it must give in the current mode.  Then the
 * detector itself: a test watch -- an atomic write to a private
 * variable, as if another CPU were in the middle of it -- is scanned by
 * every access while the test runs, and accesses through the real
 * instrumentation entry points must hit it or not.  Hits on the test
 * watch are counted, not printed; the print path is not covered.
 */
static csan_cell_t kcsan_selftest_cell;
static bool kcsan_selftest_armed;
static uint64_t kcsan_selftest_hits;
static uint32_t kcsan_selftest_busy;
static uint64_t kcsan_selftest_var[2] __aligned(16);

static void
kcsan_selftest_scan(const csan_cell_t *new)
{
	csan_cell_t old;

	if (kcsan_cell_read(&kcsan_selftest_cell, &old) && old.size != 0 &&
	    kcsan_cells_race(new, &old, false))
		__atomic_fetch_add(&kcsan_selftest_hits, 1, __ATOMIC_RELAXED);
}

void __tsan_read8(uintptr_t);
void __tsan_write8(uintptr_t);

static int
kcsan_selftest_rule(void)
{
	static const struct {
		const char *name;
		bool w1, a1, s1;	/* write, atomic, single store */
		bool w2, a2, s2;
		uint32_t size1, size2;
		uintptr_t addr1, addr2;
		bool race;		/* verdict, plain_writes_atomic=1 */
		bool race_strict;	/* verdict, plain_writes_atomic=0 */
	} t[] = {
#define	R(n, w1, a1, s1, w2, a2, s2, z1, z2, ad1, ad2, r, rs)		\
	{ n, w1, a1, s1, w2, a2, s2, z1, z2, ad1, ad2, r, rs }
	R("plain read / atomic write",	0,0,0, 1,1,0, 8,8, 0x1000,0x1000, 1,1),
	R("marked read / atomic write",	0,1,0, 1,1,0, 8,8, 0x1000,0x1000, 0,0),
	R("plain read / plain store",	0,0,0, 1,0,1, 8,8, 0x1000,0x1000, 1,1),
	R("plain read / plain read",	0,0,0, 0,0,0, 8,8, 0x1000,0x1000, 0,0),
	R("plain store / marked read",	1,0,1, 0,1,0, 8,8, 0x1000,0x1000, 0,1),
	R("plain store / plain store",	1,0,1, 1,0,1, 8,8, 0x1000,0x1000, 1,1),
	R("plain store / atomic write",	1,0,1, 1,1,0, 8,8, 0x1000,0x1000, 1,1),
	R("atomic write / atomic write", 1,1,0, 1,1,0, 8,8, 0x1000,0x1000, 0,0),
	R("plain range / marked read",	1,0,0, 0,1,0, 8,8, 0x1000,0x1000, 1,1),
	R("misaligned store / marked read", 1,0,1, 0,1,0, 8,8, 0x1004,0x1004, 1,1),
	R("oversized store / marked read", 1,0,1, 0,1,0, 16,16, 0x1000,0x1000, 1,1),
	R("odd-sized store / marked read", 1,0,1, 0,1,0, 3,3, 0x1000,0x1000, 1,1),
	R("plain store / marked read, partial", 1,0,1, 0,1,0, 4,8, 0x1004,0x1000, 0,1),
	R("disjoint plain read / atomic write", 0,0,0, 1,1,0, 8,8, 0x1000,0x1008, 0,0),
#undef R
	};
	csan_cell_t c[2];
	size_t i, o;
	int error = 0;
	bool race, expect;

	for (i = 0; i < __arraycount(t); i++) {
		c[0].addr = t[i].addr1;
		c[0].size = t[i].size1;
		c[0].write = t[i].w1;
		c[0].atomic = t[i].a1;
		c[0].single = t[i].s1;
		c[0].pc = 0;
		c[1].addr = t[i].addr2;
		c[1].size = t[i].size2;
		c[1].write = t[i].w2;
		c[1].atomic = t[i].a2;
		c[1].single = t[i].s2;
		c[1].pc = 0;
		expect = kcsan_plain_writes_atomic ?
		    t[i].race : t[i].race_strict;
		for (o = 0; o < 2; o++) {
			race = kcsan_cells_race(&c[o], &c[1 - o], false);
			if (race == expect)
				continue;
			printf("kcsan selftest: %s%s: %s, expected %s\n",
			    t[i].name, o ? " (reversed)" : "",
			    race ? "race" : "no race",
			    expect ? "race" : "no race");
			error = EIO;
		}
	}
	return error;
}

static int
kcsan_selftest_detector(void)
{
	static const struct {
		const char *name;
		int op;			/* 0 plain read, 1 marked read, */
		size_t off;		/* 2 plain store, 3 plain read */
		uint64_t hits;
	} t[] = {
		{ "plain read",		0, 0, 1 },
		{ "marked read",	1, 0, 0 },
		{ "plain store",	2, 0, 1 },
		{ "plain read, next word", 0, 1, 0 },
	};
	volatile uint64_t *v;
	uint64_t h0, h1, val;
	size_t i;
	int error = 0;

	if (!kcsan_enabled) {
		printf("kcsan selftest: checker not enabled\n");
		return EIO;
	}
	kcsan_selftest_cell.addr = (uintptr_t)&kcsan_selftest_var[0];
	kcsan_selftest_cell.size = sizeof(kcsan_selftest_var[0]);
	kcsan_selftest_cell.write = true;
	kcsan_selftest_cell.atomic = true;
	kcsan_selftest_cell.single = false;
	kcsan_selftest_cell.pc = (uintptr_t)kcsan_selftest_detector;
	__atomic_store_n(&kcsan_selftest_armed, true, __ATOMIC_SEQ_CST);

	for (i = 0; i < __arraycount(t); i++) {
		v = &kcsan_selftest_var[t[i].off];
		h0 = __atomic_load_n(&kcsan_selftest_hits, __ATOMIC_SEQ_CST);
		switch (t[i].op) {
		case 0:
			__tsan_read8((uintptr_t)v);
			break;
		case 1:
			kcsan_atomic_load(v, &val, sizeof(val));
			break;
		case 2:
			__tsan_write8((uintptr_t)v);
			break;
		}
		h1 = __atomic_load_n(&kcsan_selftest_hits, __ATOMIC_SEQ_CST);
		if (h1 - h0 != t[i].hits) {
			printf("kcsan selftest: detector, %s: %llu hits, "
			    "expected %llu\n", t[i].name,
			    (unsigned long long)(h1 - h0),
			    (unsigned long long)t[i].hits);
			error = EIO;
		}
	}

	__atomic_store_n(&kcsan_selftest_armed, false, __ATOMIC_SEQ_CST);
	kcsan_selftest_cell.size = 0;
	return error;
}

static int
kcsan_selftest(void)
{
	uint32_t idle = 0;
	int error, error2;

	if (!__atomic_compare_exchange_n(&kcsan_selftest_busy, &idle, 1,
	    false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
		return EBUSY;
	error = kcsan_selftest_rule();
	error2 = kcsan_selftest_detector();
	if (error == 0)
		error = error2;
	/* The report key's assumption: kernel text in the top 2 GB. */
	if ((uintptr_t)kcsan_selftest < KCSAN_TEXT_MIN) {
		printf("kcsan selftest: kernel text below the top 2 GB\n");
		error = EIO;
	}
	__atomic_store_n(&kcsan_selftest_busy, 0, __ATOMIC_RELEASE);
	return error;
}

static int
sysctl_kcsan_selftest(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	int val = 0, error;

	node.sysctl_data = &val;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL || val == 0)
		return error;
	return kcsan_selftest();
}

static int
sysctl_kcsan_dump_pairs(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	uint64_t key, hits;
	int val = 0, error, s;
	size_t i;

	node.sysctl_data = &val;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL || val == 0)
		return error;
	s = pserialize_read_enter();
	for (i = 0; i < KCSAN_SEEN_SLOTS; i++) {
		key = __atomic_load_n(&kcsan_seen[i], __ATOMIC_RELAXED);
		if (key == 0)
			continue;
		hits = __atomic_load_n(&kcsan_seen_hits[i], __ATOMIC_RELAXED);
		printf("CSan pair: %s %s %llu\n",
		    kcsan_symname(KCSAN_PC(key >> 32)),
		    kcsan_symname(KCSAN_PC(key)),
		    (unsigned long long)hits);
	}
	pserialize_read_exit(s);
	return 0;
}

SYSCTL_SETUP(sysctl_kern_kcsan_setup, "sysctl kern.kcsan setup")
{
	const struct sysctlnode *node = NULL;

	sysctl_createv(clog, 0, NULL, &node, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "kcsan",
	    SYSCTL_DESCR("Kernel concurrency sanitizer"),
	    NULL, 0, NULL, 0, CTL_KERN, CTL_CREATE, CTL_EOL);
	if (node == NULL)
		return;
	sysctl_createv(clog, 0, &node, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_BOOL,
	    "plain_writes_atomic",
	    SYSCTL_DESCR("Plain aligned word writes do not race with "
		"marked reads (0: strict)"),
	    NULL, 0, &kcsan_plain_writes_atomic, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_QUAD, "plain_write_skips",
	    SYSCTL_DESCR("Conflicts not reported because of "
		"plain_writes_atomic"),
	    NULL, 0, &kcsan_plain_write_skips, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_BOOL,
	    "report_once",
	    SYSCTL_DESCR("Report each pair of PCs in full once "
		"(0: every time, and pairs are not recorded)"),
	    NULL, 0, &kcsan_report_once, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_QUAD, "reports",
	    SYSCTL_DESCR("Races reported"),
	    NULL, 0, &kcsan_reports, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_QUAD, "report_repeats",
	    SYSCTL_DESCR("Races not printed in full because their pair "
		"of PCs was reported before"),
	    NULL, 0, &kcsan_report_repeats, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL, CTLFLAG_PERMANENT,
	    CTLTYPE_QUAD, "unstable_cells",
	    SYSCTL_DESCR("Watched accesses skipped because they kept "
		"changing while being read"),
	    NULL, 0, &kcsan_unstable_cells, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT,
	    "selftest",
	    SYSCTL_DESCR("Write 1: check the race rule on fixed pairs"),
	    sysctl_kcsan_selftest, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	sysctl_createv(clog, 0, &node, NULL,
	    CTLFLAG_PERMANENT | CTLFLAG_READWRITE, CTLTYPE_INT,
	    "dump_pairs",
	    SYSCTL_DESCR("Write 1: print every reported pair of PCs with "
		"its hit count"),
	    sysctl_kcsan_dump_pairs, 0, NULL, 0, CTL_CREATE, CTL_EOL);
}

static inline void
kcsan_access1(uintptr_t addr, size_t size, bool write, bool atomic,
    bool single, uintptr_t pc)
{
	csan_cell_t old, new;
	csan_cpu_t *cpu;
	uint64_t intr;
	size_t i, self;

	if (__predict_false(!kcsan_enabled))
		return;
	if (__predict_false(kcsan_md_unsupported((vaddr_t)addr)))
		return;

	new.addr = addr;
	new.size = size;
	new.write = write;
	new.atomic = atomic;
	new.single = single;
	new.pc = pc;

	/*
	 * A CPU's own cell is set only while that CPU waits in
	 * kcsan_md_delay with interrupts off: an access from the same CPU
	 * then comes from the wait itself (DELAY disables preemption, for
	 * one), not from a concurrent thread.
	 */
	self = cpu_number();
	for (i = 0; i < ncpu; i++) {
		if (i == self)
			continue;
		if (!kcsan_cell_read(&kcsan_cpus[i].cell, &old))
			continue;
		if (old.size == 0)	/* empty, or caught half set */
			continue;

		if (__predict_true(!kcsan_cells_race(&new, &old, true)))
			continue;

		kcsan_report(&new, self, &old, i);
		break;
	}
	if (__predict_false(__atomic_load_n(&kcsan_selftest_armed,
	    __ATOMIC_RELAXED)))
		kcsan_selftest_scan(&new);

	if (__predict_false(!kcsan_md_is_avail()))
		return;

	kcsan_md_disable_intrs(&intr);

	cpu = &kcsan_cpus[cpu_number()];
	if (__predict_false(!cpu->inited))
		goto out;
	cpu->cnt = (cpu->cnt + 1) % KCSAN_NACCESSES;
	if (__predict_true(cpu->cnt != 0))
		goto out;

	__builtin_memcpy(&cpu->cell, &new, sizeof(new));
	kcsan_md_delay(KCSAN_DELAY);
	__builtin_memset(&cpu->cell, 0, sizeof(new));

out:
	kcsan_md_enable_intrs(&intr);
}

#define	kcsan_access(addr, size, write, atomic, pc)			\
	kcsan_access1(addr, size, write, atomic, false, pc)

#define CSAN_READ(size)							\
	void __tsan_read##size(uintptr_t);				\
	void __tsan_read##size(uintptr_t addr)				\
	{								\
		kcsan_access(addr, size, false, false, __RET_ADDR);	\
	}

CSAN_READ(1)
CSAN_READ(2)
CSAN_READ(4)
CSAN_READ(8)
CSAN_READ(16)

#define CSAN_WRITE(size)						\
	void __tsan_write##size(uintptr_t);				\
	void __tsan_write##size(uintptr_t addr)				\
	{								\
		kcsan_access1(addr, size, true, false, true, __RET_ADDR); \
	}

CSAN_WRITE(1)
CSAN_WRITE(2)
CSAN_WRITE(4)
CSAN_WRITE(8)
CSAN_WRITE(16)

void __tsan_read_range(uintptr_t, size_t);
void __tsan_write_range(uintptr_t, size_t);

void
__tsan_read_range(uintptr_t addr, size_t size)
{
	kcsan_access(addr, size, false, false, __RET_ADDR);
}

void
__tsan_write_range(uintptr_t addr, size_t size)
{
	kcsan_access(addr, size, true, false, __RET_ADDR);
}

void __tsan_init(void);
void __tsan_func_entry(void *);
void __tsan_func_exit(void);

void
__tsan_init(void)
{
}

void
__tsan_func_entry(void *call_pc)
{
}

void
__tsan_func_exit(void)
{
}

/* -------------------------------------------------------------------------- */

void *
kcsan_memcpy(void *dst, const void *src, size_t len)
{
	kcsan_access((uintptr_t)src, len, false, false, __RET_ADDR);
	kcsan_access((uintptr_t)dst, len, true, false, __RET_ADDR);
	return __builtin_memcpy(dst, src, len);
}

int
kcsan_memcmp(const void *b1, const void *b2, size_t len)
{
	kcsan_access((uintptr_t)b1, len, false, false, __RET_ADDR);
	kcsan_access((uintptr_t)b2, len, false, false, __RET_ADDR);
	return __builtin_memcmp(b1, b2, len);
}

void *
kcsan_memset(void *b, int c, size_t len)
{
	kcsan_access((uintptr_t)b, len, true, false, __RET_ADDR);
	return __builtin_memset(b, c, len);
}

void *
kcsan_memmove(void *dst, const void *src, size_t len)
{
	kcsan_access((uintptr_t)src, len, false, false, __RET_ADDR);
	kcsan_access((uintptr_t)dst, len, true, false, __RET_ADDR);
	return __builtin_memmove(dst, src, len);
}

char *
kcsan_strcpy(char *dst, const char *src)
{
	char *save = dst;

	while (1) {
		kcsan_access((uintptr_t)src, 1, false, false, __RET_ADDR);
		kcsan_access((uintptr_t)dst, 1, true, false, __RET_ADDR);
		*dst = *src;
		if (*src == '\0')
			break;
		src++, dst++;
	}

	return save;
}

int
kcsan_strcmp(const char *s1, const char *s2)
{
	while (1) {
		kcsan_access((uintptr_t)s1, 1, false, false, __RET_ADDR);
		kcsan_access((uintptr_t)s2, 1, false, false, __RET_ADDR);
		if (*s1 != *s2)
			break;
		if (*s1 == '\0')
			return 0;
		s1++, s2++;
	}

	return (*(const unsigned char *)s1 - *(const unsigned char *)s2);
}

size_t
kcsan_strlen(const char *str)
{
	const char *s;

	s = str;
	while (1) {
		kcsan_access((uintptr_t)s, 1, false, false, __RET_ADDR);
		if (*s == '\0')
			break;
		s++;
	}

	return (s - str);
}

#undef kcopy
#undef copyinstr
#undef copyoutstr
#undef copyin
#undef copyout

int	kcsan_kcopy(const void *, void *, size_t);
int	kcsan_copyinstr(const void *, void *, size_t, size_t *);
int	kcsan_copyoutstr(const void *, void *, size_t, size_t *);
int	kcsan_copyin(const void *, void *, size_t);
int	kcsan_copyout(const void *, void *, size_t);
int	kcopy(const void *, void *, size_t);
int	copyinstr(const void *, void *, size_t, size_t *);
int	copyoutstr(const void *, void *, size_t, size_t *);
int	copyin(const void *, void *, size_t);
int	copyout(const void *, void *, size_t);

int
kcsan_kcopy(const void *src, void *dst, size_t len)
{
	kcsan_access((uintptr_t)src, len, false, false, __RET_ADDR);
	kcsan_access((uintptr_t)dst, len, true, false, __RET_ADDR);
	return kcopy(src, dst, len);
}

int
kcsan_copyin(const void *uaddr, void *kaddr, size_t len)
{
	kcsan_access((uintptr_t)kaddr, len, true, false, __RET_ADDR);
	return copyin(uaddr, kaddr, len);
}

int
kcsan_copyout(const void *kaddr, void *uaddr, size_t len)
{
	kcsan_access((uintptr_t)kaddr, len, false, false, __RET_ADDR);
	return copyout(kaddr, uaddr, len);
}

int
kcsan_copyinstr(const void *uaddr, void *kaddr, size_t len, size_t *done)
{
	kcsan_access((uintptr_t)kaddr, len, true, false, __RET_ADDR);
	return copyinstr(uaddr, kaddr, len, done);
}

int
kcsan_copyoutstr(const void *kaddr, void *uaddr, size_t len, size_t *done)
{
	kcsan_access((uintptr_t)kaddr, len, false, false, __RET_ADDR);
	return copyoutstr(kaddr, uaddr, len, done);
}

/* -------------------------------------------------------------------------- */

#undef atomic_add_32
#undef atomic_add_int
#undef atomic_add_long
#undef atomic_add_ptr
#undef atomic_add_64
#undef atomic_add_32_nv
#undef atomic_add_int_nv
#undef atomic_add_long_nv
#undef atomic_add_ptr_nv
#undef atomic_add_64_nv
#undef atomic_and_32
#undef atomic_and_uint
#undef atomic_and_ulong
#undef atomic_and_64
#undef atomic_and_32_nv
#undef atomic_and_uint_nv
#undef atomic_and_ulong_nv
#undef atomic_and_64_nv
#undef atomic_or_32
#undef atomic_or_uint
#undef atomic_or_ulong
#undef atomic_or_64
#undef atomic_or_32_nv
#undef atomic_or_uint_nv
#undef atomic_or_ulong_nv
#undef atomic_or_64_nv
#undef atomic_cas_32
#undef atomic_cas_uint
#undef atomic_cas_ulong
#undef atomic_cas_ptr
#undef atomic_cas_64
#undef atomic_cas_32_ni
#undef atomic_cas_uint_ni
#undef atomic_cas_ulong_ni
#undef atomic_cas_ptr_ni
#undef atomic_cas_64_ni
#undef atomic_swap_32
#undef atomic_swap_uint
#undef atomic_swap_ulong
#undef atomic_swap_ptr
#undef atomic_swap_64
#undef atomic_dec_32
#undef atomic_dec_uint
#undef atomic_dec_ulong
#undef atomic_dec_ptr
#undef atomic_dec_64
#undef atomic_dec_32_nv
#undef atomic_dec_uint_nv
#undef atomic_dec_ulong_nv
#undef atomic_dec_ptr_nv
#undef atomic_dec_64_nv
#undef atomic_inc_32
#undef atomic_inc_uint
#undef atomic_inc_ulong
#undef atomic_inc_ptr
#undef atomic_inc_64
#undef atomic_inc_32_nv
#undef atomic_inc_uint_nv
#undef atomic_inc_ulong_nv
#undef atomic_inc_ptr_nv
#undef atomic_inc_64_nv

#define CSAN_ATOMIC_FUNC_ADD(name, tret, targ1, targ2) \
	void atomic_add_##name(volatile targ1 *, targ2); \
	void kcsan_atomic_add_##name(volatile targ1 *, targ2); \
	void kcsan_atomic_add_##name(volatile targ1 *ptr, targ2 val) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		atomic_add_##name(ptr, val); \
	} \
	tret atomic_add_##name##_nv(volatile targ1 *, targ2); \
	tret kcsan_atomic_add_##name##_nv(volatile targ1 *, targ2); \
	tret kcsan_atomic_add_##name##_nv(volatile targ1 *ptr, targ2 val) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		return atomic_add_##name##_nv(ptr, val); \
	}

#define CSAN_ATOMIC_FUNC_AND(name, tret, targ1, targ2) \
	void atomic_and_##name(volatile targ1 *, targ2); \
	void kcsan_atomic_and_##name(volatile targ1 *, targ2); \
	void kcsan_atomic_and_##name(volatile targ1 *ptr, targ2 val) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		atomic_and_##name(ptr, val); \
	} \
	tret atomic_and_##name##_nv(volatile targ1 *, targ2); \
	tret kcsan_atomic_and_##name##_nv(volatile targ1 *, targ2); \
	tret kcsan_atomic_and_##name##_nv(volatile targ1 *ptr, targ2 val) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		return atomic_and_##name##_nv(ptr, val); \
	}

#define CSAN_ATOMIC_FUNC_OR(name, tret, targ1, targ2) \
	void atomic_or_##name(volatile targ1 *, targ2); \
	void kcsan_atomic_or_##name(volatile targ1 *, targ2); \
	void kcsan_atomic_or_##name(volatile targ1 *ptr, targ2 val) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		atomic_or_##name(ptr, val); \
	} \
	tret atomic_or_##name##_nv(volatile targ1 *, targ2); \
	tret kcsan_atomic_or_##name##_nv(volatile targ1 *, targ2); \
	tret kcsan_atomic_or_##name##_nv(volatile targ1 *ptr, targ2 val) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		return atomic_or_##name##_nv(ptr, val); \
	}

#define CSAN_ATOMIC_FUNC_CAS(name, tret, targ1, targ2) \
	tret atomic_cas_##name(volatile targ1 *, targ2, targ2); \
	tret kcsan_atomic_cas_##name(volatile targ1 *, targ2, targ2); \
	tret kcsan_atomic_cas_##name(volatile targ1 *ptr, targ2 exp, targ2 new) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		return atomic_cas_##name(ptr, exp, new); \
	} \
	tret atomic_cas_##name##_ni(volatile targ1 *, targ2, targ2); \
	tret kcsan_atomic_cas_##name##_ni(volatile targ1 *, targ2, targ2); \
	tret kcsan_atomic_cas_##name##_ni(volatile targ1 *ptr, targ2 exp, targ2 new) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		return atomic_cas_##name##_ni(ptr, exp, new); \
	}

#define CSAN_ATOMIC_FUNC_SWAP(name, tret, targ1, targ2) \
	tret atomic_swap_##name(volatile targ1 *, targ2); \
	tret kcsan_atomic_swap_##name(volatile targ1 *, targ2); \
	tret kcsan_atomic_swap_##name(volatile targ1 *ptr, targ2 val) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		return atomic_swap_##name(ptr, val); \
	}

#define CSAN_ATOMIC_FUNC_DEC(name, tret, targ1) \
	void atomic_dec_##name(volatile targ1 *); \
	void kcsan_atomic_dec_##name(volatile targ1 *); \
	void kcsan_atomic_dec_##name(volatile targ1 *ptr) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		atomic_dec_##name(ptr); \
	} \
	tret atomic_dec_##name##_nv(volatile targ1 *); \
	tret kcsan_atomic_dec_##name##_nv(volatile targ1 *); \
	tret kcsan_atomic_dec_##name##_nv(volatile targ1 *ptr) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		return atomic_dec_##name##_nv(ptr); \
	}

#define CSAN_ATOMIC_FUNC_INC(name, tret, targ1) \
	void atomic_inc_##name(volatile targ1 *); \
	void kcsan_atomic_inc_##name(volatile targ1 *); \
	void kcsan_atomic_inc_##name(volatile targ1 *ptr) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		atomic_inc_##name(ptr); \
	} \
	tret atomic_inc_##name##_nv(volatile targ1 *); \
	tret kcsan_atomic_inc_##name##_nv(volatile targ1 *); \
	tret kcsan_atomic_inc_##name##_nv(volatile targ1 *ptr) \
	{ \
		kcsan_access((uintptr_t)ptr, sizeof(tret), true, true, \
		    __RET_ADDR); \
		return atomic_inc_##name##_nv(ptr); \
	}

CSAN_ATOMIC_FUNC_ADD(32, uint32_t, uint32_t, int32_t);
CSAN_ATOMIC_FUNC_ADD(64, uint64_t, uint64_t, int64_t);
CSAN_ATOMIC_FUNC_ADD(int, unsigned int, unsigned int, int);
CSAN_ATOMIC_FUNC_ADD(long, unsigned long, unsigned long, long);
CSAN_ATOMIC_FUNC_ADD(ptr, void *, void, ssize_t);

CSAN_ATOMIC_FUNC_AND(32, uint32_t, uint32_t, uint32_t);
CSAN_ATOMIC_FUNC_AND(64, uint64_t, uint64_t, uint64_t);
CSAN_ATOMIC_FUNC_AND(uint, unsigned int, unsigned int, unsigned int);
CSAN_ATOMIC_FUNC_AND(ulong, unsigned long, unsigned long, unsigned long);

CSAN_ATOMIC_FUNC_OR(32, uint32_t, uint32_t, uint32_t);
CSAN_ATOMIC_FUNC_OR(64, uint64_t, uint64_t, uint64_t);
CSAN_ATOMIC_FUNC_OR(uint, unsigned int, unsigned int, unsigned int);
CSAN_ATOMIC_FUNC_OR(ulong, unsigned long, unsigned long, unsigned long);

CSAN_ATOMIC_FUNC_CAS(32, uint32_t, uint32_t, uint32_t);
CSAN_ATOMIC_FUNC_CAS(64, uint64_t, uint64_t, uint64_t);
CSAN_ATOMIC_FUNC_CAS(uint, unsigned int, unsigned int, unsigned int);
CSAN_ATOMIC_FUNC_CAS(ulong, unsigned long, unsigned long, unsigned long);
CSAN_ATOMIC_FUNC_CAS(ptr, void *, void, void *);

CSAN_ATOMIC_FUNC_SWAP(32, uint32_t, uint32_t, uint32_t);
CSAN_ATOMIC_FUNC_SWAP(64, uint64_t, uint64_t, uint64_t);
CSAN_ATOMIC_FUNC_SWAP(uint, unsigned int, unsigned int, unsigned int);
CSAN_ATOMIC_FUNC_SWAP(ulong, unsigned long, unsigned long, unsigned long);
CSAN_ATOMIC_FUNC_SWAP(ptr, void *, void, void *);

CSAN_ATOMIC_FUNC_DEC(32, uint32_t, uint32_t)
CSAN_ATOMIC_FUNC_DEC(64, uint64_t, uint64_t)
CSAN_ATOMIC_FUNC_DEC(uint, unsigned int, unsigned int);
CSAN_ATOMIC_FUNC_DEC(ulong, unsigned long, unsigned long);
CSAN_ATOMIC_FUNC_DEC(ptr, void *, void);

CSAN_ATOMIC_FUNC_INC(32, uint32_t, uint32_t)
CSAN_ATOMIC_FUNC_INC(64, uint64_t, uint64_t)
CSAN_ATOMIC_FUNC_INC(uint, unsigned int, unsigned int);
CSAN_ATOMIC_FUNC_INC(ulong, unsigned long, unsigned long);
CSAN_ATOMIC_FUNC_INC(ptr, void *, void);

void
kcsan_atomic_load(const volatile void *p, void *v, int size)
{
	kcsan_access((uintptr_t)p, size, false, true, __RET_ADDR);
	switch (size) {
	case 1: *(uint8_t *)v = *(const volatile uint8_t *)p; break;
	case 2: *(uint16_t *)v = *(const volatile uint16_t *)p; break;
	case 4: *(uint32_t *)v = *(const volatile uint32_t *)p; break;
	case 8: *(uint64_t *)v = *(const volatile uint64_t *)p; break;
	}
}

void
kcsan_atomic_store(volatile void *p, const void *v, int size)
{
	kcsan_access((uintptr_t)p, size, true, true, __RET_ADDR);
#ifdef __HAVE_HASHLOCKED_ATOMICS
	__do_atomic_store(p, v, size);
#else
	switch (size) {
	case 1: *(volatile uint8_t *)p = *(const uint8_t *)v; break;
	case 2: *(volatile uint16_t *)p = *(const uint16_t *)v; break;
	case 4: *(volatile uint32_t *)p = *(const uint32_t *)v; break;
	case 8: *(volatile uint64_t *)p = *(const uint64_t *)v; break;
	}
#endif
}

/* -------------------------------------------------------------------------- */

#include <sys/bus.h>

#undef bus_space_read_multi_1
#undef bus_space_read_multi_2
#undef bus_space_read_multi_4
#undef bus_space_read_multi_8
#undef bus_space_read_multi_stream_1
#undef bus_space_read_multi_stream_2
#undef bus_space_read_multi_stream_4
#undef bus_space_read_multi_stream_8
#undef bus_space_read_region_1
#undef bus_space_read_region_2
#undef bus_space_read_region_4
#undef bus_space_read_region_8
#undef bus_space_read_region_stream_1
#undef bus_space_read_region_stream_2
#undef bus_space_read_region_stream_4
#undef bus_space_read_region_stream_8
#undef bus_space_write_multi_1
#undef bus_space_write_multi_2
#undef bus_space_write_multi_4
#undef bus_space_write_multi_8
#undef bus_space_write_multi_stream_1
#undef bus_space_write_multi_stream_2
#undef bus_space_write_multi_stream_4
#undef bus_space_write_multi_stream_8
#undef bus_space_write_region_1
#undef bus_space_write_region_2
#undef bus_space_write_region_4
#undef bus_space_write_region_8
#undef bus_space_write_region_stream_1
#undef bus_space_write_region_stream_2
#undef bus_space_write_region_stream_4
#undef bus_space_write_region_stream_8

#define CSAN_BUS_READ_FUNC(bytes, bits) \
	void bus_space_read_multi_##bytes(bus_space_tag_t, bus_space_handle_t,	\
	    bus_size_t, uint##bits##_t *, bus_size_t);				\
	void kcsan_bus_space_read_multi_##bytes(bus_space_tag_t,		\
	    bus_space_handle_t, bus_size_t, uint##bits##_t *, bus_size_t);	\
	void kcsan_bus_space_read_multi_##bytes(bus_space_tag_t tag,		\
	    bus_space_handle_t hnd, bus_size_t size, uint##bits##_t *buf,	\
	    bus_size_t count)							\
	{									\
		kcsan_access((uintptr_t)buf, sizeof(uint##bits##_t) * count,	\
		    false, false, __RET_ADDR);					\
		bus_space_read_multi_##bytes(tag, hnd, size, buf, count);	\
	}									\
	void bus_space_read_multi_stream_##bytes(bus_space_tag_t,		\
	    bus_space_handle_t, bus_size_t, uint##bits##_t *, bus_size_t);	\
	void kcsan_bus_space_read_multi_stream_##bytes(bus_space_tag_t,		\
	    bus_space_handle_t, bus_size_t, uint##bits##_t *, bus_size_t);	\
	void kcsan_bus_space_read_multi_stream_##bytes(bus_space_tag_t tag,	\
	    bus_space_handle_t hnd, bus_size_t size, uint##bits##_t *buf,	\
	    bus_size_t count)							\
	{									\
		kcsan_access((uintptr_t)buf, sizeof(uint##bits##_t) * count,	\
		    false, false, __RET_ADDR);					\
		bus_space_read_multi_stream_##bytes(tag, hnd, size, buf, count);\
	}									\
	void bus_space_read_region_##bytes(bus_space_tag_t, bus_space_handle_t,	\
	    bus_size_t, uint##bits##_t *, bus_size_t);				\
	void kcsan_bus_space_read_region_##bytes(bus_space_tag_t,		\
	    bus_space_handle_t, bus_size_t, uint##bits##_t *, bus_size_t);	\
	void kcsan_bus_space_read_region_##bytes(bus_space_tag_t tag,		\
	    bus_space_handle_t hnd, bus_size_t size, uint##bits##_t *buf,	\
	    bus_size_t count)							\
	{									\
		kcsan_access((uintptr_t)buf, sizeof(uint##bits##_t) * count,	\
		    false, false, __RET_ADDR);					\
		bus_space_read_region_##bytes(tag, hnd, size, buf, count);	\
	}									\
	void bus_space_read_region_stream_##bytes(bus_space_tag_t,		\
	    bus_space_handle_t, bus_size_t, uint##bits##_t *, bus_size_t);	\
	void kcsan_bus_space_read_region_stream_##bytes(bus_space_tag_t,	\
	    bus_space_handle_t, bus_size_t, uint##bits##_t *, bus_size_t);	\
	void kcsan_bus_space_read_region_stream_##bytes(bus_space_tag_t tag,	\
	    bus_space_handle_t hnd, bus_size_t size, uint##bits##_t *buf,	\
	    bus_size_t count)							\
	{									\
		kcsan_access((uintptr_t)buf, sizeof(uint##bits##_t) * count,	\
		    false, false, __RET_ADDR);					\
		bus_space_read_region_stream_##bytes(tag, hnd, size, buf, count);\
	}

#define CSAN_BUS_WRITE_FUNC(bytes, bits) \
	void bus_space_write_multi_##bytes(bus_space_tag_t, bus_space_handle_t,	\
	    bus_size_t, const uint##bits##_t *, bus_size_t);			\
	void kcsan_bus_space_write_multi_##bytes(bus_space_tag_t,		\
	    bus_space_handle_t, bus_size_t, const uint##bits##_t *, bus_size_t);\
	void kcsan_bus_space_write_multi_##bytes(bus_space_tag_t tag,		\
	    bus_space_handle_t hnd, bus_size_t size, const uint##bits##_t *buf,	\
	    bus_size_t count)							\
	{									\
		kcsan_access((uintptr_t)buf, sizeof(uint##bits##_t) * count,	\
		    true, false, __RET_ADDR);					\
		bus_space_write_multi_##bytes(tag, hnd, size, buf, count);	\
	}									\
	void bus_space_write_multi_stream_##bytes(bus_space_tag_t,		\
	    bus_space_handle_t, bus_size_t, const uint##bits##_t *, bus_size_t);\
	void kcsan_bus_space_write_multi_stream_##bytes(bus_space_tag_t,	\
	    bus_space_handle_t, bus_size_t, const uint##bits##_t *, bus_size_t);\
	void kcsan_bus_space_write_multi_stream_##bytes(bus_space_tag_t tag,	\
	    bus_space_handle_t hnd, bus_size_t size, const uint##bits##_t *buf,	\
	    bus_size_t count)							\
	{									\
		kcsan_access((uintptr_t)buf, sizeof(uint##bits##_t) * count,	\
		    true, false, __RET_ADDR);					\
		bus_space_write_multi_stream_##bytes(tag, hnd, size, buf, count);\
	}									\
	void bus_space_write_region_##bytes(bus_space_tag_t, bus_space_handle_t,\
	    bus_size_t, const uint##bits##_t *, bus_size_t);			\
	void kcsan_bus_space_write_region_##bytes(bus_space_tag_t,		\
	    bus_space_handle_t, bus_size_t, const uint##bits##_t *, bus_size_t);\
	void kcsan_bus_space_write_region_##bytes(bus_space_tag_t tag,		\
	    bus_space_handle_t hnd, bus_size_t size, const uint##bits##_t *buf,	\
	    bus_size_t count)							\
	{									\
		kcsan_access((uintptr_t)buf, sizeof(uint##bits##_t) * count,	\
		    true, false, __RET_ADDR);					\
		bus_space_write_region_##bytes(tag, hnd, size, buf, count);	\
	}									\
	void bus_space_write_region_stream_##bytes(bus_space_tag_t,		\
	    bus_space_handle_t, bus_size_t, const uint##bits##_t *, bus_size_t);\
	void kcsan_bus_space_write_region_stream_##bytes(bus_space_tag_t,	\
	    bus_space_handle_t, bus_size_t, const uint##bits##_t *, bus_size_t);\
	void kcsan_bus_space_write_region_stream_##bytes(bus_space_tag_t tag,	\
	    bus_space_handle_t hnd, bus_size_t size, const uint##bits##_t *buf,	\
	    bus_size_t count)							\
	{									\
		kcsan_access((uintptr_t)buf, sizeof(uint##bits##_t) * count,	\
		    true, false, __RET_ADDR);					\
		bus_space_write_region_stream_##bytes(tag, hnd, size, buf, count);\
	}

CSAN_BUS_READ_FUNC(1, 8)
CSAN_BUS_READ_FUNC(2, 16)
CSAN_BUS_READ_FUNC(4, 32)
CSAN_BUS_READ_FUNC(8, 64)

CSAN_BUS_WRITE_FUNC(1, 8)
CSAN_BUS_WRITE_FUNC(2, 16)
CSAN_BUS_WRITE_FUNC(4, 32)
CSAN_BUS_WRITE_FUNC(8, 64)
