/*	$NetBSD: irqflags.h,v 1.2 2021/12/19 01:45:44 riastradh Exp $	*/

/*-
 * Copyright (c) 2014 The NetBSD Foundation, Inc.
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

#ifndef	_LINUX_IRQFLAGS_H_
#define	_LINUX_IRQFLAGS_H_

#include <sys/intr.h>

#define	local_irq_save(flags)		((flags) = splvm())
#define	local_irq_restore(flags)	(splx((flags)))

/*
 * Interrupts off without a place to keep the old level: kept per CPU
 * (linux_task.c).  The section cannot sleep or migrate, and nests as
 * on Linux: one enable ends it.
 */
#define	local_irq_disable		linux_local_irq_disable
#define	local_irq_enable		linux_local_irq_enable
void	local_irq_disable(void);
void	local_irq_enable(void);

/*
 * In an interrupt handler, holding a spin lock (all are at IPL_VM) or
 * after local_irq_disable.  local_irq_save alone is not noticed: the
 * level is the caller's variable, and NetBSD has no way to ask for the
 * CPU's.
 */
#define	irqs_disabled			linux_irqs_disabled
bool	irqs_disabled(void);

#endif	/* _LINUX_IRQFLAGS_H_ */
