/*	$NetBSD$	*/

/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * Runs the loads of the kmem_load module and tells of each, in one line,
 * how fast it went and what the allocator counted meanwhile.
 *
 *	h_kmem_load [-x] [-b burst] [-c cpu,cpu,...] [-l seconds]
 *	    [-m module] [-p pattern] [-r repeats] [-s size] [-t threads]
 *
 * Without -t it runs with 1, 2, 4 ... threads up to the number of CPUs,
 * without -p all the patterns.  -c names the CPUs that the threads get, in
 * order; for "cross" the two of a pair are neighbours in it.  -x follows
 * objects between the CPUs (kern.poolsample).
 */

#include <sys/cdefs.h>
__RCSID("$NetBSD$");

#include <sys/param.h>
#include <sys/evcnt.h>
#include <sys/kmemstat.h>
#include <sys/module.h>
#include <sys/sysctl.h>

#include <err.h>
#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "kmem_load/kmem_load.h"

#define	MODULE_PATH	"/usr/tests/modules/kmem_load/kmem_load.kmod"

static const char *const patterns[KL_NPATTERN] = {
	[KL_SAME] = "same",
	[KL_CROSS] = "cross",
	[KL_BURST] = "burst",
	[KL_MIXED] = "mixed",
};

/* What the caches of kmem and the arenas have counted. */
struct counts {
	struct pool_stat	pool;
	struct vmem_stat	vmem;
	struct kmem_stat	kmem;
	uint64_t		tlb;	/* shootdowns for the kernel */
};

static bool have_counts;

/* An event counter of the interrupt type; 0 where there is none. */
static uint64_t
event(const char *group, const char *name)
{
	const int mib[4] = { CTL_KERN, KERN_EVCNT, EVCNT_TYPE_INTR,
	    KERN_EVCNT_COUNT_ANY };
	const struct evcnt_sysctl *ev;
	uint64_t count = 0;
	size_t len, i;
	char *buf;

	if ((buf = asysctl(mib, __arraycount(mib), &len)) == NULL)
		err(EXIT_FAILURE, "kern.evcnt");
	for (i = 0; i < len; i += ev->ev_len * sizeof(uint64_t)) {
		ev = (const void *)(buf + i);
		if (ev->ev_len == 0)
			break;
		if (strcmp(ev->ev_strings, group) == 0 &&
		    strcmp(ev->ev_strings + ev->ev_grouplen + 1, name) == 0)
			count += ev->ev_count;
	}
	free(buf);
	return count;
}

static void
counts_read(struct counts *c)
{
	const struct pool_stat *ps;
	const struct vmem_stat *vs;
	size_t len, i;
	char *buf;

	memset(c, 0, sizeof(*c));
	if (!have_counts)
		return;

	if ((buf = asysctlbyname("kern.poolstat", &len)) == NULL)
		err(EXIT_FAILURE, "kern.poolstat");
	for (i = 0; i < len; i += ps->ps_len) {
		ps = (const void *)(buf + i);
		if (ps->ps_len < sizeof(*ps))
			errx(EXIT_FAILURE, "kern.poolstat is of an older "
			    "kernel");
		if (strncmp(ps->ps_name, "kmem-", 5) != 0)
			continue;
#define	ADD(field)	c->pool.field += ps->field
		ADD(ps_npagealloc);
		ADD(ps_nshort);
		ADD(ps_nagain);
		ADD(ps_nlockwait);
		ADD(ps_lockwait_ns);
		ADD(ps_gets);
		ADD(ps_puts);
		ADD(ps_get_depot);
		ADD(ps_put_depot);
		ADD(ps_get_pool);
		ADD(ps_put_pool);
		ADD(ps_retry_depot);
		ADD(ps_retry_empty);
		ADD(ps_from_cpu);
		ADD(ps_from_llc);
		ADD(ps_nsample);
		ADD(ps_xcpu);
		ADD(ps_xllc);
#undef ADD
	}
	free(buf);

	if ((buf = asysctlbyname("kern.vmemstat", &len)) == NULL)
		err(EXIT_FAILURE, "kern.vmemstat");
	for (i = 0; i < len; i += vs->vs_len) {
		vs = (const void *)(buf + i);
		c->vmem.vs_nalloc += vs->vs_nalloc;
		c->vmem.vs_nstep += vs->vs_nstep;
		c->vmem.vs_nlockwait += vs->vs_nlockwait;
		c->vmem.vs_lockwait_ns += vs->vs_lockwait_ns;
	}
	free(buf);

	len = sizeof(c->kmem);
	if (sysctlbyname("kern.kmemstat", &c->kmem, &len, NULL, 0) == -1)
		err(EXIT_FAILURE, "kern.kmemstat");
	c->tlb = event("TLB", "shootdown kernel");
}

static void
header(void)
{

	printf("%-7s %3s %7s %8s %8s %5s", "pattern", "thr", "size",
	    "ns/op", "Mop/s", "slow%");
	if (have_counts) {
		printf(" %7s %7s %7s %7s %7s %7s %5s %5s %5s %5s"
		    " %6s %6s %6s %7s %7s %7s %7s",
		    "depot", "pool", "retryd", "retrye", "lockw", "lockus",
		    "gcpu%", "gllc%", "xcpu%", "xllc%",
		    "grow", "short", "again", "unmap", "tlb", "vlockw",
		    "vsteps");
	}
	printf("\n");
}

static double
percent(uint64_t part, uint64_t all)
{

	return all == 0 ? 0 : 100.0 * part / all;
}

static void
run(const struct kmem_load_req *q)
{
	struct counts a, b;
	struct kmem_load_res res;
	size_t len = sizeof(res);
	double kops, mean;

	counts_read(&a);
	if (sysctlbyname("kern.kmem_load.run", &res, &len, q,
	    sizeof(*q)) == -1)
		err(EXIT_FAILURE, "kern.kmem_load.run");
	counts_read(&b);
	if (res.kr_ops == 0)
		errx(EXIT_FAILURE, "nothing was done");

	/* How much less than the mean the slowest thread did. */
	mean = (double)res.kr_ops / (q->kq_pattern == KL_CROSS ?
	    q->kq_nthread / 2 : q->kq_nthread);
	printf("%-7s %3u %7u %8.2f %8.2f %5.1f", patterns[q->kq_pattern],
	    q->kq_nthread, q->kq_size, (double)res.kr_cpu_ns / res.kr_ops,
	    res.kr_ops * 1e3 / res.kr_wall_ns,
	    100.0 * (mean - res.kr_min_ops) / mean);
	if (have_counts) {
		/* For 1000 objects, but for the percentages and the pages. */
		kops = res.kr_ops / 1000.0;
#define	D(field)	(b.field - a.field)
		printf(" %7.2f %7.2f %7.2f %7.2f %7.2f %7.2f"
		    " %5.1f %5.1f %5.1f %5.1f"
		    " %6" PRIu64 " %6" PRIu64 " %6" PRIu64
		    " %7.2f %7.2f %7.2f %7.2f\n",
		    (D(pool.ps_get_depot) + D(pool.ps_put_depot)) / kops,
		    (D(pool.ps_get_pool) + D(pool.ps_put_pool)) / kops,
		    D(pool.ps_retry_depot) / kops,
		    D(pool.ps_retry_empty) / kops,
		    D(pool.ps_nlockwait) / kops,
		    D(pool.ps_lockwait_ns) / 1e3 / kops,
		    percent(D(pool.ps_from_cpu), D(pool.ps_get_depot)),
		    percent(D(pool.ps_from_llc), D(pool.ps_get_depot)),
		    percent(D(pool.ps_xcpu), D(pool.ps_nsample)),
		    percent(D(pool.ps_xllc), D(pool.ps_nsample)),
		    D(pool.ps_npagealloc), D(pool.ps_nshort),
		    D(pool.ps_nagain), D(kmem.ks_unmap) / kops, D(tlb) / kops,
		    D(vmem.vs_nlockwait) / kops, D(vmem.vs_nstep) / kops);
#undef D
	} else
		printf("\n");
	fflush(stdout);
}

__dead static void
usage(void)
{

	fprintf(stderr, "usage: %s [-x] [-b burst] [-c cpu,cpu,...] "
	    "[-l seconds] [-m module]\n"
	    "\t[-p same|cross|burst|mixed] [-r repeats] [-s size] "
	    "[-t threads]\n", getprogname());
	exit(EXIT_FAILURE);
}

static u_int
number(const char *arg, u_int max)
{
	intmax_t n;
	int e;

	n = strtoi(arg, NULL, 10, 1, max, &e);
	if (e != 0)
		errc(EXIT_FAILURE, e, "%s", arg);
	return n;
}

int
main(int argc, char **argv)
{
	modctl_load_t load = {
		.ml_filename = MODULE_PATH,
		.ml_flags = MODCTL_NO_PROP,
	};
	struct kmem_load_req q = {
		.kq_ms = 3000,
		.kq_size = 0,
		.kq_burst = 200,
	};
	u_int cpu[KL_MAXTHREAD];
	u_int i, ncpu, nlist = 0, nthread = 0, pattern = KL_NPATTERN, p;
	u_int repeats = 1, size = 0, t;
	int ch, old, on = 1;
	bool sample = false;
	size_t len;
	double seconds;
	char *s, *end;

	while ((ch = getopt(argc, argv, "b:c:l:m:p:r:s:t:x")) != -1) {
		switch (ch) {
		case 'b':
			q.kq_burst = number(optarg, 100000);
			break;
		case 'c':
			while ((s = strsep(&optarg, ",")) != NULL) {
				if (nlist == KL_MAXTHREAD)
					errx(EXIT_FAILURE, "too many CPUs");
				if (strcmp(s, "0") == 0)
					cpu[nlist++] = 0;
				else
					cpu[nlist++] = number(s, 65535);
			}
			break;
		case 'l':
			seconds = strtod(optarg, &end);
			if (*end != '\0' || seconds < 0.001 || seconds > 60)
				usage();
			q.kq_ms = (uint32_t)(seconds * 1000);
			break;
		case 'm':
			load.ml_filename = optarg;
			break;
		case 'p':
			for (pattern = 0; pattern < KL_NPATTERN; pattern++) {
				if (strcmp(optarg, patterns[pattern]) == 0)
					break;
			}
			if (pattern == KL_NPATTERN)
				usage();
			break;
		case 'r':
			repeats = number(optarg, 10000);
			break;
		case 's':
			size = number(optarg, 1024 * 1024);
			break;
		case 't':
			nthread = number(optarg, KL_MAXTHREAD);
			break;
		case 'x':
			sample = true;
			break;
		default:
			usage();
		}
	}
	if (argc != optind)
		usage();

	if (nlist == 0) {
		len = sizeof(ncpu);
		if (sysctlbyname("hw.ncpuonline", &ncpu, &len, NULL, 0) == -1)
			err(EXIT_FAILURE, "hw.ncpuonline");
		for (nlist = 0; nlist < MIN(ncpu, KL_MAXTHREAD); nlist++)
			cpu[nlist] = nlist;
	}
	if (nthread > nlist)
		errx(EXIT_FAILURE, "%u threads, but %u CPUs", nthread, nlist);
	for (i = 0; i < nlist; i++)
		q.kq_cpu[i] = cpu[i];

	if (modctl(MODCTL_LOAD, &load) == -1 && errno != EEXIST)
		err(EXIT_FAILURE, "%s", load.ml_filename);
	have_counts = sysctlbyname("kern.poolstat", NULL, &len, NULL, 0) == 0;
	len = sizeof(old);
	if (sample && sysctlbyname("kern.poolsample", &old, &len, &on,
	    sizeof(on)) == -1)
		err(EXIT_FAILURE, "kern.poolsample");

	header();
	for (p = 0; p < KL_NPATTERN; p++) {
		if (pattern != KL_NPATTERN && p != pattern)
			continue;
		q.kq_pattern = p;
		q.kq_size = size != 0 ? size : p == KL_MIXED ? 4096 : 64;
		for (t = nthread != 0 ? nthread : 1; t <= nlist;
		    t = t < nlist && 2 * t > nlist ? nlist : 2 * t) {
			if (p != KL_CROSS || t % 2 == 0) {
				q.kq_nthread = t;
				for (i = 0; i < repeats; i++)
					run(&q);
			}
			if (nthread != 0)
				break;
		}
	}

	if (sample && sysctlbyname("kern.poolsample", NULL, NULL, &old,
	    sizeof(old)) == -1)
		err(EXIT_FAILURE, "kern.poolsample");
	return EXIT_SUCCESS;
}
