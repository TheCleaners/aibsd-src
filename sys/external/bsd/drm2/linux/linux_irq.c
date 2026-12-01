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
 * Linux interrupt numbers on NetBSD interrupt handles.  See
 * <linux/interrupt.h>.
 *
 * A number is an index into linux_irqs, handed out in runs by
 * linux_irq_alloc (pci_alloc_irq_vectors: one per vector).  Number 0 is
 * never used, so that 0 is not a valid interrupt, as drivers assume.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/errno.h>
#include <sys/mutex.h>
#include <sys/xcall.h>

#include <dev/pci/pcivar.h>

#include <linux/interrupt.h>

#define	LINUX_NIRQ	512

struct linux_irq {
	bool			li_used;
	pci_chipset_tag_t	li_pc;
	pci_intr_handle_t	li_ih;
	void			*li_cookie;	/* established, or NULL */
	irq_handler_t		li_handler;
	void			*li_dev_id;
	const char		*li_name;
	volatile bool		li_disabled;
};

static kmutex_t linux_irq_lock;
static struct linux_irq linux_irqs[LINUX_NIRQ];

void
linux_irq_init(void)
{

	mutex_init(&linux_irq_lock, MUTEX_DEFAULT, IPL_NONE);
}

void
linux_irq_fini(void)
{

	mutex_destroy(&linux_irq_lock);
}

/*
 * Numbers for the n handles ihs of chipset pc: the first of n
 * consecutive numbers, or a negative errno.
 */
int
linux_irq_alloc(pci_chipset_tag_t pc, const pci_intr_handle_t *ihs, int n)
{
	int base, i;

	mutex_enter(&linux_irq_lock);
	for (base = 1; base + n <= LINUX_NIRQ; base++) {
		for (i = 0; i < n; i++) {
			if (linux_irqs[base + i].li_used)
				break;
		}
		if (i == n)
			break;
	}
	if (base + n > LINUX_NIRQ) {
		mutex_exit(&linux_irq_lock);
		return -ENOSPC;
	}
	for (i = 0; i < n; i++) {
		struct linux_irq *li = &linux_irqs[base + i];

		memset(li, 0, sizeof(*li));
		li->li_used = true;
		li->li_pc = pc;
		li->li_ih = ihs[i];
	}
	mutex_exit(&linux_irq_lock);
	return base;
}

/* Give back numbers base..base+n-1, whose handlers must be freed.  */
void
linux_irq_free(int base, int n)
{
	int i;

	mutex_enter(&linux_irq_lock);
	for (i = 0; i < n; i++) {
		struct linux_irq *li = &linux_irqs[base + i];

		KASSERTMSG(li->li_cookie == NULL, "irq %d still requested",
		    base + i);
		li->li_used = false;
	}
	mutex_exit(&linux_irq_lock);
}

static struct linux_irq *
linux_irq_lookup(unsigned int irq)
{

	if (irq == 0 || irq >= LINUX_NIRQ || !linux_irqs[irq].li_used)
		return NULL;
	return &linux_irqs[irq];
}

static int
linux_irq_intr(void *arg)
{
	struct linux_irq *li = arg;

	if (li->li_disabled)
		return 0;
	return (*li->li_handler)((int)(li - linux_irqs), li->li_dev_id) !=
	    IRQ_NONE;
}

int
request_irq(unsigned int irq, irq_handler_t handler, unsigned long flags,
    const char *name, void *dev_id)
{
	struct linux_irq *li;
	pci_intr_handle_t ih;
	void *cookie;

	mutex_enter(&linux_irq_lock);
	if ((li = linux_irq_lookup(irq)) == NULL) {
		mutex_exit(&linux_irq_lock);
		return -EINVAL;
	}
	if (li->li_cookie != NULL) {
		mutex_exit(&linux_irq_lock);
		return -EBUSY;
	}
	li->li_handler = handler;
	li->li_dev_id = dev_id;
	li->li_name = name;
	li->li_disabled = false;
	ih = li->li_ih;
	mutex_exit(&linux_irq_lock);

	pci_intr_setattr(li->li_pc, &ih, PCI_INTR_MPSAFE, true);
	cookie = pci_intr_establish_xname(li->li_pc, ih, IPL_VM,
	    linux_irq_intr, li, name);
	if (cookie == NULL)
		return -EINVAL;

	mutex_enter(&linux_irq_lock);
	li->li_cookie = cookie;
	mutex_exit(&linux_irq_lock);
	return 0;
}

/* Detach the handler; returns the name request_irq was given.  */
const void *
free_irq(unsigned int irq, void *dev_id)
{
	struct linux_irq *li;
	void *cookie;
	const char *name;

	mutex_enter(&linux_irq_lock);
	if ((li = linux_irq_lookup(irq)) == NULL || li->li_cookie == NULL ||
	    li->li_dev_id != dev_id) {
		mutex_exit(&linux_irq_lock);
		return NULL;
	}
	cookie = li->li_cookie;
	name = li->li_name;
	mutex_exit(&linux_irq_lock);

	/* Waits for a running handler to return.  */
	pci_intr_disestablish(li->li_pc, cookie);

	mutex_enter(&linux_irq_lock);
	li->li_cookie = NULL;
	li->li_handler = NULL;
	li->li_dev_id = NULL;
	mutex_exit(&linux_irq_lock);
	return name;
}

/*
 * Wait for handlers running on other CPUs to return: a cross call at
 * IPL_VM cannot run on a CPU while an IPL_VM handler runs there.
 */
void
synchronize_irq(unsigned int irq __unused)
{

	xc_barrier(XC_HIGHPRI_IPL(IPL_VM));
}

void
disable_irq_nosync(unsigned int irq)
{
	struct linux_irq *li = linux_irq_lookup(irq);

	if (li != NULL)
		li->li_disabled = true;
}

/* The handler will not be called again, nor is it running.  */
void
disable_irq(unsigned int irq)
{

	disable_irq_nosync(irq);
	synchronize_irq(irq);
}

void
enable_irq(unsigned int irq)
{
	struct linux_irq *li = linux_irq_lookup(irq);

	if (li != NULL)
		li->li_disabled = false;
}
