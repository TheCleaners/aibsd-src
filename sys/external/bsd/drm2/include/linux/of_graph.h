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

#ifndef	_LINUX_OF_GRAPH_H_
#define	_LINUX_OF_GRAPH_H_

/*
 * Device-tree graphs (Documentation/devicetree/bindings/graph.txt): a
 * device's "port@N" children, perhaps in a "ports" node, each with
 * "endpoint@M" children whose "remote-endpoint" names the endpoint of
 * the device at the other end of a link.  Display drivers find their
 * encoders, bridges and panels this way (linux_of.c).
 */

#include <linux/errno.h>
#include <linux/of.h>

#ifdef CONFIG_OF

#define	of_graph_is_present		linux_of_graph_is_present
#define	of_graph_parse_endpoint		linux_of_graph_parse_endpoint
#define	of_graph_get_next_endpoint	linux_of_graph_get_next_endpoint
#define	of_graph_get_endpoint_by_regs	linux_of_graph_get_endpoint_by_regs
#define	of_graph_get_remote_endpoint	linux_of_graph_get_remote_endpoint
#define	of_graph_get_port_parent	linux_of_graph_get_port_parent
#define	of_graph_get_remote_port	linux_of_graph_get_remote_port
#define	of_graph_get_remote_port_parent	linux_of_graph_get_remote_port_parent
#define	of_graph_get_remote_node	linux_of_graph_get_remote_node

bool	of_graph_is_present(const struct device_node *);
int	of_graph_parse_endpoint(const struct device_node *,
	    struct of_endpoint *);
struct device_node *of_graph_get_next_endpoint(const struct device_node *,
	    struct device_node *);
struct device_node *of_graph_get_endpoint_by_regs(const struct device_node *,
	    int, int);
struct device_node *of_graph_get_remote_endpoint(const struct device_node *);
struct device_node *of_graph_get_port_parent(struct device_node *);
struct device_node *of_graph_get_remote_port(const struct device_node *);
struct device_node *of_graph_get_remote_port_parent(
	    const struct device_node *);
struct device_node *of_graph_get_remote_node(const struct device_node *,
	    uint32_t, uint32_t);

#else	/* !CONFIG_OF */

/* Without a device tree there are no graphs.  */

static inline bool
of_graph_is_present(const struct device_node *node)
{
	(void)node;
	return false;
}

static inline int
of_graph_parse_endpoint(const struct device_node *node,
    struct of_endpoint *endpoint)
{
	(void)node;
	(void)endpoint;
	return -ENOSYS;
}

static inline struct device_node *
of_graph_get_next_endpoint(const struct device_node *parent,
    struct device_node *prev)
{
	(void)parent;
	(void)prev;
	return NULL;
}

static inline struct device_node *
of_graph_get_endpoint_by_regs(const struct device_node *parent, int port,
    int endpoint)
{
	(void)parent;
	(void)port;
	(void)endpoint;
	return NULL;
}

static inline struct device_node *
of_graph_get_remote_endpoint(const struct device_node *node)
{
	(void)node;
	return NULL;
}

static inline struct device_node *
of_graph_get_port_parent(struct device_node *node)
{
	(void)node;
	return NULL;
}

static inline struct device_node *
of_graph_get_remote_port(const struct device_node *node)
{
	(void)node;
	return NULL;
}

static inline struct device_node *
of_graph_get_remote_port_parent(const struct device_node *node)
{
	(void)node;
	return NULL;
}

static inline struct device_node *
of_graph_get_remote_node(const struct device_node *node, uint32_t port,
    uint32_t endpoint)
{
	(void)node;
	(void)port;
	(void)endpoint;
	return NULL;
}

#endif	/* CONFIG_OF */

#define	for_each_endpoint_of_node(parent, child)			      \
	for ((child) = of_graph_get_next_endpoint((parent), NULL);	      \
	     (child) != NULL;						      \
	     (child) = of_graph_get_next_endpoint((parent), (child)))

#endif	/* _LINUX_OF_GRAPH_H_ */
