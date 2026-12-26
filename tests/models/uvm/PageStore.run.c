/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The free pages of a bucket, kept as blocks (sys/uvm/uvm_pgstore.c, copied
 * here with one of its KASSERTs): one operation, on any set of free pages.
 * Checked by trying every case: a model checker does not get far with linked
 * lists.
 *
 * A segment of N pages that begins at no round number, blocks of 1, 2 and 4
 * pages, two buckets with the pages divided between them in any way, any of
 * the pages free, put there one by one from either end.  Then one call:
 * pages in a row are added, or a block, a page of a color, a number of
 * pages or a certain page is taken.  After it
 *
 *	partition	each free page is in one block, and no other page is
 *	bucket		a block has pages of its own bucket only
 *	aligned		a block is aligned to its size
 *	merged		no two free blocks could be one
 *	count		pgb_nfree is the number of pages in the blocks
 *	bounds		nothing outside of the segment was touched, whatever
 *			the pages there look like
 *	given		what was handed out was free, is each page once, and
 *			as many and as well aligned as asked for
 *	enough		less was handed out only if there was no more
 *	found		a page that is free is found
 *	new		a page that becomes free is not taken for the first
 *			of a block, whatever it was used for
 *
 * How the pages are divided into blocks follows from which are free, if
 * nothing is left to be merged.  So the state after a call is one of those
 * that the next call may begin with, and what holds for one call of any
 * kind holds for any number of them.
 *
 * Variant NO_BOUNDS breaks: bounds
 * Variant NO_MERGE breaks: merged
 * Variant NO_ORDER breaks: partition
 * Variant NO_BUCKET breaks: bucket
 * Variant NO_ALIGN breaks: aligned
 * Variant NO_COUNT breaks: count
 * Variant NO_EACH breaks: given
 * Variant NO_LOOK breaks: found
 * Variant NO_UNSIGNED breaks: new
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The first property that does not hold ends the run. */
#define	CHECK(ok, what) do {						\
	if (!(ok)) {							\
		printf("broken: %s\n", what);				\
		exit(1);						\
	}								\
} while (0)

typedef unsigned int u_int;
typedef uint64_t paddr_t;
typedef int64_t voff_t;

#define	PGFL_ORDERS	3
#define	N		8	/* pages in the segment */
#define	START		3	/* the number of the first */
#define	AROUND		4	/* pages on either side of it */

struct vm_page {
	struct {
		struct vm_page *le_next;
		struct vm_page **le_prev;
	} list;
	voff_t	offset;
	u_int	bucket;
};

struct pgflist {
	struct vm_page *lh_first;
};

struct pgflbucket {
	uintptr_t	pgb_nfree;
	paddr_t		pgb_start;
	paddr_t		pgb_end;
	struct pgflist	pgb_blocks[PGFL_ORDERS];
};

static struct vm_page pages[AROUND + N + AROUND];
#define	page	(&pages[AROUND])

#define	PFN(pg)			((paddr_t)((pg) - page) + START)
#define	uvm_page_get_bucket(pg)	((pg)->bucket)
#define	__predict_true(x)	(x)
#define	MIN(a, b)		((a) < (b) ? (a) : (b))
#define	LIST_INIT(h)		((h)->lh_first = NULL)
#define	LIST_FIRST(h)		((h)->lh_first)
#define	LIST_FOREACH(v, h, f)						\
	for ((v) = (h)->lh_first; (v) != NULL; (v) = (v)->list.le_next)
#define	LIST_INSERT_HEAD(h, e, f) do {					\
	if (((e)->list.le_next = (h)->lh_first) != NULL)		\
		(h)->lh_first->list.le_prev = &(e)->list.le_next;	\
	(h)->lh_first = (e);						\
	(e)->list.le_prev = &(h)->lh_first;				\
} while (0)
#define	LIST_REMOVE(e, f) do {						\
	if ((e)->list.le_next != NULL)					\
		(e)->list.le_next->list.le_prev = (e)->list.le_prev;	\
	*(e)->list.le_prev = (e)->list.le_next;				\
} while (0)

static void uvm_pgstore_forget(struct pgflbucket *);

#define	BLOCK_MARK(order)	((voff_t)(order) * 2 + 1)

static inline bool
block_head_p(const struct vm_page *pg)
{

#ifndef NO_UNSIGNED
	/* Unsigned: a mark made of a kernel pointer is no small number. */
	return (pg->offset & 1) != 0 &&
	    (uint64_t)pg->offset < (uint64_t)BLOCK_MARK(PGFL_ORDERS);
#else
	return (pg->offset & 1) != 0 && pg->offset < BLOCK_MARK(PGFL_ORDERS);
#endif
}

static inline void
block_insert(struct pgflbucket *pgb, struct vm_page *pg, u_int order)
{

	pg->offset = BLOCK_MARK(order);
	LIST_INSERT_HEAD(&pgb->pgb_blocks[order], pg, pageq.list);
}

static inline void
block_remove(struct vm_page *pg, u_int order __attribute__((__unused__)))
{

	LIST_REMOVE(pg, pageq.list);
	pg->offset = 0;
}

static void
uvm_pgstore_init(struct pgflbucket *pgb)
{

	pgb->pgb_nfree = 0;
	for (u_int i = 0; i < PGFL_ORDERS; i++)
		LIST_INIT(&pgb->pgb_blocks[i]);
	uvm_pgstore_forget(pgb);
}

/*
 * uvm_pgstore_forget: the physical segments change
 */
static void
uvm_pgstore_forget(struct pgflbucket *pgb)
{

	pgb->pgb_start = pgb->pgb_end = 0;
}

/*
 * Make pgb_start and pgb_end the bounds of the segment that a page is in.
 * There are few segments, and pages mostly come from the same one.
 */
static inline void
range_find(struct pgflbucket *pgb, paddr_t pfn)
{
	if (__predict_true(pfn >= pgb->pgb_start && pfn < pgb->pgb_end))
		return;
	pgb->pgb_start = START;
	pgb->pgb_end = START + N;
}

/*
 * A block of pages has become free: merge it with what is around it.
 */
static void
block_add(struct pgflbucket *pgb, struct vm_page *pg, u_int order)
{
	paddr_t pfn = PFN(pg);

	for (; order < PGFL_ORDERS - 1; order++) {
		const paddr_t bpfn = pfn ^ ((paddr_t)1 << order);
		struct vm_page *buddy;

#ifndef NO_BOUNDS
		if (bpfn < pgb->pgb_start || bpfn >= pgb->pgb_end)
			break;
#endif
#ifdef NO_MERGE
		break;
#endif
		buddy = bpfn > pfn ? pg + (bpfn - pfn) : pg - (pfn - bpfn);
#ifndef NO_ORDER
		if (buddy->offset != BLOCK_MARK(order))
			break;
#else
		if (!block_head_p(buddy))
			break;
#endif
#ifndef NO_BUCKET
		if (uvm_page_get_bucket(buddy) != uvm_page_get_bucket(pg))
			break;
#endif
		block_remove(buddy, order);
		if (bpfn < pfn) {
			pfn = bpfn;
			pg = buddy;
		}
	}
	block_insert(pgb, pg, order);
}

/*
 * uvm_pgstore_add: n pages in a row have become free
 *
 * => all of one segment and one bucket
 */
static void
uvm_pgstore_add(struct pgflbucket *pgb, struct vm_page *pg, u_int n)
{
	paddr_t pfn = PFN(pg);

	range_find(pgb, pfn);
	pgb->pgb_nfree += n;
	while (n > 0) {
		u_int order = 0;

		CHECK(!block_head_p(pg), "new");
#ifndef NO_ALIGN
		while (order < PGFL_ORDERS - 1 && n >= 2U << order &&
		    (pfn & ((paddr_t)1 << order)) == 0)
			order++;
#else
		while (order < PGFL_ORDERS - 1 && n >= 2U << order)
			order++;
#endif
		block_add(pgb, pg, order);
		pg += 1U << order;
		pfn += 1U << order;
		n -= 1U << order;
	}
}

/*
 * Give back all of a block of pages but the first n.
 */
static void
block_trim(struct pgflbucket *pgb, struct vm_page *pg, u_int order, u_int n)
{

	/* The half that n ends in is split further, one after it is free. */
	while (order > 0 && n < 1U << order) {
		const u_int half = 1U << --order;

		if (n <= half)
			block_insert(pgb, pg + half, order);
		else {
			pg += half;
			n -= half;
		}
	}
}

/*
 * uvm_pgstore_get: a block of 2^order pages, or NULL
 */
static struct vm_page *
uvm_pgstore_get(struct pgflbucket *pgb, u_int order)
{
	struct vm_page *pg;

	for (u_int o = order; o < PGFL_ORDERS; o++) {
		if ((pg = LIST_FIRST(&pgb->pgb_blocks[o])) == NULL)
			continue;
		block_remove(pg, o);
		block_trim(pgb, pg, o, 1U << order);
		pgb->pgb_nfree -= (uintptr_t)1 << order;
		return pg;
	}
	return NULL;
}

/*
 * Take one page out of a block that was removed, and give back the others.
 */
static void
block_carve(struct pgflbucket *pgb, struct vm_page *head, u_int order,
    struct vm_page *pg)
{

	while (order > 0) {
		struct vm_page * const half = head + (1U << --order);

		if (pg < half)
			block_insert(pgb, half, order);
		else {
			block_insert(pgb, head, order);
			head = half;
		}
	}
	pgb->pgb_nfree--;
}

/*
 * uvm_pgstore_get_color: a page of a colour if one is easily found
 *
 * => any other page if not, NULL if there is none at all
 */
static struct vm_page *
uvm_pgstore_get_color(struct pgflbucket *pgb, u_int color, u_int colormask)
{
	struct vm_page *pg, *any = NULL;
	u_int anyorder = 0;

	for (u_int o = 0; o < PGFL_ORDERS; o++) {
		const u_int within = (1U << o) - 1;
		u_int tries = 4;

		LIST_FOREACH(pg, &pgb->pgb_blocks[o], pageq.list) {
			const u_int c = (u_int)PFN(pg) & colormask;

			if (((c ^ color) & ~within) == 0) {
				block_remove(pg, o);
				any = pg + ((c ^ color) & within);
				block_carve(pgb, pg, o, any);
				return any;
			}
			if (any == NULL) {
				any = pg;
				anyorder = o;
			}
			if (--tries == 0)
				break;
		}
	}
	if (any != NULL) {
		block_remove(any, anyorder);
		block_carve(pgb, any, anyorder, any);
	}
	return any;
}

/*
 * uvm_pgstore_get_pages: up to n pages, from the smallest blocks up, so that
 * the large ones last
 *
 * => returns how many there were
 */
static u_int
uvm_pgstore_get_pages(struct pgflbucket *pgb, struct vm_page **pgs, u_int n)
{
	struct vm_page *pg;
	u_int got = 0;

	for (u_int o = 0; o < PGFL_ORDERS && got < n; o++) {
		while (got < n &&
		    (pg = LIST_FIRST(&pgb->pgb_blocks[o])) != NULL) {
			const u_int take = MIN(n - got, 1U << o);

			block_remove(pg, o);
			block_trim(pgb, pg, o, take);
			for (u_int i = 0; i < take; i++)
#ifndef NO_EACH
				pgs[got++] = pg + i;
#else
				pgs[got++] = pg;
#endif
		}
	}
#ifndef NO_COUNT
	pgb->pgb_nfree -= got;
#endif
	return got;
}

/*
 * uvm_pgstore_lookup: the first page of the free block that a page is in, and
 * its order; NULL if the page is not here
 */
static struct vm_page *
uvm_pgstore_lookup(struct pgflbucket *pgb, struct vm_page *pg, u_int *orderp)
{
	const paddr_t pfn = PFN(pg);

	range_find(pgb, pfn);
	for (u_int o = 0; o < PGFL_ORDERS; o++) {
		const paddr_t off = pfn & (((paddr_t)1 << o) - 1);

#ifdef NO_LOOK
		if (o > 1)
			break;
#endif
		if (pfn - off < pgb->pgb_start)
			break;
		if ((pg - off)->offset == BLOCK_MARK(o)) {
			*orderp = o;
			return pg - off;
		}
	}
	return NULL;
}

/*
 * uvm_pgstore_take: take this very page, which is free and here
 */
static void
uvm_pgstore_take(struct pgflbucket *pgb, struct vm_page *pg)
{
	struct vm_page *head;
	u_int order;

	head = uvm_pgstore_lookup(pgb, pg, &order);
	if (head == NULL)
		CHECK(0, "found");
	block_remove(head, order);
	block_carve(pgb, head, order, pg);
}

static struct pgflbucket store[2];
static bool isfree[N];
static unsigned long ncases;

/* Page i is handed out. */
static void
out(const struct vm_page *pg, u_int b)
{
	const ptrdiff_t i = pg - page;

	CHECK(i >= 0 && i < N && isfree[i] && pg->bucket == b, "given");
	isfree[i] = false;
}

/* Whether a bucket has free pages. */
static bool
any(u_int b)
{

	for (u_int i = 0; i < N; i++)
		if (isfree[i] && page[i].bucket == b)
			return true;
	return false;
}

/* The mark that is on the pages around the segment. */
static voff_t
around(u_int marks)
{

	return marks == 0 ? 0 : BLOCK_MARK(marks - 1);
}

/*
 * What a page that is not here has for an offset: that in an object, or a tag
 * of uvm_pglist.c, made of a pointer.
 */
static voff_t
used(u_int i)
{
	static const uint64_t offsets[] = {
		0x5000, 0xffff800011223341, 0, 0xffffffff81223343,
		0x7f0011223341, 0x8122334181223341, 0xffff800011223340,
	};

	return (voff_t)offsets[i % (sizeof(offsets) / sizeof(offsets[0]))];
}

static void
setup(u_int free, u_int buckets, bool backwards, u_int marks)
{
	struct vm_page *pg;
	u_int i;

	memset(pages, 0, sizeof(pages));
	uvm_pgstore_init(&store[0]);
	uvm_pgstore_init(&store[1]);
	for (i = 0; i < AROUND; i++) {
		pages[i].offset = pages[AROUND + N + i].offset = around(marks);
		/* So that taking one off a list does no harm. */
		pages[i].list.le_prev = &pages[i].list.le_next;
		pages[AROUND + N + i].list.le_prev =
		    &pages[AROUND + N + i].list.le_next;
	}
	for (i = 0; i < N; i++) {
		page[i].offset = used(i);
		page[i].bucket = buckets >> i & 1;
		isfree[i] = free >> i & 1;
	}
	for (i = 0; i < N; i++) {
		pg = &page[backwards ? N - 1 - i : i];
		if (isfree[pg - page])
			uvm_pgstore_add(&store[pg->bucket], pg, 1);
	}
}

static void
check(u_int marks)
{
	bool seen[N] = { false };

	for (u_int i = 0; i < AROUND; i++)
		CHECK(pages[i].offset == around(marks) &&
		    pages[AROUND + N + i].offset == around(marks), "bounds");
	for (u_int b = 0; b < 2; b++) {
		uintptr_t n = 0;

		for (u_int o = 0; o < PGFL_ORDERS; o++) {
			const struct vm_page *pg;

			LIST_FOREACH(pg, &store[b].pgb_blocks[o], list) {
				const ptrdiff_t i = pg - page;
				const paddr_t bpfn = PFN(pg) ^ (1U << o);

				CHECK(i >= 0 && i + (1 << o) <= N, "bounds");
				CHECK(PFN(pg) % (1U << o) == 0, "aligned");
				for (u_int j = 0; j < 1U << o; j++) {
					CHECK(isfree[i + j] && !seen[i + j],
					    "partition");
					CHECK(page[i + j].bucket == b,
					    "bucket");
					seen[i + j] = true;
				}
				n += 1U << o;
				CHECK(o == PGFL_ORDERS - 1 || bpfn < START ||
				    bpfn >= START + N ||
				    page[bpfn - START].bucket != b ||
				    page[bpfn - START].offset != BLOCK_MARK(o),
				    "merged");
			}
		}
		CHECK(n == store[b].pgb_nfree, "count");
	}
	for (u_int i = 0; i < N; i++)
		CHECK(!isfree[i] || seen[i], "partition");
	ncases++;
}

/* Every call there is, each on a store with these free pages. */
static void
calls(u_int free, u_int buckets, bool backwards, u_int marks)
{
	struct vm_page *pg, *got[N + 1];
	u_int a, b, i, n, m;

#define	SETUP()	setup(free, buckets, backwards, marks)
	SETUP();
	check(marks);

	/* Pages in a row are added. */
	for (a = 0; a < N; a++) {
		for (n = 1; n <= N - a; n++) {
			b = buckets >> a & 1;
			if ((free >> (a + n - 1) & 1) != 0 ||
			    (buckets >> (a + n - 1) & 1) != b)
				break;
			SETUP();
			for (i = 0; i < n; i++)
				isfree[a + i] = true;
			uvm_pgstore_add(&store[b], &page[a], n);
			check(marks);
		}
	}

	for (b = 0; b < 2; b++) {
		/* A block. */
		for (a = 0; a < PGFL_ORDERS; a++) {
			SETUP();
			pg = uvm_pgstore_get(&store[b], a);
			if (pg == NULL) {
				for (i = a; i < PGFL_ORDERS; i++)
					CHECK(LIST_FIRST(&store[b].
					    pgb_blocks[i]) == NULL, "enough");
			} else {
				CHECK(PFN(pg) % (1U << a) == 0, "given");
				for (i = 0; i < 1U << a; i++)
					out(pg + i, b);
			}
			check(marks);
		}

		/* A page, of a color if possible. */
		for (a = 0; a < 4; a++) {
			SETUP();
			pg = uvm_pgstore_get_color(&store[b], a, 3);
			if (pg != NULL)
				out(pg, b);
			else
				CHECK(!any(b), "enough");
			check(marks);
		}

		/* A number of pages. */
		for (n = 1; n <= N + 1; n++) {
			SETUP();
			m = uvm_pgstore_get_pages(&store[b], got, n);
			CHECK(m <= n, "given");
			for (i = 0; i < m; i++)
				out(got[i], b);
			CHECK(m == n || !any(b), "enough");
			check(marks);
		}
	}

	/* A certain page. */
	for (a = 0; a < N; a++) {
		if ((free >> a & 1) == 0)
			continue;
		SETUP();
		uvm_pgstore_take(&store[page[a].bucket], &page[a]);
		out(&page[a], page[a].bucket);
		check(marks);
	}
}

int
main(void)
{

	for (u_int marks = 0; marks <= PGFL_ORDERS; marks++)
		for (u_int free = 0; free < 1U << N; free++)
			for (u_int buckets = 0; buckets < 1U << N; buckets++)
				for (int back = 0; back < 2; back++)
					calls(free, buckets, back, marks);
	printf("ok, %lu cases\n", ncases);
	return 0;
}
