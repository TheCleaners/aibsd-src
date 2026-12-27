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

#ifndef	_LINUX_IRQ_H_
#define	_LINUX_IRQ_H_

#include <linux/interrupt.h>

/*
 * Interrupt chips and flow handlers describe how Linux's generic
 * interrupt code masks and acknowledges an interrupt.  Here an IRQ
 * domain's interrupts are delivered by calling the handler request_irq
 * attached (<linux/irqdomain.h>), so chips are recorded and not used.
 */
typedef unsigned long irq_hw_number_t;

struct irq_data {
	unsigned int	irq;
	irq_hw_number_t	hwirq;
	void		*chip_data;
};

struct irq_chip {
	const char	*name;
	void	(*irq_mask)(struct irq_data *);
	void	(*irq_unmask)(struct irq_data *);
	void	(*irq_ack)(struct irq_data *);
	void	(*irq_enable)(struct irq_data *);
	void	(*irq_disable)(struct irq_data *);
};

struct irq_desc;
typedef void (*irq_flow_handler_t)(struct irq_desc *);

#define	handle_simple_irq	linux_handle_simple_irq
void	handle_simple_irq(struct irq_desc *);

static inline void
irq_set_chip_and_handler(unsigned int irq, const struct irq_chip *chip,
    irq_flow_handler_t handler)
{
	(void)irq; (void)chip; (void)handler;
}

static inline void
irq_set_chip_and_handler_name(unsigned int irq, const struct irq_chip *chip,
    irq_flow_handler_t handler, const char *name)
{
	(void)name;
	irq_set_chip_and_handler(irq, chip, handler);
}

/* The chip's data: recorded with the chip, so not kept either.  */
static inline int
irq_set_chip_data(unsigned int irq, void *data)
{
	(void)irq; (void)data;
	return 0;
}

/*
 * Interrupt numbers of a driver's own, not tied to a domain: the driver
 * hands one to a sub-device (i915 to its GSC HECI and LPE audio
 * devices), which attaches a handler with request_irq, and calls
 * generic_handle_irq(_safe) from its own interrupt handler when the
 * source fires.
 */
#define	irq_alloc_desc			linux_irq_alloc_desc
#define	irq_free_desc			linux_irq_free_desc
#define	generic_handle_irq		linux_generic_handle_irq
#define	generic_handle_irq_safe		linux_generic_handle_irq

int	irq_alloc_desc(int);
void	irq_free_desc(unsigned int);
int	generic_handle_irq(unsigned int);

#endif	/* _LINUX_IRQ_H_ */
