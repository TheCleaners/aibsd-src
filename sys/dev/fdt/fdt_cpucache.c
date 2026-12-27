/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The caches that CPUs share, as the device tree has them: each CPU and each
 * cache names the next one with "next-level-cache".
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/cpu.h>

#include <dev/fdt/fdtvar.h>

#define	FDT_CACHE_LEVELS	8	/* there may be a loop */

/*
 * Follow the chain from a CPU: the last cache, and in *mid the one before
 * it.  Each is -1 if there is none.
 */
static int
fdt_cpucache_last(int cpu, int *mid)
{
	int last = -1, next;
	u_int i;

	*mid = -1;
	next = fdtbus_get_phandle(cpu, "next-level-cache");
	if (next < 0)
		next = fdtbus_get_phandle(cpu, "l2-cache");
	for (i = 0; next >= 0 && next != cpu && i < FDT_CACHE_LEVELS; i++) {
		*mid = last;
		last = next;
		next = fdtbus_get_phandle(last, "next-level-cache");
	}
	return last;
}

static u_int
fdt_cpucache_kb(int cache)
{
	uint32_t size;

	if (of_getprop_uint32(cache, "cache-size", &size) != 0)
		return 0;
	return size / 1024;
}

/*
 * Tell the scheduler which caches the CPU at "phandle" uses.  If no other CPU
 * uses the last one, there most likely is another cache or a bus between them
 * that isn't described, so that says nothing about which are close.
 */
void
fdtbus_cpu_caches(struct cpu_info *ci, int phandle)
{
	const char *type;
	int child, last, mid, other;

	last = fdt_cpucache_last(phandle, &mid);
	if (last < 0)
		return;
	for (child = OF_child(OF_parent(phandle)); child > 0;
	    child = OF_peer(child)) {
		/* There are caches among them, too. */
		type = fdtbus_get_string(child, "device_type");
		if (child != phandle &&
		    type != NULL && strcmp(type, "cpu") == 0 &&
		    fdt_cpucache_last(child, &other) == last)
			break;
	}
	if (child <= 0)
		return;

	cpu_topology_setcache(ci, (u_int)last, fdt_cpucache_kb(last));
	if (mid > 0)
		cpu_topology_setmid(ci, (u_int)mid, fdt_cpucache_kb(mid));
}
