/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */


/*
 * Linux's device-tree API over NetBSD's flattened device tree.  A
 * struct device_node is made for an FDT node on first use and kept for
 * the life of the kernel: the tree does not change, and Linux code
 * compares node pointers.  Properties point into the FDT blob.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/endian.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/once.h>
#include <sys/queue.h>
#include <sys/systm.h>

#include <dev/fdt/fdtvar.h>

#include <linux/of.h>
#include <linux/of_graph.h>
#include <linux/of_device.h>
#include <linux/device.h>
#include <linux/dma-mapping.h>
#include <linux/err.h>
#include <linux/interrupt.h>
#include <linux/ioport.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

struct of_node_entry {
	struct device_node		one_node;
	LIST_ENTRY(of_node_entry)	one_list;
};

static kmutex_t of_lock;
static LIST_HEAD(, of_node_entry) of_nodes = LIST_HEAD_INITIALIZER(of_nodes);
static ONCE_DECL(of_once);

static int
of_init(void)
{
	mutex_init(&of_lock, MUTEX_DEFAULT, IPL_NONE);
	return 0;
}

/* The node of OF handle phandle, made on first use; NULL for none.  */
struct device_node *
linux_of_node(int phandle)
{
	struct of_node_entry *e, *n;
	char path[256];
	const char *base, *at;

	if (phandle <= 0)
		return NULL;
	RUN_ONCE(&of_once, of_init);

	mutex_enter(&of_lock);
	LIST_FOREACH(e, &of_nodes, one_list) {
		if (e->one_node.phandle == phandle) {
			mutex_exit(&of_lock);
			return &e->one_node;
		}
	}
	mutex_exit(&of_lock);

	if (!fdtbus_get_path(phandle, path, sizeof(path)))
		return NULL;
	base = strrchr(path, '/');
	base = base != NULL ? base + 1 : path;

	n = kmem_zalloc(sizeof(*n), KM_SLEEP);
	n->one_node.phandle = phandle;
	n->one_node.parent = linux_of_node(OF_parent(phandle));
	n->one_node.full_name = kmem_strdupsize(base, NULL, KM_SLEEP);
	if ((at = strchr(base, '@')) != NULL) {
		char *name = kmem_zalloc(at - base + 1, KM_SLEEP);

		memcpy(name, base, at - base);
		n->one_node.name = name;
	} else {
		n->one_node.name = n->one_node.full_name;
	}

	mutex_enter(&of_lock);
	LIST_FOREACH(e, &of_nodes, one_list) {
		if (e->one_node.phandle == phandle)
			break;
	}
	if (e == NULL) {
		LIST_INSERT_HEAD(&of_nodes, n, one_list);
		mutex_exit(&of_lock);
		return &n->one_node;
	}
	mutex_exit(&of_lock);	/* lost a race; use the other */
	if (n->one_node.name != n->one_node.full_name)
		kmem_strfree(__UNCONST(n->one_node.name));
	kmem_strfree(__UNCONST(n->one_node.full_name));
	kmem_free(n, sizeof(*n));
	return &e->one_node;
}

struct device_node *
of_node_get(struct device_node *np)
{
	return np;
}

void
of_node_put(struct device_node *np)
{
	(void)np;
}

/* The node of a phandle as the device tree spells it (a cell value).  */
struct device_node *
of_find_node_by_phandle(int native)
{
	return linux_of_node(fdtbus_get_phandle_from_native(native));
}

bool
of_device_is_available(const struct device_node *np)
{
	return np != NULL && fdtbus_status_okay(np->phandle);
}

/*
 * Linux's score: higher for a compatible string earlier in the node's
 * list, 0 for none.
 */
static int
of_compat_score(const struct device_node *np, const char *compat)
{
	const char *s;
	u_int i;

	for (i = 0; (s = fdtbus_get_string_index(np->phandle, "compatible",
	    i)) != NULL; i++) {
		if (strcmp(s, compat) == 0)
			return INT_MAX - i;
	}
	return 0;
}

int
of_device_is_compatible(const struct device_node *np, const char *compat)
{
	if (np == NULL || compat == NULL)
		return 0;
	return of_compat_score(np, compat) != 0;
}

struct property *
of_find_property(const struct device_node *cnp, const char *name, int *lenp)
{
	struct device_node *np = __UNCONST(cnp);
	struct property *p, *n;
	const void *value;
	int len;

	if (np == NULL || name == NULL)
		return NULL;
	if ((value = fdtbus_get_prop(np->phandle, name, &len)) == NULL)
		return NULL;
	if (lenp != NULL)
		*lenp = len;

	mutex_enter(&of_lock);
	for (p = np->properties; p != NULL; p = p->next) {
		if (strcmp(p->name, name) == 0)
			break;
	}
	mutex_exit(&of_lock);
	if (p != NULL)
		return p;

	n = kmem_zalloc(sizeof(*n), KM_SLEEP);
	n->name = kmem_strdupsize(name, NULL, KM_SLEEP);
	n->length = len;
	n->value = __UNCONST(value);
	mutex_enter(&of_lock);
	for (p = np->properties; p != NULL; p = p->next) {
		if (strcmp(p->name, name) == 0)
			break;
	}
	if (p == NULL) {
		n->next = np->properties;
		np->properties = n;
		p = n;
		n = NULL;
	}
	mutex_exit(&of_lock);
	if (n != NULL) {
		kmem_strfree(n->name);
		kmem_free(n, sizeof(*n));
	}
	return p;
}

const void *
of_get_property(const struct device_node *np, const char *name, int *lenp)
{
	if (np == NULL)
		return NULL;
	return fdtbus_get_prop(np->phandle, name, lenp);
}

int
of_property_read_u32_index(const struct device_node *np, const char *name,
    uint32_t index, uint32_t *valuep)
{
	const uint32_t *v;
	int len;

	if (np == NULL)
		return -EINVAL;
	if ((v = fdtbus_get_prop(np->phandle, name, &len)) == NULL)
		return -EINVAL;
	if ((size_t)len < (index + 1) * sizeof(*v))
		return -EOVERFLOW;
	*valuep = be32toh(v[index]);
	return 0;
}

int
of_property_read_u32_array(const struct device_node *np, const char *name,
    uint32_t *values, size_t n)
{
	const uint32_t *v;
	size_t i;
	int len;

	if (np == NULL)
		return -EINVAL;
	if ((v = fdtbus_get_prop(np->phandle, name, &len)) == NULL)
		return -EINVAL;
	if (len == 0)
		return -ENODATA;
	if ((size_t)len < n * sizeof(*v))
		return -EOVERFLOW;
	for (i = 0; i < n; i++)
		values[i] = be32toh(v[i]);
	return 0;
}

int
of_property_read_u64(const struct device_node *np, const char *name,
    uint64_t *valuep)
{
	const uint32_t *v;
	int len;

	if (np == NULL)
		return -EINVAL;
	if ((v = fdtbus_get_prop(np->phandle, name, &len)) == NULL)
		return -EINVAL;
	if (len < 8)
		return -EOVERFLOW;
	*valuep = ((uint64_t)be32toh(v[0]) << 32) | be32toh(v[1]);
	return 0;
}

int
of_property_read_string_index(const struct device_node *np,
    const char *name, int index, const char **valuep)
{
	const char *s;

	if (np == NULL || index < 0)
		return -EINVAL;
	if (fdtbus_get_prop(np->phandle, name, NULL) == NULL)
		return -EINVAL;
	if ((s = fdtbus_get_string_index(np->phandle, name, index)) == NULL)
		return -ENODATA;
	*valuep = s;
	return 0;
}

int
of_property_read_string(const struct device_node *np, const char *name,
    const char **valuep)
{
	return of_property_read_string_index(np, name, 0, valuep);
}

int
of_property_match_string(const struct device_node *np, const char *name,
    const char *string)
{
	const char *s;
	u_int i;

	if (np == NULL || string == NULL)
		return -EINVAL;
	if (fdtbus_get_prop(np->phandle, name, NULL) == NULL)
		return -EINVAL;
	for (i = 0; (s = fdtbus_get_string_index(np->phandle, name, i))
	    != NULL; i++) {
		if (strcmp(s, string) == 0)
			return i;
	}
	return -ENODATA;
}

int
of_property_count_elems_of_size(const struct device_node *np,
    const char *name, int elem_size)
{
	int len;

	if (np == NULL || elem_size <= 0)
		return -EINVAL;
	if (fdtbus_get_prop(np->phandle, name, &len) == NULL)
		return -EINVAL;
	if (len % elem_size)
		return -EINVAL;
	return len / elem_size;
}

int
of_parse_phandle_with_args(const struct device_node *np, const char *name,
    const char *cells_name, int index, struct of_phandle_args *args)
{
	const uint32_t *v;
	int len, n, i, cur, target;
	uint32_t ncells;

	if (np == NULL || index < 0)
		return -EINVAL;
	if ((v = fdtbus_get_prop(np->phandle, name, &len)) == NULL)
		return -ENOENT;
	n = len / sizeof(*v);
	for (i = 0, cur = 0; i < n; cur++) {
		/* A zero phandle is an empty slot of one cell.  */
		if (v[i] == 0) {
			if (cur == index)
				return -ENOENT;
			i++;
			continue;
		}
		target = fdtbus_get_phandle_from_native(be32toh(v[i]));
		if (target <= 0)
			return -EINVAL;
		ncells = 0;
		if (cells_name != NULL && of_getprop_uint32(target,
			cells_name, &ncells) != 0)
			return -EINVAL;
		if (i + 1 + (int)ncells > n ||
		    ncells > __arraycount(args->args))
			return -EINVAL;
		if (cur == index) {
			if (args != NULL) {
				args->np = linux_of_node(target);
				args->args_count = ncells;
				for (uint32_t c = 0; c < ncells; c++)
					args->args[c] = be32toh(v[i + 1 + c]);
			}
			return 0;
		}
		i += 1 + ncells;
	}
	return -ENOENT;
}

struct device_node *
of_parse_phandle(const struct device_node *np, const char *name, int index)
{
	struct of_phandle_args args;

	if (of_parse_phandle_with_args(np, name, NULL, index, &args) != 0)
		return NULL;
	return args.np;
}

struct device_node *
of_get_parent(const struct device_node *np)
{
	if (np == NULL)
		return NULL;
	return linux_of_node(OF_parent(np->phandle));
}

struct device_node *
of_get_next_child(const struct device_node *parent, struct device_node *prev)
{
	int child;

	if (parent == NULL)
		return NULL;
	child = prev == NULL ? OF_child(parent->phandle) :
	    OF_peer(prev->phandle);
	return linux_of_node(child);
}

struct device_node *
of_get_child_by_name(const struct device_node *parent, const char *name)
{
	struct device_node *child;

	for_each_child_of_node(parent, child) {
		if (strcmp(child->name, name) == 0)
			return child;
	}
	return NULL;
}

/*
 * Graphs; see <linux/of_graph.h>.  Nodes live as long as the tree, so
 * of_node_put has nothing to give back and these take no references.
 */

bool
of_graph_is_present(const struct device_node *np)
{
	struct device_node *ports;

	if (np == NULL)
		return false;
	if ((ports = of_get_child_by_name(np, "ports")) != NULL)
		np = ports;
	return of_get_child_by_name(np, "port") != NULL;
}

/* A port's or endpoint's number, its "reg" (0 without one).  */
static unsigned
of_graph_reg(const struct device_node *np)
{
	uint32_t reg;

	if (of_property_read_u32(np, "reg", &reg) != 0)
		reg = 0;
	return reg;
}

int
of_graph_parse_endpoint(const struct device_node *ep,
    struct of_endpoint *endpoint)
{

	memset(endpoint, 0, sizeof(*endpoint));
	endpoint->local_node = ep;
	endpoint->id = of_graph_reg(ep);
	if (ep->parent != NULL)
		endpoint->port = of_graph_reg(ep->parent);
	return 0;
}

/*
 * The endpoint after prev (NULL: the first) of all the ports of
 * device parent, in tree order; NULL after the last.
 */
struct device_node *
of_graph_get_next_endpoint(const struct device_node *parent,
    struct device_node *prev)
{
	struct device_node *ports, *port, *ep;

	if (parent == NULL)
		return NULL;
	if (prev == NULL) {
		if ((ports = of_get_child_by_name(parent, "ports")) != NULL)
			parent = ports;
		port = NULL;
		ep = NULL;
	} else {
		port = prev->parent;
		parent = port->parent;
		ep = prev;
	}

	for (;;) {
		if (port != NULL) {
			while ((ep = of_get_next_child(port, ep)) != NULL) {
				if (of_node_name_eq(ep, "endpoint"))
					return ep;
			}
		}
		/* The next port.  */
		do {
			port = of_get_next_child(parent, port);
		} while (port != NULL && !of_node_name_eq(port, "port"));
		if (port == NULL)
			return NULL;
		ep = NULL;
	}
}

/*
 * The endpoint reg of port port_reg of device parent; -1 for either
 * matches any.
 */
struct device_node *
of_graph_get_endpoint_by_regs(const struct device_node *parent,
    int port_reg, int reg)
{
	struct of_endpoint e;
	struct device_node *ep;

	for_each_endpoint_of_node(parent, ep) {
		of_graph_parse_endpoint(ep, &e);
		if ((port_reg == -1 || e.port == (unsigned)port_reg) &&
		    (reg == -1 || e.id == (unsigned)reg))
			return ep;
	}
	return NULL;
}

struct device_node *
of_graph_get_remote_endpoint(const struct device_node *ep)
{
	return of_parse_phandle(ep, "remote-endpoint", 0);
}

/* The device a port belongs to (above its "ports" node, if any).  */
struct device_node *
of_graph_get_port_parent(struct device_node *port)
{
	struct device_node *np;

	if (port == NULL || (np = port->parent) == NULL)
		return NULL;
	if (of_node_name_eq(np, "ports"))
		np = np->parent;
	return np;
}

struct device_node *
of_graph_get_remote_port(const struct device_node *ep)
{
	struct device_node *remote = of_graph_get_remote_endpoint(ep);

	return remote != NULL ? remote->parent : NULL;
}

struct device_node *
of_graph_get_remote_port_parent(const struct device_node *ep)
{
	return of_graph_get_port_parent(of_graph_get_remote_port(ep));
}

/*
 * The device at the other end of endpoint `endpoint' of port `port' of
 * device np, if it is enabled.
 */
struct device_node *
of_graph_get_remote_node(const struct device_node *np, uint32_t port,
    uint32_t endpoint)
{
	struct device_node *ep, *remote;

	if ((ep = of_graph_get_endpoint_by_regs(np, port, endpoint)) == NULL)
		return NULL;
	if ((remote = of_graph_get_remote_port_parent(ep)) == NULL ||
	    !of_device_is_available(remote))
		return NULL;
	return remote;
}

/* The node after phandle in a depth-first walk of the tree, or 0.  */
static int
of_walk_next(int phandle)
{
	int next;

	if ((next = OF_child(phandle)) > 0)
		return next;
	for (; phandle > 0; phandle = OF_parent(phandle)) {
		if ((next = OF_peer(phandle)) > 0)
			return next;
	}
	return 0;
}

struct device_node *
of_find_compatible_node(struct device_node *from, const char *type,
    const char *compat)
{
	struct device_node *np;
	int phandle;

	phandle = from == NULL ? OF_finddevice("/") : of_walk_next(from->phandle);
	for (; phandle > 0; phandle = of_walk_next(phandle)) {
		np = linux_of_node(phandle);
		if (np == NULL || !of_device_is_compatible(np, compat))
			continue;
		if (type != NULL) {
			const char *t = fdtbus_get_string(phandle,
			    "device_type");

			if (t == NULL || strcmp(t, type) != 0)
				continue;
		}
		return np;
	}
	return NULL;
}

const struct of_device_id *
of_match_node(const struct of_device_id *matches,
    const struct device_node *np)
{
	const struct of_device_id *m, *best = NULL;
	int score, best_score = 0;

	if (matches == NULL || np == NULL)
		return NULL;
	for (m = matches; m->name[0] || m->type[0] || m->compatible[0];
	    m++) {
		if (m->compatible[0] == '\0')
			continue;
		score = of_compat_score(np, m->compatible);
		if (score > best_score) {
			best = m;
			best_score = score;
		}
	}
	return best;
}

int
of_n_addr_cells(struct device_node *np)
{
	int parent = OF_parent(np->phandle);

	return fdtbus_get_addr_cells(parent > 0 ? parent : np->phandle);
}

int
of_n_size_cells(struct device_node *np)
{
	int parent = OF_parent(np->phandle);

	return fdtbus_get_size_cells(parent > 0 ? parent : np->phandle);
}

/*
 * The index'th address of np's reg, untranslated (the parent bus's
 * address), as cells in the blob; its size in *sizep.
 */
const __be32 *
of_get_address(struct device_node *np, int index, uint64_t *sizep,
    unsigned int *flagsp)
{
	const uint32_t *v;
	int len, na, ns, stride;

	if (np == NULL || index < 0)
		return NULL;
	if ((v = fdtbus_get_prop(np->phandle, "reg", &len)) == NULL)
		return NULL;
	na = of_n_addr_cells(np);
	ns = of_n_size_cells(np);
	stride = na + ns;
	if (stride <= 0 || (size_t)len < (index + 1) * stride * sizeof(*v))
		return NULL;
	v += index * stride;
	if (sizep != NULL) {
		uint64_t size = 0;

		for (int i = 0; i < ns; i++)
			size = (size << 32) | be32toh(v[na + i]);
		*sizep = size;
	}
	if (flagsp != NULL)
		*flagsp = IORESOURCE_MEM;
	return (const __be32 *)v;
}

/*
 * Platform devices for device-tree nodes, for the drivers of SoC
 * devices (Linux's of_platform_populate): a device per node, named
 * after it, with its node, its registers (translated to physical
 * addresses) and interrupts as resources, and DMA through dmat.
 */

struct of_pdev_entry {
	int				ope_phandle;
	struct platform_device		*ope_pdev;
	LIST_ENTRY(of_pdev_entry)	ope_list;
};

static LIST_HEAD(, of_pdev_entry) of_pdevs = LIST_HEAD_INITIALIZER(of_pdevs);

/* The entry for phandle, or NULL; of_lock held.  */
static struct of_pdev_entry *
of_pdev_lookup(int phandle)
{
	struct of_pdev_entry *e;

	KASSERT(mutex_owned(&of_lock));
	LIST_FOREACH(e, &of_pdevs, ope_list) {
		if (e->ope_phandle == phandle)
			return e;
	}
	return NULL;
}

/*
 * The platform device made for phandle, or NULL.  The list holds a
 * reference until linux_of_platform_device_destroy; this returns none
 * of its own.
 */
struct platform_device *
linux_of_find_device_by_phandle(int phandle)
{
	struct of_pdev_entry *e;
	struct platform_device *pdev = NULL;

	RUN_ONCE(&of_once, of_init);
	mutex_enter(&of_lock);
	if ((e = of_pdev_lookup(phandle)) != NULL)
		pdev = e->ope_pdev;
	mutex_exit(&of_lock);
	return pdev;
}

/* The platform device for np, referenced, as Linux's; NULL if none.  */
struct platform_device *
of_find_device_by_node(struct device_node *np)
{
	struct of_pdev_entry *e;
	struct platform_device *pdev = NULL;

	if (np == NULL)
		return NULL;
	RUN_ONCE(&of_once, of_init);
	mutex_enter(&of_lock);
	if ((e = of_pdev_lookup(np->phandle)) != NULL) {
		pdev = e->ope_pdev;
		get_device(&pdev->dev);
	}
	mutex_exit(&of_lock);
	return pdev;
}

/* Give back the interrupt numbers among n resources.  */
static void
of_free_irqs(const struct resource *res, unsigned n)
{
	unsigned i;

	for (i = 0; i < n; i++) {
		if (res[i].flags == IORESOURCE_IRQ)
			linux_irq_free(res[i].start, 1);
	}
}

static int
of_count_regs(int phandle)
{
	uint64_t addr, size;
	int n;

	for (n = 0; fdtbus_get_reg64_cpu(phandle, n, &addr, &size) == 0; n++)
		continue;
	return n;
}

static int
of_count_intrs(int phandle)
{
	char buf[64];
	int n;

	for (n = 0; fdtbus_intr_str(phandle, n, buf, sizeof(buf)); n++)
		continue;
	return n;
}

/*
 * The platform device for phandle, made and added (and so probed, if
 * its driver is registered) if it is new.  parent may be NULL.
 */
struct platform_device *
linux_of_platform_device_create(int phandle, struct device *parent,
    bus_dma_tag_t dmat)
{
	struct device_node *np;
	struct platform_device *pdev;
	struct of_pdev_entry *e, *other;
	struct resource *res;
	int nreg, nintr, i, irq, error;

	if ((pdev = linux_of_find_device_by_phandle(phandle)) != NULL)
		return pdev;
	if ((np = linux_of_node(phandle)) == NULL)
		return ERR_PTR(-ENOENT);

	nreg = of_count_regs(phandle);
	nintr = of_count_intrs(phandle);
	res = kcalloc(MAX(nreg + nintr, 1), sizeof(*res), GFP_KERNEL);
	if (res == NULL)
		return ERR_PTR(-ENOMEM);
	for (i = 0; i < nreg; i++) {
		uint64_t addr, size;

		(void)fdtbus_get_reg64_cpu(phandle, i, &addr, &size);
		res[i].start = addr;
		res[i].end = addr + size - 1;
		res[i].flags = IORESOURCE_MEM;
		res[i].name = fdtbus_get_string_index(phandle, "reg-names", i);
	}
	for (i = 0; i < nintr; i++) {
		if ((irq = linux_irq_alloc_fdt(phandle, i)) < 0) {
			error = irq;
			goto fail;
		}
		res[nreg + i].start = res[nreg + i].end = irq;
		res[nreg + i].flags = IORESOURCE_IRQ;
		res[nreg + i].name = fdtbus_get_string_index(phandle,
		    "interrupt-names", i);
	}

	if ((pdev = platform_device_alloc(np->full_name, PLATFORM_DEVID_NONE))
	    == NULL) {
		error = -ENOMEM;
		goto fail;
	}
	pdev->dev.parent = parent;
	/* The NetBSD device the parent stands for, if any (DRM's console). */
	pdev->dev.bsddev = parent != NULL ? parent->bsddev : NULL;
	pdev->dev.of_node = np;
	pdev->dev.fwnode = of_fwnode_handle(np);
	if ((error = platform_device_add_resources(pdev, res, nreg + nintr))
	    != 0) {
		platform_device_put(pdev);
		goto fail;
	}
	if ((error = linux_dma_init(&pdev->dev, dmat, dmat)) != 0) {
		platform_device_put(pdev);
		goto fail;
	}

	/*
	 * Listed (holding the device's first reference) before it is
	 * added, so that the probe it gets finds it; unless another
	 * thread made one for the node meanwhile, which wins.
	 */
	e = kmem_zalloc(sizeof(*e), KM_SLEEP);
	e->ope_phandle = phandle;
	e->ope_pdev = pdev;
	mutex_enter(&of_lock);
	if ((other = of_pdev_lookup(phandle)) != NULL) {
		struct platform_device *opdev = other->ope_pdev;

		mutex_exit(&of_lock);
		kmem_free(e, sizeof(*e));
		platform_device_put(pdev);
		of_free_irqs(res, nreg + nintr);
		kfree(res);
		return opdev;
	}
	LIST_INSERT_HEAD(&of_pdevs, e, ope_list);
	mutex_exit(&of_lock);

	if ((error = platform_device_add(pdev)) != 0) {
		mutex_enter(&of_lock);
		LIST_REMOVE(e, ope_list);
		mutex_exit(&of_lock);
		kmem_free(e, sizeof(*e));
		platform_device_put(pdev);
		goto fail;
	}
	kfree(res);
	return pdev;

fail:	if (res != NULL) {
		of_free_irqs(res, nreg + nintr);
		kfree(res);
	}
	return ERR_PTR(error);
}

/*
 * Undo linux_of_platform_device_create: unbind and unregister the
 * device, drop the list's reference and give back its interrupts.
 */
void
linux_of_platform_device_destroy(struct platform_device *pdev)
{
	struct of_pdev_entry *e;
	struct resource *res;
	unsigned n;

	mutex_enter(&of_lock);
	LIST_FOREACH(e, &of_pdevs, ope_list) {
		if (e->ope_pdev == pdev)
			break;
	}
	if (e != NULL)
		LIST_REMOVE(e, ope_list);
	mutex_exit(&of_lock);
	if (e == NULL)
		return;
	kmem_free(e, sizeof(*e));

	/* The resources go with the device's last reference.  */
	n = pdev->num_resources;
	res = kmemdup(pdev->resource, n * sizeof(*res), GFP_KERNEL);
	platform_device_unregister(pdev);	/* unbinds: no handlers left */
	if (res != NULL) {
		of_free_irqs(res, n);
		kfree(res);
	}
}

/*
 * Platform devices for every available node in the tree that a match
 * table in tables[0..n-1] names: the parts of a device that its
 * drivers put together (components).
 */
int
linux_of_platform_create_matching(const struct of_device_id * const *tables,
    unsigned n, struct device *parent, bus_dma_tag_t dmat)
{
	struct device_node *np;
	struct platform_device *pdev;
	unsigned i;
	int phandle;

	for (phandle = OF_finddevice("/"); phandle > 0;
	     phandle = of_walk_next(phandle)) {
		if ((np = linux_of_node(phandle)) == NULL ||
		    !of_device_is_available(np))
			continue;
		for (i = 0; i < n; i++) {
			if (of_match_node(tables[i], np) != NULL)
				break;
		}
		if (i == n)
			continue;
		pdev = linux_of_platform_device_create(phandle, parent, dmat);
		if (IS_ERR(pdev))
			return PTR_ERR(pdev);
	}
	return 0;
}
