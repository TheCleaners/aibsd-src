/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * uvm_pgstore.c: free pages kept as blocks
 *
 * The binary buddy system: a block of 2^n pages is aligned to its size, and
 * its buddy is the block that makes one of 2^(n+1) pages with it.  A block
 * that becomes free is merged with its buddy for as long as that is free as
 * a whole.  (K. C. Knowlton, "A fast storage allocator", CACM 8(10), 1965.
 * The order in which many pages at once are taken, smallest blocks first, is
 * that of FreeBSD's vm_phys_alloc_npages().)
 *
 * The first page of a free block has the order of the block in pg->offset, as
 * a small odd number.  No other page has such a value there, whether it is
 * within a block, in use, or free in the cache of a CPU: an offset in an
 * object is a multiple of the page size, and the marks of uvm_pglist.c are
 * made of pointers.  So a page's offset alone says whether it is the first of
 * a free block here, also while others that hold no lock of ours change the
 * pages they have.
 *
 * All of this is with the lock of the bucket held.  Every page has PG_FREE
 * while it is here; that is the business of the callers.
 */

#ifdef _KERNEL
#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>

#include <uvm/uvm.h>
#include <uvm/uvm_physseg.h>
#include <uvm/uvm_pglist.h>
#include <uvm/uvm_pgstore.h>
#endif

#define	BLOCK_MARK(order)	((voff_t)(order) * 2 + 1)
#define	PFN(pg)			atop(VM_PAGE_TO_PHYS(pg))

static inline bool
block_head_p(const struct vm_page *pg)
{

	/* Unsigned: a mark made of a kernel pointer is no small number. */
	return (pg->offset & 1) != 0 &&
	    (uint64_t)pg->offset < (uint64_t)BLOCK_MARK(PGFL_ORDERS);
}

static inline void
block_insert(struct pgflbucket *pgb, struct vm_page *pg, u_int order)
{

	KASSERT((PFN(pg) & (((paddr_t)1 << order) - 1)) == 0);
	pg->offset = BLOCK_MARK(order);
	LIST_INSERT_HEAD(&pgb->pgb_blocks[order], pg, pageq.list);
}

static inline void
block_remove(struct vm_page *pg, u_int order)
{

	KASSERT(pg->offset == BLOCK_MARK(order));
	LIST_REMOVE(pg, pageq.list);
	pg->offset = 0;
}

void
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
void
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
	uvm_physseg_t seg;

	if (__predict_true(pfn >= pgb->pgb_start && pfn < pgb->pgb_end))
		return;
	seg = uvm_physseg_find(pfn, NULL);
	KASSERT(uvm_physseg_valid_p(seg));
	pgb->pgb_start = uvm_physseg_get_start(seg);
	pgb->pgb_end = uvm_physseg_get_end(seg);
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

		if (bpfn < pgb->pgb_start || bpfn >= pgb->pgb_end)
			break;
		buddy = bpfn > pfn ? pg + (bpfn - pfn) : pg - (pfn - bpfn);
		if (buddy->offset != BLOCK_MARK(order) ||
		    uvm_page_get_bucket(buddy) != uvm_page_get_bucket(pg))
			break;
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
void
uvm_pgstore_add(struct pgflbucket *pgb, struct vm_page *pg, u_int n)
{
	paddr_t pfn = PFN(pg);

	range_find(pgb, pfn);
	KASSERT(n <= pgb->pgb_end - pfn);
	pgb->pgb_nfree += n;
	while (n > 0) {
		u_int order = 0;

		KASSERT(!block_head_p(pg));
		while (order < PGFL_ORDERS - 1 && n >= 2U << order &&
		    (pfn & ((paddr_t)1 << order)) == 0)
			order++;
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
struct vm_page *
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
	KASSERT(head == pg);
	pgb->pgb_nfree--;
}

/*
 * uvm_pgstore_get_color: a page of a colour if one is easily found
 *
 * => any other page if not, NULL if there is none at all
 */
struct vm_page *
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
u_int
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
				pgs[got++] = pg + i;
		}
	}
	pgb->pgb_nfree -= got;
	return got;
}

/*
 * uvm_pgstore_lookup: the first page of the free block that a page is in, and
 * its order; NULL if the page is not here
 */
struct vm_page *
uvm_pgstore_lookup(struct pgflbucket *pgb, struct vm_page *pg, u_int *orderp)
{
	const paddr_t pfn = PFN(pg);

	range_find(pgb, pfn);
	for (u_int o = 0; o < PGFL_ORDERS; o++) {
		const paddr_t off = pfn & (((paddr_t)1 << o) - 1);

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
void
uvm_pgstore_take(struct pgflbucket *pgb, struct vm_page *pg)
{
	struct vm_page *head;
	u_int order;

	head = uvm_pgstore_lookup(pgb, pg, &order);
	if (head == NULL)
		panic("%s: page %p is not here", __func__, pg);
	block_remove(head, order);
	block_carve(pgb, head, order, pg);
}
