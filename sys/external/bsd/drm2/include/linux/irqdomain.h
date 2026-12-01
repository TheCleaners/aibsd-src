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

#ifndef	_LINUX_IRQDOMAIN_H_
#define	_LINUX_IRQDOMAIN_H_

#include <linux/irq.h>
#include <linux/mutex.h>
#include <linux/wait.h>

/*
 * IRQ domains: a driver that raises interrupts for other drivers (the
 * GPU for its audio or camera sub-devices) gives each hardware source
 * (hwirq) an interrupt number, which the other driver passes to
 * request_irq; when the source fires, the first driver calls
 * generic_handle_domain_irq.  Here those numbers are software entries of
 * the same registry as PCI interrupts (linux_irq.c).
 */
struct fwnode_handle;
struct irq_domain;

struct irq_domain_ops {
	int	(*map)(struct irq_domain *, unsigned int, irq_hw_number_t);
	void	(*unmap)(struct irq_domain *, unsigned int);
};

struct irq_domain {
	const struct irq_domain_ops	*ops;
	void				*host_data;
	unsigned int			size;
	unsigned int			*map;		/* hwirq -> irq, or 0 */
};

#define	irq_domain_create_linear	linux_irq_domain_create_linear
#define	irq_domain_remove		linux_irq_domain_remove
#define	irq_create_mapping		linux_irq_create_mapping
#define	irq_find_mapping		linux_irq_find_mapping
#define	irq_dispose_mapping		linux_irq_dispose_mapping
#define	generic_handle_domain_irq	linux_generic_handle_domain_irq

struct irq_domain *
	irq_domain_create_linear(struct fwnode_handle *, unsigned int,
	    const struct irq_domain_ops *, void *);
void	irq_domain_remove(struct irq_domain *);
unsigned int
	irq_create_mapping(struct irq_domain *, irq_hw_number_t);
unsigned int
	irq_find_mapping(struct irq_domain *, irq_hw_number_t);
void	irq_dispose_mapping(unsigned int);
int	generic_handle_domain_irq(struct irq_domain *, irq_hw_number_t);

#endif	/* _LINUX_IRQDOMAIN_H_ */
