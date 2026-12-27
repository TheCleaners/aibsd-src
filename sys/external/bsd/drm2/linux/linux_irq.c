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
#include <sys/atomic.h>
#include <sys/mutex.h>
#include <sys/reboot.h>
#include <sys/workqueue.h>
#include <sys/xcall.h>

#include <dev/pci/pcivar.h>

#include <linux/kconfig_netbsd.h>
#ifdef CONFIG_OF
#include <dev/fdt/fdtvar.h>
#endif

#include <linux/interrupt.h>
#include <linux/irqdomain.h>
#include <linux/device.h>
#include <linux/slab.h>

#define	LINUX_NIRQ	512

struct linux_irq {
	bool			li_used;
	pci_chipset_tag_t	li_pc;
	pci_intr_handle_t	li_ih;
	void			*li_cookie;	/* established, or NULL */
	irq_handler_t		li_handler;
	void			*li_dev_id;
	const char		*li_name;
	/*
	 * Handler off: disable_irq nests (li_depth); the oneshot mask of
	 * a soft interrupt is apart from it, so the thread's unmask does
	 * not undo a disable_irq.  A device-tree line is also masked at
	 * its controller while disabled, if the controller can: a level
	 * the device still asserts would otherwise fire on and on.
	 */
	volatile bool		li_disabled;	/* li_depth > 0 */
	volatile unsigned	li_depth;
	volatile bool		li_soft_masked;	/* soft oneshot mask */
	bool			li_line_maskable; /* device-tree, maskable */
	bool			li_soft;	/* IRQ domain: no handle */
	int			li_fdt_phandle;	/* device-tree interrupt, or 0 */
	u_int			li_fdt_index;	/* its index in "interrupts" */

	/*
	 * Threaded handler (request_threaded_irq): run in a thread of
	 * its own when the handler returns IRQ_WAKE_THREAD.  With
	 * IRQF_ONESHOT the line stays masked until it has run.
	 */
	irq_handler_t		li_thread_fn;
	struct workqueue	*li_wq;
	struct work		li_work;
	volatile unsigned	li_thread_pending;
	bool			li_oneshot;
	bool			li_masked;	/* by the oneshot wake */
};

static kmutex_t linux_irq_lock;
/* disable_irq's depth and the line mask change together (any CPU).  */
static kmutex_t linux_irq_disable_lock;
static struct linux_irq linux_irqs[LINUX_NIRQ];

void
linux_irq_init(void)
{

	mutex_init(&linux_irq_lock, MUTEX_DEFAULT, IPL_NONE);
	mutex_init(&linux_irq_disable_lock, MUTEX_DEFAULT, IPL_VM);
}

void
linux_irq_fini(void)
{

	mutex_destroy(&linux_irq_disable_lock);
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
		li->li_soft = ihs == NULL;
		if (ihs != NULL)
			li->li_ih = ihs[i];
	}
	mutex_exit(&linux_irq_lock);
	return base;
}

#ifdef CONFIG_OF
/*
 * A number for the index'th interrupt of device-tree node phandle;
 * negative error if none is free.  Established by request_irq.
 */
int
linux_irq_alloc_fdt(int phandle, u_int index)
{
	int irq = linux_irq_alloc(NULL, NULL, 1);

	if (irq < 0)
		return irq;
	mutex_enter(&linux_irq_lock);
	linux_irqs[irq].li_soft = false;
	linux_irqs[irq].li_fdt_phandle = phandle;
	linux_irqs[irq].li_fdt_index = index;
	mutex_exit(&linux_irq_lock);
	return irq;
}
#endif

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

static bool linux_irq_mask(struct linux_irq *);
static void linux_irq_unmask(struct linux_irq *);
static void linux_irq_line_mask(struct linux_irq *, bool);

/* Hand the interrupt to its thread, masking it first if oneshot.  */
static void
linux_irq_wake_thread(struct linux_irq *li)
{

	if (atomic_swap_uint(&li->li_thread_pending, 1) != 0)
		return;		/* already queued (and masked) */
	li->li_masked = li->li_oneshot && linux_irq_mask(li);
	workqueue_enqueue(li->li_wq, &li->li_work, NULL);
}

static int
linux_irq_intr(void *arg)
{
	struct linux_irq *li = arg;
	irqreturn_t ret;

	if (li->li_disabled || li->li_soft_masked)
		return 0;
	ret = (*li->li_handler)((int)(li - linux_irqs), li->li_dev_id);
	if (ret == IRQ_WAKE_THREAD && li->li_wq != NULL)
		linux_irq_wake_thread(li);
	return ret != IRQ_NONE;
}

static void
linux_irq_thread(struct work *wk __unused, void *arg)
{
	struct linux_irq *li = arg;
	const bool masked = li->li_masked;

	/* Another wake from here on queues the thread again.  */
	atomic_swap_uint(&li->li_thread_pending, 0);
	(void)(*li->li_thread_fn)((int)(li - linux_irqs), li->li_dev_id);
	if (masked)
		linux_irq_unmask(li);
}

/* The primary handler of a threaded interrupt that gives none.  */
static irqreturn_t
linux_irq_default_primary(int irq __unused, void *dev_id __unused)
{
	return IRQ_WAKE_THREAD;
}

/*
 * Mask and unmask a oneshot interrupt's line (request_threaded_irq
 * made sure its controller can).  A soft interrupt (IRQ domain) has no
 * line: its owner calls the handler, which is skipped while disabled.
 * An interrupt that comes before request_threaded_irq has stored the
 * cookie cannot be masked (as fdtbus_intr_establish warns): the thread
 * still runs, and the line stays unmasked that once.
 */
static bool
linux_irq_mask(struct linux_irq *li)
{
	if (li->li_soft) {
		li->li_soft_masked = true;
		return true;
	}
#ifdef CONFIG_OF
	void *cookie = atomic_load_consume(&li->li_cookie);

	if (li->li_fdt_phandle != 0 && cookie != NULL) {
		fdtbus_intr_mask(li->li_fdt_phandle, cookie);
		return true;
	}
#endif
	return false;
}

static void
linux_irq_unmask(struct linux_irq *li)
{
	if (li->li_soft)
		li->li_soft_masked = false;
#ifdef CONFIG_OF
	else if (li->li_fdt_phandle != 0)
		fdtbus_intr_unmask(li->li_fdt_phandle, li->li_cookie);
#endif
}

int
request_irq(unsigned int irq, irq_handler_t handler, unsigned long flags,
    const char *name, void *dev_id)
{
	return request_threaded_irq(irq, handler, NULL, flags, name, dev_id);
}

/*
 * request_irq with a thread function too: thread_fn runs in a thread of
 * the interrupt's own, where it may sleep, whenever the handler returns
 * IRQ_WAKE_THREAD (a NULL handler always does).  IRQF_ONESHOT keeps the
 * line masked from then until thread_fn has returned; its controller
 * must be able to mask it (-EOPNOTSUPP otherwise, and for PCI).
 * IRQF_NO_AUTOEN leaves the interrupt disabled until enable_irq.
 */
int
request_threaded_irq(unsigned int irq, irq_handler_t handler,
    irq_handler_t thread_fn, unsigned long flags, const char *name,
    void *dev_id)
{
	struct linux_irq *li;
	pci_intr_handle_t ih;
	struct workqueue *wq = NULL;
	void *cookie;
	int error;

	if (handler == NULL && thread_fn == NULL)
		return -EINVAL;
	if (handler == NULL) {
		/* As in Linux: else a level-triggered line stays raised.  */
		if ((flags & IRQF_ONESHOT) == 0)
			return -EINVAL;
		handler = linux_irq_default_primary;
	}
	if (irq == 0 || irq >= LINUX_NIRQ)
		return -EINVAL;
	if (thread_fn != NULL) {
		/* Linux's thread name, cut to what a thread's name holds.  */
		char wqname[MAXCOMLEN];

		snprintf(wqname, sizeof(wqname), "irq/%u-%s", irq,
		    name != NULL ? name : "");
		error = workqueue_create(&wq, wqname, linux_irq_thread,
		    &linux_irqs[irq], PRI_KTHREAD, IPL_VM, WQ_MPSAFE);
		if (error)
			return -error;
	}

	mutex_enter(&linux_irq_lock);
	if ((li = linux_irq_lookup(irq)) == NULL) {
		mutex_exit(&linux_irq_lock);
		error = -EINVAL;
		goto fail0;
	}
	if (li->li_cookie != NULL) {
		mutex_exit(&linux_irq_lock);
		error = -EBUSY;
		goto fail0;
	}
	if (thread_fn != NULL && (flags & IRQF_ONESHOT) != 0 &&
	    !li->li_soft && li->li_fdt_phandle == 0) {
		mutex_exit(&linux_irq_lock);
		error = -EOPNOTSUPP;	/* a PCI interrupt: cannot mask */
		goto fail0;
	}
	li->li_handler = handler;
	li->li_dev_id = dev_id;
	li->li_name = name;
	li->li_depth = (flags & IRQF_NO_AUTOEN) != 0;
	li->li_disabled = li->li_depth > 0;
	li->li_soft_masked = false;
	li->li_line_maskable = false;
	li->li_thread_fn = thread_fn;
	li->li_wq = wq;
	li->li_thread_pending = 0;
	li->li_oneshot = thread_fn != NULL && (flags & IRQF_ONESHOT) != 0;
	li->li_masked = false;
	ih = li->li_ih;
	mutex_exit(&linux_irq_lock);

	if (li->li_soft) {
		cookie = li;	/* delivered by linux_irq_soft_handle */
#ifdef CONFIG_OF
	} else if (li->li_fdt_phandle != 0) {
		cookie = fdtbus_intr_establish_xname(li->li_fdt_phandle,
		    li->li_fdt_index, IPL_VM, FDT_INTR_MPSAFE, linux_irq_intr,
		    li, name);
		if (cookie == NULL) {
			error = -EINVAL;
			goto fail1;
		}
		li->li_line_maskable = fdtbus_intr_maskable(li->li_fdt_phandle,
		    cookie);
		if (li->li_oneshot && !li->li_line_maskable) {
			fdtbus_intr_disestablish(li->li_fdt_phandle, cookie);
			error = -EOPNOTSUPP;
			goto fail1;
		}
		/* Started disabled (IRQF_NO_AUTOEN): masked as well.  */
		if (li->li_disabled && li->li_line_maskable)
			fdtbus_intr_mask(li->li_fdt_phandle, cookie);
#endif
	} else {
		pci_intr_setattr(li->li_pc, &ih, PCI_INTR_MPSAFE, true);
		cookie = pci_intr_establish_xname(li->li_pc, ih, IPL_VM,
		    linux_irq_intr, li, name);
		if (cookie == NULL) {
			error = -EINVAL;
			goto fail1;
		}
		if (__predict_false(boothowto & AB_DEBUG)) {
			char buf[PCI_INTRSTR_LEN];

			printf("%s: linux irq %u at %s%s\n", name, irq,
			    pci_intr_string(li->li_pc, ih, buf, sizeof(buf)),
			    thread_fn != NULL ? ", threaded" : "");
		}
	}

	mutex_enter(&linux_irq_lock);
	atomic_store_release(&li->li_cookie, cookie);
	mutex_exit(&linux_irq_lock);
	return 0;

fail1:	if (wq != NULL)
		workqueue_wait(wq, &li->li_work);
	mutex_enter(&linux_irq_lock);
	li->li_handler = NULL;
	li->li_dev_id = NULL;
	li->li_thread_fn = NULL;
	li->li_wq = NULL;
	mutex_exit(&linux_irq_lock);
fail0:	if (wq != NULL)
		workqueue_destroy(wq);
	return error;
}

/* Detach the handler; returns the name request_irq was given.  */
const void *
free_irq(unsigned int irq, void *dev_id)
{
	struct linux_irq *li;
	struct workqueue *wq;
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
	wq = li->li_wq;
	mutex_exit(&linux_irq_lock);

	/*
	 * A threaded interrupt: stop the handler waking the thread, and
	 * let a queued run finish -- it unmasks the line, while the
	 * cookie is still valid.
	 */
	if (wq != NULL) {
		li->li_disabled = true;
		synchronize_irq(irq);
		workqueue_wait(wq, &li->li_work);
	}

	/* A line still disabled by the driver is masked: unmask it.  */
	if (li->li_depth > 0)
		linux_irq_line_mask(li, false);

	/* Waits for a running handler to return.  */
	if (li->li_soft)
		synchronize_irq(irq);
#ifdef CONFIG_OF
	else if (li->li_fdt_phandle != 0)
		fdtbus_intr_disestablish(li->li_fdt_phandle, cookie);
#endif
	else
		pci_intr_disestablish(li->li_pc, cookie);

	mutex_enter(&linux_irq_lock);
	li->li_cookie = NULL;
	li->li_handler = NULL;
	li->li_dev_id = NULL;
	li->li_thread_fn = NULL;
	li->li_wq = NULL;
	li->li_depth = 0;
	li->li_soft_masked = false;
	li->li_line_maskable = false;
	mutex_exit(&linux_irq_lock);

	if (wq != NULL)
		workqueue_destroy(wq);
	return name;
}

/* request_threaded_irq undone by free_irq when dev's driver detaches.  */
struct linux_irq_devres {
	unsigned int	irq;
	void		*dev_id;
};

static void
linux_irq_devres_release(void *arg)
{
	struct linux_irq_devres *r = arg;

	(void)free_irq(r->irq, r->dev_id);
	kfree(r);
}

int
devm_request_threaded_irq(struct device *dev, unsigned int irq,
    irq_handler_t handler, irq_handler_t thread_fn, unsigned long flags,
    const char *name, void *dev_id)
{
	struct linux_irq_devres *r;
	int error;

	if (name == NULL)
		name = dev_name(dev);
	if ((r = kmalloc(sizeof(*r), GFP_KERNEL)) == NULL)
		return -ENOMEM;
	r->irq = irq;
	r->dev_id = dev_id;
	error = request_threaded_irq(irq, handler, thread_fn, flags, name,
	    dev_id);
	if (error) {
		kfree(r);
		return error;
	}
	return devm_add_action_or_reset(dev, linux_irq_devres_release, r);
}

int
devm_request_irq(struct device *dev, unsigned int irq,
    irq_handler_t handler, unsigned long flags, const char *name,
    void *dev_id)
{
	return devm_request_threaded_irq(dev, irq, handler, NULL, flags,
	    name, dev_id);
}

/*
 * Wait for handlers running on other CPUs to return: a high-priority
 * cross call runs as a soft interrupt on every CPU, which cannot begin
 * on a CPU while a hard interrupt handler runs there.  (Cross calls
 * take the soft interrupt levels only; the handlers' own level is not
 * one.)
 */
void
synchronize_irq(unsigned int irq __unused)
{

	if (!cold)
		xc_barrier(XC_HIGHPRI);
}

/*
 * The device-tree line of li at its controller, if it can (counted,
 * so apart from the oneshot mask); not before the cookie is stored.
 */
static void
linux_irq_line_mask(struct linux_irq *li, bool mask)
{
#ifdef CONFIG_OF
	void *cookie = atomic_load_consume(&li->li_cookie);

	if (!li->li_line_maskable || cookie == NULL)
		return;
	if (mask)
		fdtbus_intr_mask(li->li_fdt_phandle, cookie);
	else
		fdtbus_intr_unmask(li->li_fdt_phandle, cookie);
#endif
}

void
disable_irq_nosync(unsigned int irq)
{
	struct linux_irq *li = linux_irq_lookup(irq);

	if (li == NULL)
		return;
	mutex_spin_enter(&linux_irq_disable_lock);
	if (++li->li_depth == 1) {
		li->li_disabled = true;
		linux_irq_line_mask(li, true);
	}
	mutex_spin_exit(&linux_irq_disable_lock);
}

/* The handler will not be called again, nor is it running.  */
void
disable_irq(unsigned int irq)
{

	struct linux_irq *li = linux_irq_lookup(irq);

	disable_irq_nosync(irq);
	synchronize_irq(irq);
	/* And its thread, as in Linux (so not from the thread).  */
	if (li != NULL && li->li_wq != NULL)
		workqueue_wait(li->li_wq, &li->li_work);
}

void
enable_irq(unsigned int irq)
{
	struct linux_irq *li = linux_irq_lookup(irq);

	if (li == NULL)
		return;
	mutex_spin_enter(&linux_irq_disable_lock);
	if (li->li_depth == 0) {
		/* As Linux, which warns and leaves it enabled.  */
		mutex_spin_exit(&linux_irq_disable_lock);
		printf("linux irq %u: unbalanced enable_irq\n", irq);
		return;
	}
	if (--li->li_depth == 0) {
		linux_irq_line_mask(li, false);
		li->li_disabled = false;
	}
	mutex_spin_exit(&linux_irq_disable_lock);
}

/*
 * IRQ domains (<linux/irqdomain.h>): a domain maps its hardware sources
 * to software entries, whose handlers generic_handle_domain_irq calls
 * from the domain owner's interrupt handler.
 */
void
handle_simple_irq(struct irq_desc *desc __unused)
{
}

struct irq_domain *
irq_domain_create_linear(struct fwnode_handle *fwnode __unused,
    unsigned int size, const struct irq_domain_ops *ops, void *host_data)
{
	struct irq_domain *d;

	d = kzalloc(sizeof(*d), GFP_KERNEL);
	if (d == NULL)
		return NULL;
	d->map = kcalloc(size, sizeof(d->map[0]), GFP_KERNEL);
	if (d->map == NULL) {
		kfree(d);
		return NULL;
	}
	d->ops = ops;
	d->host_data = host_data;
	d->size = size;
	return d;
}

void
irq_domain_remove(struct irq_domain *d)
{
	unsigned int hwirq;

	for (hwirq = 0; hwirq < d->size; hwirq++) {
		if (d->map[hwirq] != 0)
			linux_irq_free(d->map[hwirq], 1);
	}
	kfree(d->map);
	kfree(d);
}

/* The interrupt number for source hwirq, created if new; 0 on failure.  */
unsigned int
irq_create_mapping(struct irq_domain *d, irq_hw_number_t hwirq)
{
	int irq;

	if (hwirq >= d->size)
		return 0;
	if (d->map[hwirq] != 0)
		return d->map[hwirq];
	irq = linux_irq_alloc(NULL, NULL, 1);
	if (irq < 0)
		return 0;
	if (d->ops->map != NULL && (*d->ops->map)(d, irq, hwirq) != 0) {
		linux_irq_free(irq, 1);
		return 0;
	}
	d->map[hwirq] = irq;
	return irq;
}

unsigned int
irq_find_mapping(struct irq_domain *d, irq_hw_number_t hwirq)
{

	return hwirq < d->size ? d->map[hwirq] : 0;
}

void
irq_dispose_mapping(unsigned int irq __unused)
{
	/* Freed with the domain.  */
}

/* Run the handler attached to source hwirq's interrupt.  */
int
generic_handle_domain_irq(struct irq_domain *d, irq_hw_number_t hwirq)
{
	struct linux_irq *li;
	unsigned int irq = irq_find_mapping(d, hwirq);

	if (irq == 0 || (li = linux_irq_lookup(irq)) == NULL)
		return -EINVAL;
	if (li->li_handler != NULL)
		(void)linux_irq_intr(li);	/* and wakes its thread */
	return 0;
}

/* A free interrupt number (node: NUMA, ignored), or a negative error.  */
int
irq_alloc_desc(int node __unused)
{
	int irq;

	irq = linux_irq_alloc(NULL, NULL, 1);
	return irq;
}

void
irq_free_desc(unsigned int irq)
{

	linux_irq_free(irq, 1);
}

/* Run the handler attached to irq, from any context.  */
int
generic_handle_irq(unsigned int irq)
{
	struct linux_irq *li;

	if (irq == 0 || (li = linux_irq_lookup(irq)) == NULL)
		return -EINVAL;
	if (li->li_handler != NULL)
		(void)linux_irq_intr(li);	/* and wakes its thread */
	return 0;
}
