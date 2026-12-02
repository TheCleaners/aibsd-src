/*	$NetBSD: vga_switcheroo.h,v 1.4 2021/12/19 12:00:24 riastradh Exp $	*/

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

#ifndef _LINUX_VGA_SWITCHEROO_H_
#define _LINUX_VGA_SWITCHEROO_H_

#include <linux/device_netbsd.h>

#include <sys/types.h>
#include <sys/cdefs.h>

#include <linux/errno.h>
#include <linux/fb.h>

/*
 * Switching between integrated and discrete GPUs (hybrid laptops):
 * not supported; there is never a switcheroo handler.
 */

struct device;
struct pci_dev;

#define	VGA_SWITCHEROO_CAN_SWITCH_DDC	__BIT(0)

/*
 * Hybrid graphics: switching the display between a laptop's GPUs and
 * powering the idle one off.  Not provided (plan, core change 6):
 * clients register and are never switched.
 */
enum vga_switcheroo_state {
	VGA_SWITCHEROO_OFF,
	VGA_SWITCHEROO_ON,
	VGA_SWITCHEROO_NOT_FOUND,
};

struct vga_switcheroo_client_ops {
	void	(*set_gpu_state)(struct pci_dev *, enum vga_switcheroo_state);
	void	(*reprobe)(struct pci_dev *);
	bool	(*can_switch)(struct pci_dev *);
	void	(*gpu_bound)(struct pci_dev *, int);
};

struct dev_pm_domain;

static inline int
vga_switcheroo_register_client(struct pci_dev *pdev,
    const struct vga_switcheroo_client_ops *ops, bool driver_power_control)
{
	(void)pdev; (void)ops; (void)driver_power_control;
	return 0;
}

static inline void
vga_switcheroo_unregister_client(struct pci_dev *pdev)
{
	(void)pdev;
}

static inline int
vga_switcheroo_init_domain_pm_ops(struct device *dev,
    struct dev_pm_domain *domain)
{
	(void)dev; (void)domain;
	return -EINVAL;
}

static inline int
vga_switcheroo_handler_flags(void)
{
	return 0;
}

static inline void
vga_switcheroo_fini_domain_pm_ops(struct device *dev)
{
}

static inline int
vga_switcheroo_lock_ddc(struct pci_dev *pdev)
{
	return -ENODEV;
}

static inline int
vga_switcheroo_unlock_ddc(struct pci_dev *pdev)
{
	return -ENODEV;
}

static inline int
vga_switcheroo_process_delayed_switch(void)
{
	return -ENODEV;
}

/* No switcheroo handler: a client never waits for one to appear.  */
static inline bool
vga_switcheroo_client_probe_defer(struct pci_dev *pdev)
{
	(void)pdev;
	return false;
}

#endif  /* _LINUX_VGA_SWITCHEROO_H_ */
