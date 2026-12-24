/* $NetBSD: plic.c,v 1.5 2024/03/24 08:34:20 skrll Exp $ */

/*-
 * Copyright (c) 2022 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * Portions of this code is derived from software contributed to The NetBSD
 * Foundation by Simon Burge.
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

#include "opt_multiprocessor.h"

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: plic.c,v 1.5 2024/03/24 08:34:20 skrll Exp $");

#include <sys/param.h>

#include <sys/bus.h>
#include <sys/cpu.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/mutex.h>
#include <sys/pslist.h>
#include <sys/systm.h>
#include <sys/xcall.h>

#include <riscv/sysreg.h>
#include <riscv/dev/plicreg.h>
#include <riscv/dev/plicvar.h>

#define	PLIC_PRIORITY(irq)	(PLIC_PRIORITY_BASE + (irq) * 4)

#define	PLIC_ENABLE(sc, h, irq)	(PLIC_ENABLE_BASE +		 	       \
				 sc->sc_context[(h)] * PLIC_ENABLE_SIZE +      \
				 ((irq / 32) * sizeof(uint32_t)))

#define	PLIC_CONTEXT(sc, h)	(PLIC_CONTEXT_BASE +			\
				 sc->sc_context[(h)] * PLIC_CONTEXT_SIZE)
#define	PLIC_CLAIM(sc, h)	(PLIC_CONTEXT(sc, h) + PLIC_CLAIM_COMPLETE_OFFS)
#define	PLIC_COMPLETE(sc, h)	PLIC_CLAIM(sc, h)	/* same address */
#define	PLIC_THRESHOLD(sc, h)	(PLIC_CONTEXT(sc, h) + PLIC_THRESHOLD_OFFS)

#define	PLIC_READ(sc, reg)						\
	bus_space_read_4((sc)->sc_bst, (sc)->sc_bsh, (reg))
#define	PLIC_WRITE(sc, reg, val)					\
	bus_space_write_4((sc)->sc_bst, (sc)->sc_bsh, (reg), (val))


struct plic_softc *plic_sc;


/*
 * Each source has a list of handlers, as devices can share an interrupt:
 * all of them are called every time.  sc_lock is for changing the lists;
 * plic_intr() walks them without a lock, so a handler is freed only after
 * every CPU has left the interrupts it was in.
 *
 * A source is delivered to one hart, the one that established its first
 * handler.
 */
void *
plic_intr_establish_xname(u_int irq, int ipl, int flags,
    int (*func)(void *), void *arg, const char *xname)
{
	struct plic_softc * const sc = plic_sc;
	struct plic_intrhand *ih, *last, *it;

	if (irq < PLIC_FIRST_IRQ || irq > sc->sc_ndev) {
		aprint_error_dev(sc->sc_dev, "no irq %u\n", irq);
		return NULL;
	}
	struct plic_source * const src = &sc->sc_source[irq];

	ih = kmem_zalloc(sizeof(*ih), KM_SLEEP);
	PSLIST_ENTRY_INIT(ih, ih_entry);
	ih->ih_mpsafe = (flags & IST_MPSAFE) != 0;
	ih->ih_func = func;
	ih->ih_arg = arg;
	ih->ih_irq = irq;
	if (xname != NULL)
		strlcpy(ih->ih_xname, xname, sizeof(ih->ih_xname));
	else
		snprintf(ih->ih_xname, sizeof(ih->ih_xname), "irq %u", irq);
	evcnt_attach_dynamic(&ih->ih_ev, EVCNT_TYPE_INTR, NULL,
	    "plic", ih->ih_xname);

	mutex_enter(&sc->sc_lock);
	last = NULL;
	PSLIST_WRITER_FOREACH(it, &src->src_handlers, struct plic_intrhand,
	    ih_entry)
		last = it;
	if (last != NULL) {
		PSLIST_WRITER_INSERT_AFTER(last, ih, ih_entry);
	} else {
		PSLIST_WRITER_INSERT_HEAD(&src->src_handlers, ih, ih_entry);

		/*
		 * XXX need a better hart selection method
		 */
		src->src_hartid = curcpu()->ci_cpuid;
		plic_enable(sc, src->src_hartid, irq);
		plic_set_priority(sc, irq, 1);
	}
	mutex_exit(&sc->sc_lock);

	return ih;
}

void
plic_intr_disestablish(void *cookie)
{
	struct plic_softc * const sc = plic_sc;
	struct plic_intrhand * const ih = cookie;
	const u_int irq = ih->ih_irq;
	struct plic_source * const src = &sc->sc_source[irq];

	mutex_enter(&sc->sc_lock);
	PSLIST_WRITER_REMOVE(ih, ih_entry);
	const bool last = PSLIST_WRITER_FIRST(&src->src_handlers,
	    struct plic_intrhand, ih_entry) == NULL;
	if (last)
		plic_set_priority(sc, irq, 0);

	/*
	 * Wait for interrupts in progress.  Low priority cross calls run
	 * in a thread of each CPU, so not before it has left them.
	 */
	if (!cold)
		xc_barrier(0);

	/*
	 * Not earlier: the PLIC ignores the completion of a source that
	 * is not enabled, which would leave the source claimed for ever.
	 */
	if (last)
		plic_disable(sc, src->src_hartid, irq);
	mutex_exit(&sc->sc_lock);

	evcnt_detach(&ih->ih_ev);
	PSLIST_ENTRY_DESTROY(ih, ih_entry);
	kmem_free(ih, sizeof(*ih));
}

int
plic_intr(void *arg)
{
	struct plic_softc * const sc = arg;
	const cpuid_t hartid = curcpu()->ci_cpuid;
	const bus_addr_t claim_addr = PLIC_CLAIM(sc, hartid);
	const bus_addr_t complete_addr = PLIC_COMPLETE(sc, hartid);
	uint32_t pending;
	int rv = 0;

	while ((pending = PLIC_READ(sc, claim_addr)) > 0) {
		struct plic_intrhand *ih;

		KASSERTMSG(pending <= sc->sc_ndev, "irq %u", pending);

		PSLIST_READER_FOREACH(ih, &sc->sc_source[pending].src_handlers,
		    struct plic_intrhand, ih_entry) {
			ih->ih_ev.ev_count++;
#ifdef MULTIPROCESSOR
			if (!ih->ih_mpsafe) {
				KERNEL_LOCK(1, NULL);
				rv |= ih->ih_func(ih->ih_arg);
				KERNEL_UNLOCK_ONE(NULL);
			} else
#endif
				rv |= ih->ih_func(ih->ih_arg);
		}

		PLIC_WRITE(sc, complete_addr, pending);
	}

	return rv;
}

void
plic_enable(struct plic_softc *sc, u_int hartid, u_int irq)
{
	KASSERT(irq < PLIC_NIRQ);
	const bus_addr_t addr = PLIC_ENABLE(sc, hartid, irq);
	const uint32_t mask = __BIT(irq % 32);

	uint32_t reg = PLIC_READ(sc, addr);
	reg |= mask;

	PLIC_WRITE(sc, addr, reg);
}

void
plic_disable(struct plic_softc *sc, u_int hartid, u_int irq)
{
	KASSERT(irq < PLIC_NIRQ);
	const bus_addr_t addr = PLIC_ENABLE(sc, hartid, irq);
	const uint32_t mask = __BIT(irq % 32);

	uint32_t reg = PLIC_READ(sc, addr);
	reg &= ~mask;
	PLIC_WRITE(sc, addr, reg);
}

void
plic_set_priority(struct plic_softc *sc, u_int irq, uint32_t priority)
{
	KASSERT(irq < PLIC_NIRQ);
	const bus_addr_t addr = PLIC_PRIORITY(irq);

	PLIC_WRITE(sc, addr, priority);
}

void
plic_set_threshold(struct plic_softc *sc, cpuid_t hartid, uint32_t threshold)
{
	const bus_addr_t addr = PLIC_THRESHOLD(sc, hartid);

	PLIC_WRITE(sc, addr, threshold);
}

int
plic_attach_common(struct plic_softc *sc, bus_addr_t addr, bus_size_t size)
{
	/* The sources are numbered from 1 to sc_ndev. */
	const size_t szsources = sizeof(*sc->sc_source) * (sc->sc_ndev + 1);

	mutex_init(&sc->sc_lock, MUTEX_DEFAULT, IPL_NONE);
	sc->sc_source = kmem_zalloc(szsources, KM_SLEEP);
	for (u_int i = 0; i <= sc->sc_ndev; i++)
		PSLIST_INIT(&sc->sc_source[i].src_handlers);

	if (bus_space_map(sc->sc_bst, addr, size, 0, &sc->sc_bsh) != 0) {
		aprint_error_dev(sc->sc_dev, "couldn't map registers\n");
		kmem_free(sc->sc_source, szsources);
		mutex_destroy(&sc->sc_lock);
		return -1;
	}

	aprint_naive("\n");
	aprint_normal(": RISC-V PLIC (%u IRQs)\n", sc->sc_ndev);

	plic_sc = sc;

	/* Start with all interrupts disabled. */
	u_int irq;
	for (irq = PLIC_FIRST_IRQ; irq <= sc->sc_ndev; irq++) {
		plic_set_priority(sc, irq, 0);
	}

	struct cpu_info *ci;
	CPU_INFO_ITERATOR cii;
	/* Set priority thresholds for all interrupts to 0 (not masked). */
	for (CPU_INFO_FOREACH(cii, ci)) {
		plic_set_threshold(sc, ci->ci_cpuid, 0);
	}

	return 0;
}
