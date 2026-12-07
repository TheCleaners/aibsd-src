/*	$NetBSD: interrupt.h,v 1.10 2021/12/19 12:44:43 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _LINUX_INTERRUPT_H_
#define _LINUX_INTERRUPT_H_

#include <sys/param.h>
#include <sys/types.h>

#include <sys/cpu.h>

#include <dev/pci/pcivar.h>

#include <linux/device_netbsd.h>	/* struct device */
#include <linux/irqreturn.h>
#include <linux/hardirq.h>
#include <linux/kernel.h>
#include <linux/tasklet.h>
#include <linux/workqueue.h>

#define	in_interrupt()	(cpu_intr_p() || cpu_softintr_p())

/*
 * Interrupts.  Linux names an interrupt by a number; a driver gets one
 * per vector from pci_alloc_irq_vectors and pci_irq_vector, and attaches
 * its handler with request_irq.  Here a number names a NetBSD interrupt
 * handle (linux_irq.c); request_irq establishes it, MP-safe, at IPL_VM,
 * and the handler runs as in Linux, handler(irq, dev_id).
 */
typedef irqreturn_t (*irq_handler_t)(int, void *);

/* An interrupt number that is no interrupt: request_irq refuses it. */
#define	IRQ_NOTCONNECTED	(1U << 31)

#define	IRQF_SHARED	0x00000080	/* line may be shared: always here */
#define	IRQF_ONESHOT	0x00002000	/* masked until the thread has run */
#define	IRQF_NO_SUSPEND	0x00004000
#define	IRQF_NO_AUTOEN	0x00080000	/* disabled until enable_irq */

#define	request_irq		linux_request_irq
#define	request_threaded_irq	linux_request_threaded_irq
#define	devm_request_irq	linux_devm_request_irq
#define	devm_request_threaded_irq linux_devm_request_threaded_irq
#define	free_irq		linux_free_irq
#define	disable_irq		linux_disable_irq
#define	disable_irq_nosync	linux_disable_irq_nosync
#define	enable_irq		linux_enable_irq
#define	synchronize_irq		linux_synchronize_irq

int	request_irq(unsigned int, irq_handler_t, unsigned long, const char *,
	    void *);
int	request_threaded_irq(unsigned int, irq_handler_t, irq_handler_t,
	    unsigned long, const char *, void *);
int	devm_request_irq(struct device *, unsigned int, irq_handler_t,
	    unsigned long, const char *, void *);
int	devm_request_threaded_irq(struct device *, unsigned int,
	    irq_handler_t, irq_handler_t, unsigned long, const char *, void *);
const void *
	free_irq(unsigned int, void *);
void	disable_irq(unsigned int);
void	disable_irq_nosync(unsigned int);
void	enable_irq(unsigned int);
void	synchronize_irq(unsigned int);

/* For the PCI glue: numbers for n allocated handles, and their release.  */
int	linux_irq_alloc(pci_chipset_tag_t, const pci_intr_handle_t *, int);
void	linux_irq_free(int, int);
int	linux_irq_alloc_fdt(int, u_int);	/* CONFIG_OF */
void	linux_irq_init(void);
void	linux_irq_fini(void);

#endif  /* _LINUX_INTERRUPT_H_ */
