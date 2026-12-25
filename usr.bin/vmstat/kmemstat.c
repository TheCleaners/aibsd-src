/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * vmstat -k: where the memory of the kernel's allocators is, and what they
 * do.  A line has as many words as the header above it.
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/kmemstat.h>
#include <sys/sysctl.h>

#include <err.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kmemstat.h"

/* An array from sysctl(3) whose elements may be longer than we know. */
struct table {
	char	*buf;
	size_t	len;
};

static struct table
table_read(const char *name)
{
	struct table t;

	if ((t.buf = asysctlbyname(name, &t.len)) == NULL)
		err(EXIT_FAILURE, "sysctl %s", name);
	return t;
}

/* Element at *offp, or what there is of it, and move on; false at the end. */
static bool
table_next(const struct table *t, size_t *offp, void *elem, size_t size)
{
	uint32_t len;

	if (*offp + sizeof(len) > t->len)
		return false;
	memcpy(&len, t->buf + *offp, sizeof(len));
	if (len < sizeof(len) || len > t->len - *offp)
		return false;
	memset(elem, 0, size);
	memcpy(elem, t->buf + *offp, MIN(len, size));
	*offp += len;
	return true;
}

static double
ratio(uint64_t a, uint64_t b)
{

	return b == 0 ? 0 : (double)a / b;
}

/* The counters less those of the last display. */
#define	SUB(p, field)	(p)->field -= MIN(o.field, (p)->field)

static void
pool_since(struct pool_stat *ps, const struct table *last)
{
	struct pool_stat o;
	size_t off = 0;

	if (last->buf == NULL)
		return;
	while (table_next(last, &off, &o, sizeof(o))) {
		if (strcmp(o.ps_name, ps->ps_name) != 0 ||
		    o.ps_size != ps->ps_size || o.ps_nget > ps->ps_nget)
			continue;
		SUB(ps, ps_nget);
		SUB(ps, ps_nput);
		SUB(ps, ps_nfail);
		SUB(ps, ps_npagealloc);
		SUB(ps, ps_npagefree);
		SUB(ps, ps_nshort);
		SUB(ps, ps_nagain);
		SUB(ps, ps_nlimitwait);
		SUB(ps, ps_nlockwait);
		SUB(ps, ps_lockwait_ns);
		SUB(ps, ps_gets);
		SUB(ps, ps_puts);
		SUB(ps, ps_get_depot);
		SUB(ps, ps_put_depot);
		SUB(ps, ps_get_pool);
		SUB(ps, ps_put_pool);
		SUB(ps, ps_retry_depot);
		SUB(ps, ps_retry_empty);
		SUB(ps, ps_from_cpu);
		SUB(ps, ps_from_llc);
		SUB(ps, ps_putmore);
		SUB(ps, ps_nsample);
		SUB(ps, ps_xcpu);
		SUB(ps, ps_xllc);
		return;
	}
}

static void
vmem_since(struct vmem_stat *vs, const struct table *last)
{
	struct vmem_stat o;
	size_t off = 0;

	if (last->buf == NULL)
		return;
	while (table_next(last, &off, &o, sizeof(o))) {
		if (strcmp(o.vs_name, vs->vs_name) != 0 ||
		    o.vs_nalloc > vs->vs_nalloc)
			continue;
		SUB(vs, vs_nalloc);
		SUB(vs, vs_nfail);
		SUB(vs, vs_nfree);
		SUB(vs, vs_nimport);
		SUB(vs, vs_nsleep);
		SUB(vs, vs_nstep);
		SUB(vs, vs_nlockwait);
		SUB(vs, vs_lockwait_ns);
		return;
	}
}

/*
 * The free objects in the cache of a pool, for a caller that goes through
 * the pools in the order that the kernel has them.  The caller may know the
 * first bytes of the name only.  Without a name, start again.
 */
uint64_t
kmemstat_cached(const char *name, size_t namesize, uint64_t size)
{
	static struct table t;
	static size_t off;
	struct pool_stat ps;
	size_t o;

	if (name == NULL) {
		free(t.buf);
		/* An older kernel does not have it. */
		t.buf = asysctlbyname("kern.poolstat", &t.len);
		if (t.buf == NULL)
			t.len = 0;
		off = 0;
		return 0;
	}
	for (o = off; table_next(&t, &o, &ps, sizeof(ps));) {
		if (strncmp(ps.ps_name, name, namesize - 1) == 0 &&
		    ps.ps_size == size) {
			off = o;
			return ps.ps_cpuobj + ps.ps_depotobj;
		}
	}
	return 0;
}

#define	KB(bytes)	((bytes) / 1024)

static void
pool_memory(const struct table *t, int verbose)
{
	struct pool_stat ps;
	uint64_t used, partial, empty, total, known;
	uint64_t sum[7] = { 0 };
	size_t off = 0;
	char asked[24];

	printf("Memory of the pools, in kilobytes\n");
	printf("%-16s %7s %9s %9s %9s %8s %8s %8s %8s %8s\n",
	    "Name", "Size", "Total", "Used", "Asked", "CPUs", "Global",
	    "Partial", "Empty", "Rest");
	while (table_next(t, &off, &ps, sizeof(ps))) {
		if (ps.ps_npages == 0 && !verbose)
			continue;
		total = ps.ps_npages * ps.ps_pagesize;
		used = ps.ps_nout -
		    MIN(ps.ps_cpuobj + ps.ps_depotobj, ps.ps_nout);
		empty = ps.ps_nidle * ps.ps_pagesize;
		partial = ps.ps_nitems -
		    MIN(ps.ps_nidle * ps.ps_itemsperpage, ps.ps_nitems);
		known = (used + ps.ps_cpuobj + ps.ps_depotobj + partial) *
		    ps.ps_size + empty;
		if (ps.ps_asked != 0)
			snprintf(asked, sizeof(asked), "%" PRIu64,
			    KB(ps.ps_asked));
		else
			strlcpy(asked, "-", sizeof(asked));
		printf("%-16s %7" PRIu64 " %9" PRIu64 " %9" PRIu64 " %9s"
		    " %8" PRIu64 " %8" PRIu64 " %8" PRIu64 " %8" PRIu64
		    " %8" PRIu64 "\n",
		    ps.ps_name, ps.ps_size, KB(total),
		    KB(used * ps.ps_size), asked,
		    KB(ps.ps_cpuobj * ps.ps_size),
		    KB(ps.ps_depotobj * ps.ps_size),
		    KB(partial * ps.ps_size), KB(empty),
		    KB(total - MIN(known, total)));
		sum[0] += total;
		sum[1] += used * ps.ps_size;
		sum[2] += ps.ps_cpuobj * ps.ps_size;
		sum[3] += ps.ps_depotobj * ps.ps_size;
		sum[4] += partial * ps.ps_size;
		sum[5] += empty;
		sum[6] += total - MIN(known, total);
	}
	printf("%-16s %7s %9" PRIu64 " %9" PRIu64 " %9s %8" PRIu64
	    " %8" PRIu64 " %8" PRIu64 " %8" PRIu64 " %8" PRIu64 "\n\n",
	    "Totals", "-", KB(sum[0]), KB(sum[1]), "-", KB(sum[2]),
	    KB(sum[3]), KB(sum[4]), KB(sum[5]), KB(sum[6]));
}

static void
pool_traffic(const struct table *t, const struct table *last, int verbose)
{
	struct pool_stat ps;
	uint64_t all, depot, pool;
	size_t off = 0;

	printf("Requests to the caches of pools\n");
	printf("%-16s %12s %6s %6s %6s %9s %8s %8s %6s %6s %6s %6s %6s\n",
	    "Name", "Requests", "CPU%", "Glob%", "Pool%", "NoGroup",
	    "Retry/k", "RetryE/k", "GCPU%", "GLLC%", "More%", "XCPU%",
	    "XLLC%");
	while (table_next(t, &off, &ps, sizeof(ps))) {
		if (ps.ps_groupsize == 0)
			continue;
		pool_since(&ps, last);
		depot = ps.ps_get_depot + ps.ps_put_depot;
		pool = ps.ps_get_pool + ps.ps_put_pool;
		all = ps.ps_gets + ps.ps_puts + pool;
		if (all == 0 && !verbose)
			continue;
		printf("%-16s %12" PRIu64 " %6.2f %6.2f %6.2f %9" PRIu64
		    " %8.2f %8.2f %6.1f %6.1f %6.1f %6.1f %6.1f\n",
		    ps.ps_name, all,
		    100 * ratio(all - MIN(depot + pool, all), all),
		    100 * ratio(depot, all), 100 * ratio(pool, all),
		    ps.ps_put_pool,
		    1000 * ratio(ps.ps_retry_depot, depot),
		    1000 * ratio(ps.ps_retry_empty, depot),
		    100 * ratio(ps.ps_from_cpu, ps.ps_get_depot),
		    100 * ratio(ps.ps_from_llc, ps.ps_get_depot),
		    100 * ratio(ps.ps_putmore, ps.ps_puts + ps.ps_put_pool),
		    100 * ratio(ps.ps_xcpu, ps.ps_nsample),
		    100 * ratio(ps.ps_xllc, ps.ps_nsample));
	}
	printf("\n");
}

static void
pool_pages(const struct table *t, const struct table *last, int verbose)
{
	struct pool_stat ps;
	size_t off = 0;

	printf("Pages and locks of the pools\n");
	printf("%-16s %10s %10s %10s %8s %8s %8s %10s %8s\n",
	    "Name", "PgAlloc", "PgFree", "Fail", "Short", "Again", "LimitW",
	    "LockW", "LockNS");
	while (table_next(t, &off, &ps, sizeof(ps))) {
		pool_since(&ps, last);
		if (ps.ps_npagealloc == 0 && ps.ps_npagefree == 0 &&
		    ps.ps_nlockwait == 0 && ps.ps_nfail == 0 &&
		    ps.ps_nlimitwait == 0 && !verbose)
			continue;
		printf("%-16s %10" PRIu64 " %10" PRIu64 " %10" PRIu64
		    " %8" PRIu64 " %8" PRIu64 " %8" PRIu64 " %10" PRIu64
		    " %8.0f\n",
		    ps.ps_name, ps.ps_npagealloc, ps.ps_npagefree,
		    ps.ps_nfail, ps.ps_nshort, ps.ps_nagain,
		    ps.ps_nlimitwait, ps.ps_nlockwait,
		    ratio(ps.ps_lockwait_ns, ps.ps_nlockwait));
	}
	printf("\n");
}

static void
arenas(const struct table *t, const struct table *last, int verbose)
{
	struct vmem_stat vs;
	size_t off = 0;

	printf("Arenas of address space and other numbers\n");
	printf("%-16s %12s %12s %10s %8s %10s %8s %8s %7s %7s %10s %8s\n",
	    "Name", "Size", "InUse", "Alloc", "Fail", "Free", "Import",
	    "Sleep", "Steps", "MaxStep", "LockW", "LockNS");
	while (table_next(t, &off, &vs, sizeof(vs))) {
		vmem_since(&vs, last);
		if (vs.vs_nalloc == 0 && vs.vs_nfail == 0 && !verbose)
			continue;
		printf("%-16s %12" PRIx64 " %12" PRIx64 " %10" PRIu64
		    " %8" PRIu64 " %10" PRIu64 " %8" PRIu64 " %8" PRIu64
		    " %7.1f %7" PRIu64 " %10" PRIu64 " %8.0f\n",
		    vs.vs_name, vs.vs_size, vs.vs_inuse, vs.vs_nalloc,
		    vs.vs_nfail, vs.vs_nfree, vs.vs_nimport, vs.vs_nsleep,
		    ratio(vs.vs_nstep, vs.vs_nalloc + vs.vs_nfail),
		    vs.vs_maxstep, vs.vs_nlockwait,
		    ratio(vs.vs_lockwait_ns, vs.vs_nlockwait));
	}
	printf("\n");
}

void
dokmemstat(int verbose)
{
	static struct table lastpool, lastvmem;
	static struct kmem_stat lastkmem;
	struct table pool, vmem;
	struct kmem_stat ks;
	size_t len = sizeof(ks);

	pool = table_read("kern.poolstat");
	vmem = table_read("kern.vmemstat");
	memset(&ks, 0, sizeof(ks));
	if (sysctlbyname("kern.kmemstat", &ks, &len, NULL, 0) == -1)
		err(EXIT_FAILURE, "sysctl kern.kmemstat");

	pool_memory(&pool, verbose);
	pool_traffic(&pool, &lastpool, verbose);
	pool_pages(&pool, &lastpool, verbose);
	arenas(&vmem, &lastvmem, verbose);
	printf("%" PRIu64 " large allocations of kmem; %" PRIu64
	    "K asked for in %" PRIu64 " pages in use\n",
	    ks.ks_large - lastkmem.ks_large, KB(ks.ks_large_bytes),
	    ks.ks_large_pages);
	printf("%" PRIu64 " removals of kernel mappings, %" PRIu64
	    " pages\n", ks.ks_unmap - lastkmem.ks_unmap,
	    ks.ks_unmap_pages - lastkmem.ks_unmap_pages);

	free(lastpool.buf);
	free(lastvmem.buf);
	lastpool = pool;
	lastvmem = vmem;
	lastkmem = ks;
}
