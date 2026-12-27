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

#ifndef	_LINUX_OF_H_
#define	_LINUX_OF_H_

#include <linux/kconfig_netbsd.h>	/* CONFIG_OF, also where not -included */
#include <linux/device_netbsd.h>
#include <sys/errno.h>
#include <sys/null.h>
#include <sys/stdbool.h>
#include <sys/types.h>

#include <linux/mod_devicetable.h>
#include <linux/property.h>

#include <linux/cleanup.h>

/*
 * Linux's device-tree API.  With CONFIG_OF (ports whose kernels have
 * FDT, kconfig_netbsd.h) it reads NetBSD's flattened device tree:
 * linux_of.c.  Elsewhere lookups find nothing.
 */

struct device;

/*
 * A node.  One per FDT node, made on first use and kept, so that
 * pointers compare equal as on Linux; reference counts are kept for
 * the callers' sake only.
 */
struct device_node {
	const char		*name;		/* without the unit address */
	const char		*full_name;	/* name@unit */
	struct fwnode_handle	fwnode;

	struct device_node	*parent;	/* NULL for the root */

	/* NetBSD */
	int			phandle;	/* OF handle of the node */
	struct property		*properties;	/* of_find_property's */
};

/* A property, for of_find_property; value points into the FDT blob.  */
struct property {
	char			*name;
	int			length;
	void			*value;
	struct property		*next;
};

/* A graph endpoint (port and endpoint number).  */
struct of_endpoint {
	unsigned int			port;
	unsigned int			id;
	const struct device_node	*local_node;
};

struct of_phandle_args {
	struct device_node	*np;
	int			args_count;
	uint32_t		args[16];
};

#define	of_match_ptr(p)		(p)

#ifdef CONFIG_OF

#define	of_node_get			linux_of_node_get
#define	of_node_put			linux_of_node_put
#define	of_find_node_by_phandle		linux_of_find_node_by_phandle
#define	of_device_is_available		linux_of_device_is_available
#define	of_device_is_compatible		linux_of_device_is_compatible
#define	of_find_property		linux_of_find_property
#define	of_get_property			linux_of_get_property
#define	of_property_read_u32_index	linux_of_property_read_u32_index
#define	of_property_read_u32_array	linux_of_property_read_u32_array
#define	of_property_read_u64		linux_of_property_read_u64
#define	of_property_read_string		linux_of_property_read_string
#define	of_property_read_string_index	linux_of_property_read_string_index
#define	of_property_match_string	linux_of_property_match_string
#define	of_property_count_elems_of_size	linux_of_property_count_elems_of_size
#define	of_parse_phandle		linux_of_parse_phandle
#define	of_parse_phandle_with_args	linux_of_parse_phandle_with_args
#define	of_find_compatible_node		linux_of_find_compatible_node
#define	of_get_parent			linux_of_get_parent
#define	of_get_next_child		linux_of_get_next_child
#define	of_get_child_by_name		linux_of_get_child_by_name
#define	of_match_node			linux_of_match_node
#define	of_get_address			linux_of_get_address
#define	of_n_addr_cells			linux_of_n_addr_cells
#define	of_n_size_cells			linux_of_n_size_cells

struct device_node *of_node_get(struct device_node *);
void	of_node_put(struct device_node *);
struct device_node *of_find_node_by_phandle(int);
bool	of_device_is_available(const struct device_node *);
int	of_device_is_compatible(const struct device_node *, const char *);
struct property *of_find_property(const struct device_node *, const char *,
	    int *);
const void *of_get_property(const struct device_node *, const char *,
	    int *);
int	of_property_read_u32_index(const struct device_node *, const char *,
	    uint32_t, uint32_t *);
int	of_property_read_u32_array(const struct device_node *, const char *,
	    uint32_t *, size_t);
int	of_property_read_u64(const struct device_node *, const char *,
	    uint64_t *);
int	of_property_read_string(const struct device_node *, const char *,
	    const char **);
int	of_property_read_string_index(const struct device_node *,
	    const char *, int, const char **);
int	of_property_match_string(const struct device_node *, const char *,
	    const char *);
int	of_property_count_elems_of_size(const struct device_node *,
	    const char *, int);
struct device_node *of_parse_phandle(const struct device_node *,
	    const char *, int);
int	of_parse_phandle_with_args(const struct device_node *, const char *,
	    const char *, int, struct of_phandle_args *);
struct device_node *of_find_compatible_node(struct device_node *,
	    const char *, const char *);
struct device_node *of_get_parent(const struct device_node *);
struct device_node *of_get_next_child(const struct device_node *,
	    struct device_node *);
/* Whether np's name, without its unit address, is name.  */
static inline bool
of_node_name_eq(const struct device_node *np, const char *name)
{
	return np != NULL && strcmp(np->name, name) == 0;
}

struct device_node *of_get_child_by_name(const struct device_node *,
	    const char *);
const struct of_device_id *of_match_node(const struct of_device_id *,
	    const struct device_node *);
const __be32 *of_get_address(struct device_node *, int, uint64_t *,
	    unsigned int *);
int	of_n_addr_cells(struct device_node *);
int	of_n_size_cells(struct device_node *);

/* The node of an OF handle (NetBSD's), for the attachment glue.  */
struct device_node *linux_of_node(int);

struct platform_device;
#define	of_find_device_by_node		linux_of_find_device_by_node
struct platform_device *of_find_device_by_node(struct device_node *);

static inline bool
of_property_present(const struct device_node *np, const char *name)
{
	return of_find_property(np, name, NULL) != NULL;
}

static inline bool
of_property_read_bool(const struct device_node *np, const char *name)
{
	return of_property_present(np, name);
}

static inline int
of_property_read_u32(const struct device_node *np, const char *name,
    uint32_t *valuep)
{
	return of_property_read_u32_array(np, name, valuep, 1);
}

static inline int
of_property_count_u32_elems(const struct device_node *np, const char *name)
{
	return of_property_count_elems_of_size(np, name, sizeof(uint32_t));
}

static inline struct fwnode_handle *
of_fwnode_handle(struct device_node *np)
{
	return np != NULL ? &np->fwnode : NULL;
}

/* Firmware nodes are all device-tree nodes here (<linux/property.h>).  */
static inline struct device_node *
to_of_node(const struct fwnode_handle *fwnode)
{
	return fwnode != NULL ? container_of(
	    (struct fwnode_handle *)__UNCONST(fwnode), struct device_node,
	    fwnode) : NULL;
}

/*
 * The name a device of the node goes by among drivers: its first
 * compatible string without the vendor part ("vendor,name" -> "name").
 */
static inline int
of_alias_from_compatible(const struct device_node *node, char *alias,
    int len)
{
	const char *compatible, *p;

	if (of_property_read_string(node, "compatible", &compatible) != 0)
		return -ENODEV;
	p = strchr(compatible, ',');
	strlcpy(alias, p != NULL ? p + 1 : compatible, len);
	return 0;
}

#define	for_each_child_of_node(parent, child)				      \
	for ((child) = of_get_next_child((parent), NULL); (child) != NULL;   \
	     (child) = of_get_next_child((parent), (child)))
#define	for_each_available_child_of_node(parent, child)			      \
	for_each_child_of_node(parent, child)				      \
		if (!of_device_is_available(child)) continue; else
#define	for_each_compatible_node(dn, type, compatible)			      \
	for ((dn) = of_find_compatible_node(NULL, (type), (compatible));     \
	     (dn) != NULL;						      \
	     (dn) = of_find_compatible_node((dn), (type), (compatible)))

#else	/* !CONFIG_OF */

/* No device-tree nodes: no firmware node is one.  */
static inline struct fwnode_handle *
of_fwnode_handle(struct device_node *np)
{
	(void)np;
	return NULL;
}

static inline struct device_node *
to_of_node(const struct fwnode_handle *fwnode)
{
	(void)fwnode;
	return NULL;
}

static inline struct device_node *
of_node_get(struct device_node *np)
{
	return np;
}

static inline void
of_node_put(struct device_node *np)
{
	(void)np;
}

static inline bool
of_device_is_available(const struct device_node *np)
{
	(void)np;
	return false;
}

static inline bool
of_property_present(const struct device_node *np, const char *name)
{
	(void)np;
	(void)name;
	return false;
}

static inline bool
of_property_read_bool(const struct device_node *np, const char *name)
{
	(void)np;
	(void)name;
	return false;
}

static inline int
of_property_read_u32(const struct device_node *np, const char *name,
    uint32_t *valuep)
{
	(void)np;
	(void)name;
	(void)valuep;
	return -ENOSYS;
}

static inline int
of_property_read_string(const struct device_node *np, const char *name,
    const char **valuep)
{
	(void)np;
	(void)name;
	(void)valuep;
	return -ENOSYS;
}

#define	for_each_child_of_node(parent, child)				      \
	for ((void)(parent), (child) = NULL; (child) != NULL; (child) = NULL)
#define	for_each_available_child_of_node(parent, child)			      \
	for_each_child_of_node(parent, child)

#endif	/* CONFIG_OF */

DEFINE_FREE(device_node, struct device_node *, if (_T) of_node_put(_T))

/* Linux declares of_device_get_match_data here.  */
#include <linux/of_device.h>

#endif	/* _LINUX_OF_H_ */
