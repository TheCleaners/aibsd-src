/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * The Processor Properties Topology Table (ACPI 6.5, 5.2.30): a tree of nodes
 * from the packages down to the processors, each with the caches that all
 * below it share.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/cpu.h>

#include <dev/acpi/acpivar.h>
#include <dev/acpi/acpi_pptt.h>

#define	PPTT_CACHES	16	/* of one processor, enough for five levels */
#define	PPTT_DEPTH	16	/* a parent may be wrong: no loops */

struct pptt_cache {
	uint32_t	pc_off;		/* where in the table */
	uint32_t	pc_node;	/* the node all below which share it */
};

/*
 * The structure at an offset in the table, or NULL if it isn't one of that
 * type and at least that long.
 */
static const void *
pptt_at(const ACPI_TABLE_HEADER *pptt, uint32_t off, uint8_t type, size_t len)
{
	const ACPI_SUBTABLE_HEADER *sh;

	if (off < sizeof(*pptt) || off > pptt->Length ||
	    pptt->Length - off < len)
		return NULL;
	sh = (const void *)((const char *)pptt + off);
	if (sh->Type != type || sh->Length < len ||
	    sh->Length > pptt->Length - off)
		return NULL;
	return sh;
}

static const ACPI_PPTT_PROCESSOR *
pptt_node(const ACPI_TABLE_HEADER *pptt, uint32_t off)
{
	const ACPI_PPTT_PROCESSOR *node;

	node = pptt_at(pptt, off, ACPI_PPTT_TYPE_PROCESSOR, sizeof(*node));
	if (node != NULL && node->NumberOfPrivResources >
	    (node->Header.Length - sizeof(*node)) / sizeof(uint32_t))
		return NULL;
	return node;
}

/* A cache that has data, perhaps with instructions. */
static const ACPI_PPTT_CACHE *
pptt_cache(const ACPI_TABLE_HEADER *pptt, uint32_t off)
{
	const ACPI_PPTT_CACHE *pc;

	pc = pptt_at(pptt, off, ACPI_PPTT_TYPE_CACHE, sizeof(*pc));
	if (pc != NULL && (pc->Flags & ACPI_PPTT_CACHE_TYPE_VALID) != 0 &&
	    (pc->Attributes & ACPI_PPTT_MASK_CACHE_TYPE) ==
	    ACPI_PPTT_CACHE_TYPE_INSTR)
		return NULL;
	return pc;
}

/*
 * Add a cache and those that come after it to the list, which is in order of
 * their levels.  One that is there already belongs to the node furthest up.
 */
static u_int
pptt_add(const ACPI_TABLE_HEADER *pptt, struct pptt_cache *list, u_int n,
    uint32_t off, uint32_t node)
{
	const ACPI_PPTT_CACHE *pc;
	u_int i, j, depth;

	for (depth = 0; depth < PPTT_DEPTH &&
	    (pc = pptt_cache(pptt, off)) != NULL; depth++) {
		for (i = 0; i < n && list[i].pc_off != off; i++)
			continue;
		if (i < n) {
			if (depth == 0)
				list[i].pc_node = node;
		} else if (n < PPTT_CACHES) {
			/* Before the next one, if that came first. */
			for (i = 0; i < n &&
			    list[i].pc_off != pc->NextLevelOfCache; i++)
				continue;
			for (j = n++; j > i; j--)
				list[j] = list[j - 1];
			list[i].pc_off = off;
			list[i].pc_node = node;
		}
		off = pc->NextLevelOfCache;
	}
	return n;
}

static u_int
pptt_kb(const ACPI_TABLE_HEADER *pptt, uint32_t off)
{
	const ACPI_PPTT_CACHE *pc = pptt_cache(pptt, off);

	return pc != NULL && (pc->Flags & ACPI_PPTT_SIZE_PROPERTY_VALID) != 0 ?
	    pc->Size / 1024 : 0;
}

/*
 * Is another node below the one at "off"?  Then it is a group of processors.
 * Old tables don't say so in the flags.
 */
static bool
pptt_group(const ACPI_TABLE_HEADER *pptt, uint32_t off)
{
	const ACPI_PPTT_PROCESSOR *node;
	const ACPI_SUBTABLE_HEADER *sh;
	uint32_t o;

	for (o = sizeof(*pptt); o + sizeof(*sh) <= pptt->Length;
	    o += sh->Length) {
		sh = (const void *)((const char *)pptt + o);
		if (sh->Length < sizeof(*sh))
			break;
		if ((node = pptt_node(pptt, o)) != NULL && node->Parent == off)
			return true;
	}
	return false;
}

static void
pptt_caches(const ACPI_TABLE_HEADER *pptt, struct cpu_info *ci, uint32_t uid)
{
	const ACPI_PPTT_PROCESSOR *node = NULL;
	const ACPI_SUBTABLE_HEADER *sh;
	struct pptt_cache list[PPTT_CACHES];
	const uint32_t *res;
	uint32_t off, core;
	u_int i, n, depth;

	/* The leaf: groups of processors can have an ID as well. */
	for (off = sizeof(*pptt); off + sizeof(*sh) <= pptt->Length;
	    off += sh->Length) {
		sh = (const void *)((const char *)pptt + off);
		if (sh->Length < sizeof(*sh))
			return;
		if ((node = pptt_node(pptt, off)) != NULL &&
		    (node->Flags & ACPI_PPTT_ACPI_PROCESSOR_ID_VALID) != 0 &&
		    node->AcpiProcessorId == uid &&
		    (pptt->Revision < 2 ? !pptt_group(pptt, off) :
		    (node->Flags & ACPI_PPTT_ACPI_LEAF_NODE) != 0))
			break;
		node = NULL;
	}
	if (node == NULL)
		return;
	core = (node->Flags & ACPI_PPTT_ACPI_PROCESSOR_IS_THREAD) != 0 ?
	    node->Parent : off;

	n = 0;
	for (depth = 0; depth < PPTT_DEPTH && node != NULL; depth++) {
		res = (const void *)(node + 1);
		for (i = 0; i < node->NumberOfPrivResources; i++)
			n = pptt_add(pptt, list, n, res[i], off);
		off = node->Parent;
		node = pptt_node(pptt, off);
	}

	/*
	 * If the last one is only for this core, there most likely is another
	 * cache or a bus between the cores that isn't described.  That says
	 * nothing about which are close.
	 */
	if (n == 0 || list[n - 1].pc_node == core ||
	    list[n - 1].pc_node == list[0].pc_node)
		return;
	cpu_topology_setcache(ci, list[n - 1].pc_node,
	    pptt_kb(pptt, list[n - 1].pc_off));
	/* The first level is never shared by cores. */
	if (n > 2)
		cpu_topology_setmid(ci, list[n - 2].pc_node,
		    pptt_kb(pptt, list[n - 2].pc_off));
}

/*
 * Tell the scheduler which caches the CPU with this ACPI processor UID uses.
 */
void
acpi_pptt_cpu_caches(struct cpu_info *ci, uint32_t uid)
{
	ACPI_TABLE_HEADER *pptt;

	if (ACPI_FAILURE(AcpiGetTable(ACPI_SIG_PPTT, 1, &pptt)))
		return;
	pptt_caches(pptt, ci, uid);
	AcpiPutTable(pptt);
}
