/*	$NetBSD: intr.c,v 1.171 2026/11/10 03:43:27 thorpej Exp $	*/

/*
 * Copyright (c) 2007, 2008, 2009, 2019 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Andrew Doran, and by Jason R. Thorpe.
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

/*
 * Copyright 2002 (c) Wasabi Systems, Inc.
 * All rights reserved.
 *
 * Written by Frank van der Linden for Wasabi Systems, Inc.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *      This product includes software developed for the NetBSD Project by
 *      Wasabi Systems, Inc.
 * 4. The name of Wasabi Systems, Inc. may not be used to endorse
 *    or promote products derived from this software without specific prior
 *    written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY WASABI SYSTEMS, INC. ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL WASABI SYSTEMS, INC
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

/*-
 * Copyright (c) 1991 The Regents of the University of California.
 * All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * William Jolitz.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 *	@(#)isa.c	7.2 (Berkeley) 5/13/91
 */

/*-
 * Copyright (c) 1993, 1994 Charles Hannum.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *	This product includes software developed by the University of
 *	California, Berkeley and its contributors.
 * 4. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 *	@(#)isa.c	7.2 (Berkeley) 5/13/91
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD: intr.c,v 1.171 2026/11/10 03:43:27 thorpej Exp $");

#include "opt_acpi.h"
#include "opt_intrdebug.h"
#include "opt_multiprocessor.h"
#include "opt_pci.h"

#include <sys/param.h>
#include <sys/atomic.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/syslog.h>
#include <sys/device.h>
#include <sys/kmem.h>
#include <sys/proc.h>
#include <sys/errno.h>
#include <sys/intr.h>
#include <sys/cpu.h>
#include <sys/xcall.h>
#include <sys/interrupt.h>
#include <sys/reboot.h> /* for AB_VERBOSE */
#include <sys/sdt.h>

#include <sys/kauth.h>
#include <sys/conf.h>

#include <ddb/db_active.h>

#include <uvm/uvm_extern.h>

#include <machine/i8259.h>
#include <machine/pio.h>

#include <x86/intr_private.h>

#include "ioapic.h"
#include "lapic.h"
#include "pci.h"
#include "acpica.h"
#ifndef XENPV
#include "hyperv.h"
#if NHYPERV > 0
#include <dev/hyperv/hypervvar.h>

extern void Xresume_hyperv_hypercall(void);
extern void Xrecurse_hyperv_hypercall(void);
#endif
#endif

#if NIOAPIC > 0 || NACPICA > 0
#include <machine/i82093var.h>
#include <machine/mpbiosvar.h>
#include <machine/mpacpi.h>
#endif

#if NLAPIC > 0
#include <machine/i82489reg.h>
#include <machine/i82489var.h>
#endif

#if NPCI > 0
#include <dev/pci/ppbreg.h>
#endif

#include <x86/pci/msipic.h>
#include <x86/pci/pci_msi_machdep.h>

#if NPCI == 0 || !defined(__HAVE_PCI_MSI_MSIX)
#define msipic_is_msi_pic(PIC)	(false)
#define msipic_is_maskable(PIC)	(true)
#endif

#ifdef DDB
#include <ddb/db_output.h>
#endif

#ifdef INTRDEBUG
#define DPRINTF(msg) printf msg
#else
#define DPRINTF(msg)
#endif

static SIMPLEQ_HEAD(, intrsource) io_interrupt_sources =
	SIMPLEQ_HEAD_INITIALIZER(io_interrupt_sources);

/*
 * The most interrupt sources that move from CPU to CPU at once: the
 * messages of an MSI (PCI_MSI_MAX_VECTORS).
 */
#define	INTR_MOVE_MAX		32

/*
 * Where the vectors for several messages of an MSI may lie.  They need
 * be consecutive, so they cannot all be in the priority class of their
 * level, which is only about what the local APIC delivers first.  But
 * they stay below the timer: the handlers run before the interrupt is
 * acknowledged, and would keep it waiting.
 */
#define	INTR_MSI_BLOCK_LOW	APIC_LEVEL(IPL_VM)
#if NLAPIC > 0
#define	INTR_MSI_BLOCK_HIGH	(LAPIC_TIMER_VECTOR - 1)
#else
#define	INTR_MSI_BLOCK_HIGH	IDT_INTR_HIGH
#endif

struct intr_move {
	struct cpu_info		*im_oci;	/* old CPU */
	struct cpu_info		*im_nci;	/* new CPU */
	bool			im_busy;	/* not detached: try again */
	bool			im_lossy;	/* stopped, the pic forgets */
	u_int			im_n;
	struct intr_move_source {
		struct intrsource	*ims_isp;
		int			ims_oslot;	/* on the old CPU */
		int			ims_nslot;	/* on the new one */
		int			ims_nvec;
		bool			ims_pending;	/* to run again */
	} im_src[INTR_MOVE_MAX];
};

static int intr_allocate_slot_cpu(struct cpu_info *, struct pic *, int, int *,
				  struct intrsource *);
static int __noinline intr_allocate_slot(struct pic *, int, int,
					 struct cpu_info **, int *, int *,
					 struct intrsource *);

static void intr_source_free(struct cpu_info *, int, struct pic *, int);

static void intr_establish_xcall(void *, void *);
static void intr_disestablish_xcall(void *, void *);

static const char *legacy_intr_string(int, char *, size_t, struct pic *);

static const char *xen_intr_string(int, char *, size_t, struct pic *);

#if defined(INTRSTACKSIZE)
static inline bool redzone_const_or_false(bool);
static inline int redzone_const_or_zero(int);
#endif

static void intr_redistribute(struct cpu_info *);
static struct intrsource *intr_get_io_intrsource(const char *);
static void intr_free_io_intrsource_direct(struct intrsource *);
static int intr_num_handlers(struct intrsource *);
static int intr_find_slots(struct cpu_info *, struct pic *, int *, u_int);
static int intr_set_affinity(struct intrsource *, const kcpuset_t *);

SDT_PROBE_DEFINE3(sdt, kernel, intr, entry,
    "int (*)(void *)"/*func*/,
    "void *"/*arg*/,
    "struct intrhand *"/*ih*/);
SDT_PROBE_DEFINE4(sdt, kernel, intr, return,
    "int (*)(void *)"/*func*/,
    "void *"/*arg*/,
    "struct intrhand *"/*ih*/,
    "int"/*handled*/);

/*
 * Fill in default interrupt table (in case of spurious interrupt
 * during configuration of kernel), setup interrupt control unit
 */
void
intr_default_setup(void)
{
	struct idt_vec *iv = &(cpu_info_primary.ci_idtvec);
	int i;

	/* icu vectors */
	for (i = 0; i < NUM_LEGACY_IRQS; i++) {
		idt_vec_reserve(iv, ICU_OFFSET + i);
		idt_vec_set(iv, ICU_OFFSET + i, legacy_stubs[i].ist_entry);
	}

	/*
	 * Eventually might want to check if it's actually there.
	 */
	i8259_default_setup();
}

/*
 * Run a function on a CPU, and wait for it.  Before the other CPUs run
 * it is called here, whichever CPU it is for.
 */
static void
intr_call_on(struct cpu_info *ci, xcfunc_t func, void *arg1, void *arg2)
{

	KASSERT(mutex_owned(&cpu_lock));

	/* No change of CPU between looking which it is and the call. */
	kpreempt_disable();
	if (ci == curcpu() || !mp_online) {
		(*func)(arg1, arg2);
		kpreempt_enable();
		return;
	}
	kpreempt_enable();

	xc_wait(xc_unicast(0, func, arg1, arg2, ci));
}

/*
 * Whether interrupts of devices may be sent to a CPU.  In the address of
 * a message, and in the redirection table of an IOAPIC, there are eight
 * bits for the ID of the local APIC, and one with all bits set means all
 * CPUs.  To reach the others takes the remapping of interrupts, which we
 * do not do.
 */
static bool
intr_cpu_ok(const struct cpu_info *ci)
{

	return (SPC_FLAGS(&ci->ci_schedstate) & SPCF_NOINTR) == 0 &&
	    ci->ci_cpuid < 0xff;
}

/*
 * Handle a NMI, possibly a machine check.
 * return true to panic system, false to ignore.
 */
void
x86_nmi(void)
{

	log(LOG_CRIT, "NMI port 61 %x, port 70 %x\n", inb(0x61), inb(0x70));
}

/*
 * Create an interrupt id such as "ioapic0 pin 9". This interrupt id is used
 * by MI code and intrctl(8).
 */
const char *
intr_create_intrid(int legacy_irq, struct pic *pic, int pin, char *buf,
    size_t len)
{
	int ih = 0;

#if NPCI > 0
#if defined(__HAVE_PCI_MSI_MSIX)
	if ((pic->pic_type == PIC_MSI) || (pic->pic_type == PIC_MSIX)) {
		uint64_t pih;
		int dev, vec;

		dev = msipic_get_devid(pic);
		vec = pin;
		pih = __SHIFTIN((uint64_t)dev, MSI_INT_DEV_MASK)
			| __SHIFTIN((uint64_t)vec, MSI_INT_VEC_MASK)
			| APIC_INT_VIA_MSI;
		if (pic->pic_type == PIC_MSI)
			MSI_INT_MAKE_MSI(pih);
		else if (pic->pic_type == PIC_MSIX)
			MSI_INT_MAKE_MSIX(pih);

		return x86_pci_msi_string(NULL, pih, buf, len);
	}
#endif /* __HAVE_PCI_MSI_MSIX */
#endif

	if (pic->pic_type == PIC_XEN) {
		ih = pin;	/* Port == pin */
		return xen_intr_string(pin, buf, len, pic);
	}

	/*
	 * If the device is pci, "legacy_irq" is always -1. Least 8 bit of "ih"
	 * is only used in intr_string() to show the irq number.
	 * If the device is "legacy"(such as floppy), it should not use
	 * intr_string().
	 */
	if (pic->pic_type == PIC_I8259) {
		ih = legacy_irq;
		return legacy_intr_string(ih, buf, len, pic);
	}

#if NIOAPIC > 0 || NACPICA > 0
	ih = ((pic->pic_apicid << APIC_INT_APIC_SHIFT) & APIC_INT_APIC_MASK)
	    | ((pin << APIC_INT_PIN_SHIFT) & APIC_INT_PIN_MASK);
	if (pic->pic_type == PIC_IOAPIC) {
		ih |= APIC_INT_VIA_APIC;
	}
	ih |= pin;
	return intr_string(ih, buf, len);
#endif

	return NULL; /* No pic found! */
}

/*
 * Find intrsource from io_interrupt_sources list.
 */
static struct intrsource *
intr_get_io_intrsource(const char *intrid)
{
	struct intrsource *isp;

	KASSERT(mutex_owned(&cpu_lock));

	SIMPLEQ_FOREACH(isp, &io_interrupt_sources, is_list) {
		KASSERT(isp->is_intrid != NULL);
		if (strncmp(intrid, isp->is_intrid, INTRIDBUF - 1) == 0)
			return isp;
	}
	return NULL;
}

/*
 * Allocate intrsource and add to io_interrupt_sources list.
 */
struct intrsource *
intr_allocate_io_intrsource(const char *intrid)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	struct intrsource *isp;
	struct percpu_evcnt *pep;

	KASSERT(mutex_owned(&cpu_lock));

	if (intrid == NULL)
		return NULL;

	isp = kmem_zalloc(sizeof(*isp), KM_SLEEP);
	pep = kmem_zalloc(sizeof(*pep) * ncpu, KM_SLEEP);
	isp->is_saved_evcnt = pep;
	for (CPU_INFO_FOREACH(cii, ci)) {
		pep->cpuid = ci->ci_cpuid;
		pep++;
	}
	strlcpy(isp->is_intrid, intrid, sizeof(isp->is_intrid));

	SIMPLEQ_INSERT_TAIL(&io_interrupt_sources, isp, is_list);

	return isp;
}

/*
 * Remove from io_interrupt_sources list and free by the intrsource pointer.
 */
static void
intr_free_io_intrsource_direct(struct intrsource *isp)
{
	KASSERT(mutex_owned(&cpu_lock));

	SIMPLEQ_REMOVE(&io_interrupt_sources, isp, intrsource, is_list);

	/* Is this interrupt established? */
	if (isp->is_evname[0] != '\0') {
		evcnt_detach(&isp->is_evcnt);
		isp->is_evname[0] = '\0';
	}

	kmem_free(isp->is_saved_evcnt,
	    sizeof(*(isp->is_saved_evcnt)) * ncpu);

	kmem_free(isp, sizeof(*isp));
}

/*
 * Remove from io_interrupt_sources list and free by the interrupt id.
 * This function can be used by MI code.
 */
void
intr_free_io_intrsource(const char *intrid)
{
	struct intrsource *isp;

	KASSERT(mutex_owned(&cpu_lock));

	if (intrid == NULL)
		return;

	if ((isp = intr_get_io_intrsource(intrid)) == NULL) {
		return;
	}

	/* If the interrupt uses shared IRQ, don't free yet. */
	if (isp->is_handlers != NULL) {
		return;
	}

	intr_free_io_intrsource_direct(isp);
}

/*
 * Free the intrsource of an interrupt that could not be established, if
 * it was made for that: not the one of a pin on which other handlers are
 * established, and not the one of a message, which goes with the message.
 */
static void
intr_free_unestablished(struct intrsource *isp, struct pic *pic)
{

	if (isp->is_handlers == NULL && !msipic_is_msi_pic(pic))
		intr_free_io_intrsource_direct(isp);
}

/*
 * Find n free slots on a CPU for sources of a pic.
 */
static int
intr_find_slots(struct cpu_info *ci, struct pic *pic, int *slots, u_int n)
{
	int start = 0;
	int max = MAX_INTR_SOURCES;
	u_int found = 0;

	KASSERT(mutex_owned(&cpu_lock));

	/* avoid reserved slots for legacy interrupts. */
	if (CPU_IS_PRIMARY(ci) && msipic_is_msi_pic(pic))
		start = NUM_LEGACY_IRQS;
	/* don't step over Xen's slots */
	if (vm_guest == VM_GUEST_XENPVH)
		max = SIR_XENIPL_VM;

	for (int i = start; i < max && found < n; i++) {
		if (ci->ci_isources[i] == NULL)
			slots[found++] = i;
	}

	return found == n ? 0 : EBUSY;
}

/*
 * Attach the event counter of a source.  The counter of a message stays
 * from its first handler until the message is released.
 */
static void
intr_attach_evcnt(struct intrsource *isp, struct pic *pic, int pin)
{
	const char *via;

	if (isp->is_evname[0] != '\0')
		return;

	if (pic->pic_type == PIC_MSI || pic->pic_type == PIC_MSIX)
		via = "vec";
	else
		via = "pin";
	snprintf(isp->is_evname, sizeof (isp->is_evname), "%s %d", via, pin);
	evcnt_attach_dynamic(&isp->is_evcnt, EVCNT_TYPE_INTR, NULL,
	    pic->pic_name, isp->is_evname);
}

static int
intr_allocate_slot_cpu(struct cpu_info *ci, struct pic *pic, int pin,
		       int *index, struct intrsource *chained)
{
	int slot, error;
	struct intrsource *isp;

	KASSERT(mutex_owned(&cpu_lock));

	if (pic == &i8259_pic) {
		KASSERT(CPU_IS_PRIMARY(ci));
		slot = pin;
	} else {
		/*
		 * intr_allocate_slot has checked for an existing mapping.
		 * Now look for a free slot.
		 */
		error = intr_find_slots(ci, pic, &slot, 1);
		if (error != 0)
			return error;
	}

	isp = ci->ci_isources[slot];
	if (isp == NULL) {
		isp = chained;
		KASSERT(isp != NULL);
		intr_attach_evcnt(isp, pic, pin);
		isp->is_active_cpu = ci->ci_cpuid;
		ci->ci_isources[slot] = isp;
	}

	*index = slot;
	return 0;
}

/*
 * A simple round-robin allocator to assign interrupts to CPUs.
 */
static int __noinline
intr_allocate_slot(struct pic *pic, int pin, int level,
		   struct cpu_info **cip, int *index, int *idt_slot,
		   struct intrsource *chained)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci, *lci;
	struct intrsource *isp;
	int slot = 0, idtvec, error;

	KASSERT(mutex_owned(&cpu_lock));

	/* First check if this pin is already used by an interrupt vector. */
	for (CPU_INFO_FOREACH(cii, ci)) {
		for (slot = 0 ; slot < MAX_INTR_SOURCES ; slot++) {
			if ((isp = ci->ci_isources[slot]) == NULL) {
				continue;
			}
			if (isp->is_pic == pic &&
			    pin != -1 && isp->is_pin == pin) {
				intr_attach_evcnt(isp, pic, pin);
				*idt_slot = isp->is_idtvec;
				*index = slot;
				*cip = ci;
				return 0;
			}
		}
	}

	/*
	 * The pic/pin combination doesn't have an existing mapping.
	 * Find a slot for a new interrupt source.  For the i8259 case,
	 * we always use reserved slots of the primary CPU.  Otherwise,
	 * we make an attempt to balance the interrupt load.
	 *
	 * PIC and APIC usage are essentially exclusive, so the reservation
	 * of the ISA slots is ignored when assigning IOAPIC slots.
	 */
	if (pic == &i8259_pic) {
		/*
		 * Must be directed to BP.
		 */
		ci = &cpu_info_primary;
		error = intr_allocate_slot_cpu(ci, pic, pin, &slot, chained);
	} else {
		/*
		 * Find least loaded AP/BP and try to allocate there.
		 */
		ci = NULL;
		for (CPU_INFO_FOREACH(cii, lci)) {
			if (!intr_cpu_ok(lci)) {
				continue;
			}
#if 0
			if (ci == NULL ||
			    ci->ci_nintrhand > lci->ci_nintrhand) {
				ci = lci;
			}
#else
			ci = &cpu_info_primary;
#endif
		}
		KASSERT(ci != NULL);
		error = intr_allocate_slot_cpu(ci, pic, pin, &slot, chained);

		/*
		 * If that did not work, allocate anywhere.
		 */
		if (error != 0) {
			for (CPU_INFO_FOREACH(cii, ci)) {
				if (!intr_cpu_ok(ci)) {
					continue;
				}
				error = intr_allocate_slot_cpu(ci, pic,
				    pin, &slot, chained);
				if (error == 0) {
					break;
				}
			}
		}
	}
	if (error != 0) {
		return error;
	}
	KASSERT(ci != NULL);

	/*
	 * Now allocate an IDT vector.
	 * For the 8259 these are reserved up front.
	 */
	if (pic == &i8259_pic) {
		idtvec = ICU_OFFSET + pin;
	} else {
		/*
		 * Several messages of one MSI have theirs already, see
		 * intr_allocate_msi_block().
		 */
		struct idt_vec *iv;

		iv = idt_vec_ref(&ci->ci_idtvec);
		idtvec = idt_vec_alloc(iv, APIC_LEVEL(level), IDT_INTR_HIGH);
	}
	if (idtvec < 0) {
		evcnt_detach(&ci->ci_isources[slot]->is_evcnt);
		ci->ci_isources[slot]->is_evname[0] = '\0';
		ci->ci_isources[slot] = NULL;
		return EBUSY;
	}
	ci->ci_isources[slot]->is_idtvec = idtvec;
	*idt_slot = idtvec;
	*index = slot;
	*cip = ci;
	return 0;
}

static void
intr_source_free(struct cpu_info *ci, int slot, struct pic *pic, int idtvec)
{
	struct intrsource *isp;
	struct idt_vec *iv;

	isp = ci->ci_isources[slot];
	iv = idt_vec_ref(&ci->ci_idtvec);

	if (isp->is_handlers != NULL)
		return;

	/* Whoever masked the source is gone with its handlers. */
	isp->is_mask_count = 0;
	ci->ci_imasked &= ~(1ULL << slot);
	isp->is_xname[0] = '\0';

	/* The device may still send this message, along with the others. */
	if ((isp->is_flags & IS_MSIBLOCK) != 0)
		return;

	ci->ci_isources[slot] = NULL;
	if (pic != &i8259_pic)
		idt_vec_free(iv, idtvec);

	isp->is_recurse = NULL;
	isp->is_resume = NULL;
}

#ifdef MULTIPROCESSOR
static int intr_biglock_wrapper(void *);
static int intr_wrapper(void *);

/*
 * intr_wrapper: perform diagnostic checks before and after calling the
 * real handler.
 * intr_biglock_wrapper: grab biglock and call a real interrupt handler.
 */

static int
intr_wrapper(void *vp)
{
	struct intrhand *ih = vp;
	struct lwp *l = curlwp;
	int locks;
	int nopreempt;
	int ret;

	locks = curcpu()->ci_biglock_count;
	nopreempt = l->l_nopreempt;
	SDT_PROBE3(sdt, kernel, intr, entry,
	    ih->ih_realfun, ih->ih_realarg, ih);
	ret = (*ih->ih_realfun)(ih->ih_realarg);
	SDT_PROBE4(sdt, kernel, intr, return,
	    ih->ih_realfun, ih->ih_realarg, ih, ret);
	KASSERTMSG(locks == curcpu()->ci_biglock_count,
	    "%s @ %p slipped locks %d -> %d",
	    ih->ih_xname, ih->ih_realfun, locks, curcpu()->ci_biglock_count);
	KASSERTMSG(nopreempt == l->l_nopreempt,
	    "%s @ %p slipped nopreempt %d -> %d lwp %p/%p func %p",
	    ih->ih_xname, ih->ih_realfun, nopreempt, l->l_nopreempt, l, curlwp,
	    ih->ih_realfun);

	return ret;
}

static int
intr_biglock_wrapper(void *vp)
{
	int ret;

	KERNEL_LOCK(1, NULL);

	ret = intr_wrapper(vp);

	KERNEL_UNLOCK_ONE(NULL);

	return ret;
}

#endif /* MULTIPROCESSOR */

#ifdef KDTRACE_HOOKS
static int
intr_kdtrace_wrapper(void *vp)
{
	struct intrhand *ih = vp;
	struct lwp *l = curlwp;
	int ret;

	int nopreempt;
	nopreempt = l->l_nopreempt;
	SDT_PROBE3(sdt, kernel, intr, entry,
	    ih->ih_realfun, ih->ih_realarg, ih);
	ret = (*ih->ih_realfun)(ih->ih_realarg);
	SDT_PROBE4(sdt, kernel, intr, return,
	    ih->ih_realfun, ih->ih_realarg, ih, ret);
	KASSERTMSG(nopreempt == l->l_nopreempt,
	    "%s @ %p slipped nopreempt %d -> %d  lwp %p/%p",
	    ih->ih_xname, ih->ih_realfun, nopreempt, l->l_nopreempt, l, curlwp);

	return ret;
}
#endif

/*
 * Append device name to intrsource. If device A and device B share IRQ number,
 * the device name of the interrupt id is "device A, device B".
 */
static void
intr_append_intrsource_xname(struct intrsource *isp, const char *xname)
{

	if (isp->is_xname[0] != '\0')
		strlcat(isp->is_xname, ", ", sizeof(isp->is_xname));
	strlcat(isp->is_xname, xname, sizeof(isp->is_xname));
}

/*
 * Called on bound CPU to handle calling pic_hwunmask from contexts
 * that are not already running on the bound CPU.
 *
 * => caller (on initiating CPU) holds cpu_lock on our behalf
 * => arg1: struct intrhand *ih
 */
static void
intr_hwunmask_xcall(void *arg1, void *arg2)
{
	struct intrhand * const ih = arg1;
	struct cpu_info * const ci = ih->ih_cpu;

	KASSERT(ci == curcpu() || !mp_online);

	const u_long psl = x86_read_psl();
	x86_disable_intr();

	struct intrsource * const source = ci->ci_isources[ih->ih_slot];
	struct pic * const pic = source->is_pic;

	if (source->is_mask_count == 0) {
		(*pic->pic_hwunmask)(pic, ih->ih_pin);
	}

	x86_write_psl(psl);
}

/*
 * Handle per-CPU component of interrupt establish.
 *
 * => caller (on initiating CPU) holds cpu_lock on our behalf
 * => arg1: struct intrhand *ih
 * => arg2: int idt_vec
 */
static void
intr_establish_xcall(void *arg1, void *arg2)
{
	struct idt_vec *iv;
	struct intrsource *source;
	struct intrstub *stubp;
	struct intrhand *ih;
	struct cpu_info *ci;
	int idt_vec;
	u_long psl;

	ih = arg1;

	KASSERT(ih->ih_cpu == curcpu() || !mp_online);

	ci = ih->ih_cpu;
	source = ci->ci_isources[ih->ih_slot];
	idt_vec = (int)(intptr_t)arg2;
	iv = idt_vec_ref(&ci->ci_idtvec);

	/* Disable interrupts locally. */
	psl = x86_read_psl();
	x86_disable_intr();

	/* Link in the handler and re-calculate masks. */
	*(ih->ih_prevp) = ih;
	x86_intr_calculatemasks(ci);

	/* Hook in new IDT vector and SPL state. */
	if (source->is_resume == NULL || source->is_idtvec != idt_vec) {
		if (source->is_idtvec != 0 && source->is_idtvec != idt_vec)
			idt_vec_free(iv, source->is_idtvec);
		source->is_idtvec = idt_vec;
		if (source->is_type == IST_LEVEL) {
			stubp = &source->is_pic->pic_level_stubs[ih->ih_slot];
		} else {
			stubp = &source->is_pic->pic_edge_stubs[ih->ih_slot];
		}
		source->is_resume = stubp->ist_resume;
		source->is_recurse = stubp->ist_recurse;
		idt_vec_set(iv, idt_vec, stubp->ist_entry);
	}

	/* Re-enable interrupts locally. */
	x86_write_psl(psl);
}

void *
intr_establish_xname(int legacy_irq, struct pic *pic, int pin, int type,
		     int level, int (*handler)(void *), void *arg,
		     bool known_mpsafe, const char *xname)
{
	struct intrhand **p, *q, *ih;
	struct cpu_info *ci;
	int slot, error, idt_vec;
	struct intrsource *chained, *source;
#ifdef MULTIPROCESSOR
	bool mpsafe = (known_mpsafe || level != IPL_VM);
#endif /* MULTIPROCESSOR */
	const char *intrstr;
	char intrstr_buf[INTRIDBUF];

	KASSERTMSG((legacy_irq == -1 || (0 <= legacy_irq && legacy_irq < 16)),
	    "bad legacy IRQ value: %d", legacy_irq);
	KASSERTMSG((legacy_irq != -1 || pic != &i8259_pic),
	    "non-legacy IRQ on i8259");

	ih = kmem_alloc(sizeof(*ih), KM_SLEEP);
	intrstr = intr_create_intrid(legacy_irq, pic, pin, intrstr_buf,
	    sizeof(intrstr_buf));
	KASSERT(intrstr != NULL);

	mutex_enter(&cpu_lock);

	/* allocate intrsource pool, if not yet. */
	chained = intr_get_io_intrsource(intrstr);
	if (chained == NULL) {
		if (msipic_is_msi_pic(pic)) {
			mutex_exit(&cpu_lock);
			kmem_free(ih, sizeof(*ih));
			printf("%s: %s has no intrsource\n", __func__, intrstr);
			return NULL;
		}
		chained = intr_allocate_io_intrsource(intrstr);
		if (chained == NULL) {
			mutex_exit(&cpu_lock);
			kmem_free(ih, sizeof(*ih));
			printf("%s: can't allocate io_intersource\n", __func__);
			return NULL;
		}
	}

	error = intr_allocate_slot(pic, pin, level, &ci, &slot, &idt_vec,
	    chained);
	if (error != 0) {
		intr_free_unestablished(chained, pic);
		mutex_exit(&cpu_lock);
		kmem_free(ih, sizeof(*ih));
		printf("failed to allocate interrupt slot for PIC %s pin %d\n",
		    pic->pic_name, pin);
		return NULL;
	}

	source = ci->ci_isources[slot];

	if (source->is_handlers != NULL &&
	    source->is_pic->pic_type != pic->pic_type) {
		intr_free_unestablished(chained, pic);
		mutex_exit(&cpu_lock);
		kmem_free(ih, sizeof(*ih));
		printf("%s: can't share intr source between "
		       "different PIC types (legacy_irq %d pin %d slot %d)\n",
		    __func__, legacy_irq, pin, slot);
		return NULL;
	}

	source->is_pin = pin;
	source->is_pic = pic;
	switch (source->is_type) {
	case IST_NONE:
		source->is_type = type;
		break;
	case IST_EDGE:
	case IST_LEVEL:
		if (source->is_type == type)
			break;
		/* FALLTHROUGH */
	case IST_PULSE:
		if (type != IST_NONE) {
			int otype = source->is_type;

			intr_source_free(ci, slot, pic, idt_vec);
			intr_free_unestablished(chained, pic);
			mutex_exit(&cpu_lock);
			kmem_free(ih, sizeof(*ih));
			printf("%s: pic %s pin %d: can't share "
			       "type %d with %d\n",
				__func__, pic->pic_name, pin,
				otype, type);
			return NULL;
		}
		break;
	default:
		panic("%s: bad intr type %d for pic %s pin %d\n",
		    __func__, source->is_type, pic->pic_name, pin);
		/* NOTREACHED */
	}
	intr_append_intrsource_xname(source, xname);

	/*
	 * If the establishing interrupt uses shared IRQ, the interrupt uses
	 * "ci->ci_isources[slot]" instead of allocated by the establishing
	 * device's pci_intr_alloc() or this function.
	 */
	if (source->is_handlers != NULL) {
		struct intrsource *isp, *nisp;

		SIMPLEQ_FOREACH_SAFE(isp, &io_interrupt_sources,
		    is_list, nisp) {
			if (strncmp(intrstr, isp->is_intrid, INTRIDBUF - 1) == 0
			    && isp->is_handlers == NULL)
				intr_free_io_intrsource_direct(isp);
		}
	}

	/*
	 * We're now committed.  Mask the interrupt in hardware and
	 * count it for load distribution.
	 */
	(*pic->pic_hwmask)(pic, pin);
	(ci->ci_nintrhand)++;

	/*
	 * Figure out where to put the handler.
	 * This is O(N^2), but we want to preserve the order, and N is
	 * generally small.
	 */
	for (p = &ci->ci_isources[slot]->is_handlers;
	     (q = *p) != NULL && q->ih_level > level;
	     p = &q->ih_next) {
		/* nothing */;
	}

	ih->ih_pic = pic;
	ih->ih_fun = ih->ih_realfun = handler;
	ih->ih_arg = ih->ih_realarg = arg;
	ih->ih_prevp = p;
	ih->ih_next = *p;
	ih->ih_level = level;
	ih->ih_pin = pin;
	ih->ih_cpu = ci;
	ih->ih_slot = slot;
	strlcpy(ih->ih_xname, xname, sizeof(ih->ih_xname));
#ifdef KDTRACE_HOOKS
	/*
	 * XXX i8254_clockintr is special -- takes a magic extra
	 * argument.  This should be fixed properly in some way that
	 * doesn't involve sketchy function pointer casts.  See also
	 * the comments in x86/isa/clock.c.
	 */
	if (handler != __FPTRCAST(int (*)(void *), i8254_clockintr)) {
		ih->ih_fun = intr_kdtrace_wrapper;
		ih->ih_arg = ih;
	}
#endif
#ifdef MULTIPROCESSOR
	if (!mpsafe) {
		KASSERT(handler !=			/* XXX */
		    __FPTRCAST(int (*)(void *), i8254_clockintr));
		ih->ih_fun = intr_biglock_wrapper;
		ih->ih_arg = ih;
	} else {
		if (handler !=
		    __FPTRCAST(int (*)(void *), i8254_clockintr)) { /* XXX */
#ifdef DIAGNOSTIC
			/* wrap all interrupts */
			ih->ih_fun = intr_wrapper;
			ih->ih_arg = ih;
#endif
		}
	}
#endif /* MULTIPROCESSOR */

	/* Update the interrupt state of the CPU. */
	intr_call_on(ci, intr_establish_xcall, ih, (void *)(intptr_t)idt_vec);

	/* All set up, so add a route for the interrupt and unmask it. */
	(*pic->pic_addroute)(pic, ci, pin, idt_vec, type);
	intr_call_on(ci, intr_hwunmask_xcall, ih, NULL);
	mutex_exit(&cpu_lock);

	if (bootverbose || cpu_index(ci) != 0)
		aprint_verbose("allocated pic %s type %s pin %d level %d to "
		    "%s slot %d idt entry %d\n",
		    pic->pic_name, type == IST_EDGE ? "edge" : "level", pin,
		    level, device_xname(ci->ci_dev), slot, idt_vec);

	return ih;
}

void *
intr_establish(int legacy_irq, struct pic *pic, int pin, int type, int level,
	       int (*handler)(void *), void *arg, bool known_mpsafe)
{

	return intr_establish_xname(legacy_irq, pic, pin, type,
	    level, handler, arg, known_mpsafe, "unknown");
}

/*
 * Called on bound CPU to handle intr_mask() / intr_unmask().
 *
 * => caller (on initiating CPU) holds cpu_lock on our behalf
 * => arg1: struct intrhand *ih
 * => arg2: true -> mask, false -> unmask.
 */
static void
intr_mask_xcall(void *arg1, void *arg2)
{
	struct intrhand * const ih = arg1;
	const uintptr_t mask = (uintptr_t)arg2;
	struct cpu_info * const ci = ih->ih_cpu;
	bool force_pending = false;

	KASSERT(ci == curcpu() || !mp_online);

	/*
	 * We need to disable interrupts to hold off the interrupt
	 * vectors.
	 */
	const u_long psl = x86_read_psl();
	x86_disable_intr();

	struct intrsource * const source = ci->ci_isources[ih->ih_slot];
	struct pic * const pic = source->is_pic;

	if (mask) {
		source->is_mask_count++;
		KASSERT(source->is_mask_count != 0);
		if (source->is_mask_count == 1) {
			(*pic->pic_hwmask)(pic, ih->ih_pin);
		}
	} else {
		KASSERT(source->is_mask_count != 0);
		if (--source->is_mask_count == 0) {
			(*pic->pic_hwunmask)(pic, ih->ih_pin);

			/*
			 * For level-sensitive interrupts, the hardware
			 * will let us know.  For everything else, we
			 * need to explicitly handle interrupts that
			 * happened when the source was masked.
			 */
			const uint64_t bit = 1ULL << ih->ih_slot;
			if (ci->ci_imasked & bit) {
				ci->ci_imasked &= ~bit;
				if (source->is_type != IST_LEVEL) {
					ci->ci_ipending |= bit;
					force_pending = true;
				}
			}
		}
	}

	/* Re-enable interrupts. */
	x86_write_psl(psl);

	if (force_pending) {
		/* Force processing of any pending interrupts. */
		splx(splhigh());
	}
}

static void
intr_mask_internal(struct intrhand * const ih, const bool mask)
{

	/* The source stays on its CPU while we hold cpu_lock. */
	mutex_enter(&cpu_lock);
	intr_call_on(ih->ih_cpu, intr_mask_xcall, ih,
	    (void *)(uintptr_t)mask);
	mutex_exit(&cpu_lock);
}

void
intr_mask(struct intrhand *ih)
{

	if (cpu_intr_p()) {
		/*
		 * Special case of calling intr_mask() from an interrupt
		 * handler: we MUST be called from the bound CPU for this
		 * interrupt (presumably from a handler we're about to
		 * mask).
		 *
		 * We can't take the cpu_lock in this case, and we must
		 * therefore be extra careful.
		 */
		KASSERT(ih->ih_cpu == curcpu() || !mp_online);
		intr_mask_xcall(ih, (void *)(uintptr_t)true);
		return;
	}

	intr_mask_internal(ih, true);
}

void
intr_unmask(struct intrhand *ih)
{

	/*
	 * This is not safe to call from an interrupt context because
	 * we don't want to accidentally unmask an interrupt source
	 * that's masked because it's being serviced.
	 */
	KASSERT(!cpu_intr_p());
	intr_mask_internal(ih, false);
}

/*
 * Called on bound CPU to handle intr_disestablish().
 *
 * => caller (on initiating CPU) holds cpu_lock on our behalf
 * => arg1: struct intrhand *ih
 * => arg2: unused
 */
static void
intr_disestablish_xcall(void *arg1, void *arg2)
{
	struct intrhand **p, *q;
	struct cpu_info *ci;
	struct pic *pic;
	struct intrsource *source;
	struct intrhand *ih;
	u_long psl;
	int idtvec;

	ih = arg1;
	ci = ih->ih_cpu;

	KASSERT(ci == curcpu() || !mp_online);

	/* Disable interrupts locally. */
	psl = x86_read_psl();
	x86_disable_intr();

	pic = ci->ci_isources[ih->ih_slot]->is_pic;
	source = ci->ci_isources[ih->ih_slot];
	idtvec = source->is_idtvec;

	(*pic->pic_hwmask)(pic, ih->ih_pin);

	/*
	 * ci_pending is stable on the current CPU while interrupts are
	 * blocked, and we only need to synchronize with interrupt
	 * vectors on the same CPU, so no need for atomics or membars.
	 */
	ci->ci_ipending &= ~(1ULL << ih->ih_slot);

	/*
	 * Remove the handler from the chain.
	 */
	for (p = &source->is_handlers; (q = *p) != NULL && q != ih;
	     p = &q->ih_next)
		;
	if (q == NULL) {
		x86_write_psl(psl);
		panic("%s: handler not registered", __func__);
		/* NOTREACHED */
	}

	*p = q->ih_next;

	x86_intr_calculatemasks(ci);
	/*
	 * If there is no any handler, 1) do delroute because it has no
	 * any source and 2) dont' hwunmask to prevent spurious interrupt.
	 *
	 * If there is any handler, 1) don't delroute because it has source
	 * and 2) do hwunmask to be able to get interrupt again.
	 *
	 */
	if (source->is_handlers == NULL)
		(*pic->pic_delroute)(pic, ci, ih->ih_pin, idtvec,
		    source->is_type);
	else if (source->is_mask_count == 0)
		(*pic->pic_hwunmask)(pic, ih->ih_pin);

	/* If the source is free we can drop it now. */
	intr_source_free(ci, ih->ih_slot, pic, idtvec);

	/* Re-enable interrupts. */
	x86_write_psl(psl);

	DPRINTF(("%s: remove slot %d (pic %s pin %d vec %d)\n",
	    device_xname(ci->ci_dev), ih->ih_slot, pic->pic_name,
	    ih->ih_pin, idtvec));
}

static int
intr_num_handlers(struct intrsource *isp)
{
	struct intrhand *ih;
	int num;

	num = 0;
	for (ih = isp->is_handlers; ih != NULL; ih = ih->ih_next)
		num++;

	return num;
}

/*
 * Deregister an interrupt handler.
 */
void
intr_disestablish(struct intrhand *ih)
{
	struct cpu_info *ci;
	struct intrsource *isp;

	/*
	 * Count the removal for load balancing, and update the interrupt
	 * state of the CPU.
	 */
	mutex_enter(&cpu_lock);
	ci = ih->ih_cpu;
	(ci->ci_nintrhand)--;
	KASSERT(ci->ci_nintrhand >= 0);
	isp = ci->ci_isources[ih->ih_slot];
	intr_call_on(ci, intr_disestablish_xcall, ih, NULL);
	if (!msipic_is_msi_pic(isp->is_pic) && intr_num_handlers(isp) < 1) {
		intr_free_io_intrsource_direct(isp);
	}
	mutex_exit(&cpu_lock);
	kmem_free(ih, sizeof(*ih));
}

static const char *
xen_intr_string(int port, char *buf, size_t len, struct pic *pic)
{
	KASSERT(pic->pic_type == PIC_XEN);

	KASSERT(port >= 0);

	snprintf(buf, len, "%s chan %d", pic->pic_name, port);

	return buf;
}

static const char *
legacy_intr_string(int ih, char *buf, size_t len, struct pic *pic)
{
	int legacy_irq;

	KASSERT(pic->pic_type == PIC_I8259);
#if NLAPIC > 0
	KASSERT(APIC_IRQ_ISLEGACY(ih));

	legacy_irq = APIC_IRQ_LEGACY_IRQ(ih);
#else
	legacy_irq = ih;
#endif
	KASSERT(legacy_irq >= 0 && legacy_irq < 16);

	snprintf(buf, len, "%s pin %d", pic->pic_name, legacy_irq);

	return buf;
}

const char *
intr_string(intr_handle_t ih, char *buf, size_t len)
{
#if NIOAPIC > 0
	struct ioapic_softc *pic;
#endif

	if (ih == 0)
		panic("%s: bogus handle 0x%" PRIx64, __func__, ih);

#if NIOAPIC > 0
	if (ih & APIC_INT_VIA_APIC) {
		pic = ioapic_find(APIC_IRQ_APIC(ih));
		if (pic != NULL) {
			snprintf(buf, len, "%s pin %d",
			    device_xname(pic->sc_dev), APIC_IRQ_PIN(ih));
		} else {
			snprintf(buf, len,
			    "apic %d int %d (irq %d)",
			    APIC_IRQ_APIC(ih),
			    APIC_IRQ_PIN(ih),
			    APIC_IRQ_LEGACY_IRQ(ih));
		}
	} else
		snprintf(buf, len, "irq %d", APIC_IRQ_LEGACY_IRQ(ih));

#elif NLAPIC > 0
	snprintf(buf, len, "irq %d", APIC_IRQ_LEGACY_IRQ(ih));
#else
	snprintf(buf, len, "irq %d", (int) ih);
#endif
	return buf;

}

/*
 * Fake interrupt handler structures for the benefit of symmetry with
 * other interrupt sources, and the benefit of x86_intr_calculatemasks()
 */
struct intrhand fake_timer_intrhand;
struct intrhand fake_ipi_intrhand;
#if NHYPERV > 0
struct intrhand fake_hyperv_intrhand;
#endif

#if NLAPIC > 0 && defined(MULTIPROCESSOR)
static const char *x86_ipi_names[X86_NIPI] = X86_IPI_NAMES;
#endif

#if defined(INTRSTACKSIZE)
static inline bool
redzone_const_or_false(bool x)
{
#ifdef DIAGNOSTIC
	return x;
#else
	return false;
#endif /* !DIAGNOSTIC */
}

static inline int
redzone_const_or_zero(int x)
{
	return redzone_const_or_false(true) ? x : 0;
}
#endif

/*
 * Initialize all handlers that aren't dynamically allocated, and exist
 * for each CPU.
 */
void
cpu_intr_init(struct cpu_info *ci)
{
#if NLAPIC > 0
	struct intrsource *isp;
	static int first = 1;
#if defined(MULTIPROCESSOR)
	int i;
#endif

	isp = kmem_zalloc(sizeof(*isp), KM_SLEEP);
	isp->is_recurse = Xrecurse_lapic_ltimer;
	isp->is_resume = Xresume_lapic_ltimer;
	fake_timer_intrhand.ih_pic = &local_pic;
	fake_timer_intrhand.ih_level = IPL_CLOCK;
	isp->is_handlers = &fake_timer_intrhand;
	isp->is_pic = &local_pic;
	ci->ci_isources[LIR_TIMER] = isp;
	evcnt_attach_dynamic(&isp->is_evcnt,
	    first ? EVCNT_TYPE_INTR : EVCNT_TYPE_MISC, NULL,
	    device_xname(ci->ci_dev), "timer");
	first = 0;

#ifdef MULTIPROCESSOR
	isp = kmem_zalloc(sizeof(*isp), KM_SLEEP);
	isp->is_recurse = Xrecurse_lapic_ipi;
	isp->is_resume = Xresume_lapic_ipi;
	fake_ipi_intrhand.ih_pic = &local_pic;
	fake_ipi_intrhand.ih_level = IPL_HIGH;
	isp->is_handlers = &fake_ipi_intrhand;
	isp->is_pic = &local_pic;
	ci->ci_isources[LIR_IPI] = isp;

	for (i = 0; i < X86_NIPI; i++)
		evcnt_attach_dynamic(&ci->ci_ipi_events[i], EVCNT_TYPE_MISC,
		    NULL, device_xname(ci->ci_dev), x86_ipi_names[i]);
#endif /* MULTIPROCESSOR */

#if NHYPERV > 0
	if (hyperv_hypercall_enabled()) {
		isp = kmem_zalloc(sizeof(*isp), KM_SLEEP);
		isp->is_recurse = Xrecurse_hyperv_hypercall;
		isp->is_resume = Xresume_hyperv_hypercall;
		fake_hyperv_intrhand.ih_level = IPL_NET;
		isp->is_handlers = &fake_hyperv_intrhand;
		isp->is_pic = &local_pic;
		ci->ci_isources[LIR_HV] = isp;
		evcnt_attach_dynamic(&isp->is_evcnt, EVCNT_TYPE_INTR, NULL,
		    device_xname(ci->ci_dev), "Hyper-V hypercall");
	}
#endif /* NHYPERV > 0 */
#endif /* NLAPIC > 0 */

#if defined(__HAVE_PREEMPTION)
	x86_init_preempt(ci);

#endif
	x86_intr_calculatemasks(ci);

#if defined(INTRSTACKSIZE)
	vaddr_t istack;

	/*
	 * If the red zone is activated, protect both the top and
	 * the bottom of the stack with an unmapped page.
	 */
	istack = uvm_km_alloc(kernel_map,
	    INTRSTACKSIZE + redzone_const_or_zero(2 * PAGE_SIZE), 0,
	    UVM_KMF_WIRED | UVM_KMF_ZERO);
	if (redzone_const_or_false(true)) {
		pmap_kremove(istack, PAGE_SIZE);
		pmap_kremove(istack + INTRSTACKSIZE + PAGE_SIZE, PAGE_SIZE);
		pmap_update(pmap_kernel());
	}

	/*
	 * 33 used to be 1.  Arbitrarily reserve 32 more register_t's
	 * of space for ddb(4) to examine some subroutine arguments
	 * and to hunt for the next stack frame.
	 */
	ci->ci_intrstack = (char *)istack + redzone_const_or_zero(PAGE_SIZE) +
	    INTRSTACKSIZE - 33 * sizeof(register_t);
#endif

	ci->ci_idepth = -1;
}

#if defined(INTRDEBUG) || defined(DDB)

void
intr_printconfig(void)
{
	int i;
	struct intrhand *ih;
	struct intrsource *isp;
	struct cpu_info *ci;
	CPU_INFO_ITERATOR cii;
	void (*pr)(const char *, ...);

	pr = printf;
#ifdef DDB
	if (db_active) {
		pr = db_printf;
	}
#endif

	for (CPU_INFO_FOREACH(cii, ci)) {
		(*pr)("%s: interrupt masks:\n", device_xname(ci->ci_dev));
		for (i = 0; i < NIPL; i++)
			(*pr)("IPL %d mask %016"PRIx64" unmask %016"PRIx64"\n",
			    i, ci->ci_imask[i], ci->ci_iunmask[i]);
		for (i = 0; i < MAX_INTR_SOURCES; i++) {
			isp = ci->ci_isources[i];
			if (isp == NULL)
				continue;
			(*pr)("%s source %d is pin %d from pic %s type %d "
			    "maxlevel %d\n", device_xname(ci->ci_dev), i,
			    isp->is_pin, isp->is_pic->pic_name, isp->is_type,
			    isp->is_maxlevel);
			for (ih = isp->is_handlers; ih != NULL;
			     ih = ih->ih_next)
				(*pr)("\thandler %p level %d\n",
				    ih->ih_fun, ih->ih_level);
#if NIOAPIC > 0
			if (isp->is_pic->pic_type == PIC_IOAPIC) {
				struct ioapic_softc *sc;
				sc = isp->is_pic->pic_ioapic;
				(*pr)("\tioapic redir 0x%x\n",
				    sc->sc_pins[isp->is_pin].ip_map->redir);
			}
#endif

		}
	}
}

#endif

/*
 * Save current affinitied cpu's interrupt count.
 */
static void
intr_save_evcnt(struct intrsource *source, cpuid_t cpuid)
{
	struct percpu_evcnt *pep;
	uint64_t curcnt;
	int i;

	curcnt = source->is_evcnt.ev_count;
	pep = source->is_saved_evcnt;

	for (i = 0; i < ncpu; i++) {
		if (pep[i].cpuid == cpuid) {
			pep[i].count = curcnt;
			break;
		}
	}
}

/*
 * Restore current affinitied cpu's interrupt count.
 */
static void
intr_restore_evcnt(struct intrsource *source, cpuid_t cpuid)
{
	struct percpu_evcnt *pep;
	int i;

	pep = source->is_saved_evcnt;

	for (i = 0; i < ncpu; i++) {
		if (pep[i].cpuid == cpuid) {
			source->is_evcnt.ev_count = pep[i].count;
			break;
		}
	}
}

/*
 * Moving interrupts from one CPU to another
 *
 * A CPU knows an interrupt source by a slot in its ci_isources[] and by
 * an IDT vector, whose gate leads to the stub for that slot.  Both are
 * the CPU's, so a source that moves is given new ones, and its pic is
 * told the new vector together with the new CPU.  cpu_lock is held all
 * the time, so nothing else about the source changes meanwhile, except
 * is_mask_count for as long as a handler may run.
 *
 *	1. Find slots and vectors on the new CPU.
 *	2. Stop the source at its pic.
 *	3. On the old CPU, take it out of its slot.  From here on no
 *	   handler runs.
 *	4. On the new CPU, put it into its slot and set the gate.
 *	5. Give the pic the new route.
 *	6. On the new CPU, unmask it.
 *
 * An interrupt sent before step 2 may still be anywhere on its way to
 * the handler:
 *
 * - On its way from a pin of an IOAPIC.  A level-triggered pin stays
 *   closed until the local APIC's acknowledgement comes back, which
 *   names the pin by its vector: with the new vector in place it would
 *   miss the pin, and the pin stay closed for good.  So step 3 does
 *   nothing while the pin waits, and is tried again.
 *
 * - Waiting in the old CPU's local APIC, or held back by us in
 *   ci_ipending or ci_imasked.  A level-triggered interrupt will come
 *   again on the new CPU, as the device still asserts it.  Of an edge or
 *   a message there is no other trace; the handlers are run once on the
 *   new CPU in its place.
 *
 * - Not sent at all.  An MSI without mask bits can only be stopped by
 *   turning it off, and what the device has to say meanwhile is lost.
 *   So the handlers are run in any case.
 *
 * What waits in the local APIC is delivered to the old CPU all the same
 * after step 3.  The gate is still there, see idt_vec_free(), and its
 * stub finds the slot empty and acknowledges.
 *
 * Several messages of one MSI
 *
 * An MSI has one address and one data register, however many messages it
 * has: the device puts the number of the message into the low bits of
 * the data.  On this machine the address is the CPU and the data the
 * vector, so all messages go to the same CPU, and their vectors are
 * consecutive and begin at a multiple of their number.  Such a block is
 * allocated with the messages, before any handler, and a message without
 * a handler has its slot and its gate like the others: the device can
 * send it, and then it stays pending until a handler comes.
 *
 * The block also moves as one.  Which message moves it?  A driver with
 * an interrupt per queue, or an administrator, sends each somewhere else;
 * if each took the others along they would all end up where the last one
 * went, after a tour of the CPUs.  So the first message that has a
 * handler takes the others along, and the others refuse (ENOTSUP) to be
 * moved away from it.
 */

/*
 * Whether the local APIC of this CPU has an interrupt with this vector
 * that it has not yet delivered.
 */
static bool
intr_lapic_requested(int vec)
{
#if NLAPIC > 0
	const uint32_t irr = lapic_readreg(LAPIC_IRR + (vec / 32) * 0x10);

	return (irr & __BIT(vec % 32)) != 0;
#else
	return false;
#endif
}

/*
 * Step 3: take the sources out of their slots on the old CPU.
 *
 * => caller (on initiating CPU) holds cpu_lock on our behalf
 * => arg1: struct intr_move *im
 */
static void
intr_move_detach_xcall(void *arg1, void *arg2)
{
	struct intr_move * const im = arg1;
	struct cpu_info * const ci = im->im_oci;
	struct idt_vec * const iv = idt_vec_ref(&ci->ci_idtvec);

	KASSERT(ci == curcpu() || !mp_online);

	/*
	 * The last message has left the device when the masking in step 2
	 * has been read back.  Let it reach the local APIC.
	 */
	DELAY(1);

	const u_long psl = x86_read_psl();
	x86_disable_intr();

	struct intrsource *isp = im->im_src[0].ims_isp;
	struct pic * const pic = isp->is_pic;
	if (pic->pic_trymask != NULL) {
		KASSERT(im->im_n == 1);
		if (!(*pic->pic_trymask)(pic, isp->is_pin)) {
			im->im_busy = true;
			x86_write_psl(psl);
			return;
		}
	}
	im->im_busy = false;

	for (u_int i = 0; i < im->im_n; i++) {
		struct intr_move_source * const ims = &im->im_src[i];
		const uint64_t bit = 1ULL << ims->ims_oslot;

		isp = ims->ims_isp;
		KASSERT(ci->ci_isources[ims->ims_oslot] == isp);

		ims->ims_pending = isp->is_type != IST_LEVEL &&
		    (((ci->ci_ipending | ci->ci_imasked) & bit) != 0 ||
			(ci == curcpu() &&
			    intr_lapic_requested(isp->is_idtvec)) ||
			(im->im_lossy && isp->is_handlers != NULL));
		ci->ci_ipending &= ~bit;
		ci->ci_imasked &= ~bit;

		ci->ci_isources[ims->ims_oslot] = NULL;
		idt_vec_free(iv, isp->is_idtvec);
	}
	x86_intr_calculatemasks(ci);

	x86_write_psl(psl);
}

/*
 * Step 4: put the sources into their slots on the new CPU.
 *
 * => caller (on initiating CPU) holds cpu_lock on our behalf
 * => arg1: struct intr_move *im
 */
static void
intr_move_attach_xcall(void *arg1, void *arg2)
{
	struct intr_move * const im = arg1;
	struct cpu_info * const ci = im->im_nci;
	struct idt_vec * const iv = idt_vec_ref(&ci->ci_idtvec);

	KASSERT(ci == curcpu() || !mp_online);

	const u_long psl = x86_read_psl();
	x86_disable_intr();

	for (u_int i = 0; i < im->im_n; i++) {
		struct intr_move_source * const ims = &im->im_src[i];
		struct intrsource * const isp = ims->ims_isp;
		struct pic * const pic = isp->is_pic;
		const struct intrstub * const stubp =
		    isp->is_type == IST_LEVEL ?
		    &pic->pic_level_stubs[ims->ims_nslot] :
		    &pic->pic_edge_stubs[ims->ims_nslot];

		KASSERT(ci->ci_isources[ims->ims_nslot] == NULL);

		isp->is_idtvec = ims->ims_nvec;
		isp->is_resume = stubp->ist_resume;
		isp->is_recurse = stubp->ist_recurse;
		ci->ci_isources[ims->ims_nslot] = isp;
		idt_vec_set(iv, ims->ims_nvec, stubp->ist_entry);
	}
	x86_intr_calculatemasks(ci);

	x86_write_psl(psl);
}

/*
 * Step 6: let the interrupts come, and run the handlers for those that
 * came while the sources moved.
 *
 * => caller (on initiating CPU) holds cpu_lock on our behalf
 * => arg1: struct intr_move *im
 */
static void
intr_move_unmask_xcall(void *arg1, void *arg2)
{
	struct intr_move * const im = arg1;
	struct cpu_info * const ci = im->im_nci;
	bool force_pending = false;

	KASSERT(ci == curcpu() || !mp_online);

	const u_long psl = x86_read_psl();
	x86_disable_intr();

	for (u_int i = 0; i < im->im_n; i++) {
		struct intr_move_source * const ims = &im->im_src[i];
		struct intrsource * const isp = ims->ims_isp;
		struct pic * const pic = isp->is_pic;
		const uint64_t bit = 1ULL << ims->ims_nslot;

		if (isp->is_handlers == NULL) {
			/* Not routed, and kept for the first handler. */
			if (ims->ims_pending)
				ci->ci_ipending |= bit;
		} else if (isp->is_mask_count == 0) {
			(*pic->pic_hwunmask)(pic, isp->is_pin);
			if (ims->ims_pending) {
				ci->ci_ipending |= bit;
				force_pending = true;
			}
		} else {
			/* The new route may have unmasked it. */
			(*pic->pic_hwmask)(pic, isp->is_pin);
			if (ims->ims_pending)
				ci->ci_imasked |= bit;
		}
	}

	x86_write_psl(psl);

	if (force_pending) {
		/* Force processing of any pending interrupts. */
		splx(splhigh());
	}
}

/*
 * Whether a source can be moved at all.
 */
static bool
intr_is_movable(const struct pic *pic)
{

	switch (pic->pic_type) {
	case PIC_IOAPIC:
	case PIC_MSI:
	case PIC_MSIX:
		return true;
	default:
		/* The i8259 interrupts the primary only, see i8259.c. */
		return false;
	}
}

/*
 * Step 1: find room for the sources on the new CPU.
 */
static int
intr_move_place(struct intr_move *im)
{
	struct intrsource * const isp = im->im_src[0].ims_isp;
	const bool block = (isp->is_flags & IS_MSIBLOCK) != 0;
	struct cpu_info * const ci = im->im_nci;
	struct idt_vec * const iv = idt_vec_ref(&ci->ci_idtvec);
	int slots[INTR_MOVE_MAX];
	int error, vec;

	KASSERT(mutex_owned(&cpu_lock));
	KASSERT(block || im->im_n == 1);

	error = intr_find_slots(ci, isp->is_pic, slots, im->im_n);
	if (error != 0) {
		DPRINTF(("no room for %u of %s on %s\n", im->im_n,
		    isp->is_intrid, device_xname(ci->ci_dev)));
		return error;
	}

	if (block) {
		vec = idt_vec_alloc_block(iv, INTR_MSI_BLOCK_LOW,
		    INTR_MSI_BLOCK_HIGH, im->im_n);
	} else {
		vec = idt_vec_alloc(iv,
		    APIC_LEVEL(isp->is_handlers->ih_level), IDT_INTR_HIGH);
	}
	if (vec < 0) {
		DPRINTF(("no vectors for %u of %s on %s\n", im->im_n,
		    isp->is_intrid, device_xname(ci->ci_dev)));
		return EBUSY;
	}

	for (u_int i = 0; i < im->im_n; i++) {
		struct intr_move_source * const ims = &im->im_src[i];

		ims->ims_nslot = slots[i];
		ims->ims_nvec = block ? vec + ims->ims_isp->is_pin : vec;
	}

	return 0;
}

/*
 * Collect the messages of an MSI that has several from their slots on
 * the old CPU.
 */
static void
intr_move_collect(struct intr_move *im, struct pic *pic)
{
	struct cpu_info * const ci = im->im_oci;
	int slot;

	KASSERT(mutex_owned(&cpu_lock));

	im->im_n = 0;
	for (slot = 0; slot < MAX_INTR_SOURCES; slot++) {
		struct intrsource * const isp = ci->ci_isources[slot];

		if (isp == NULL || isp->is_pic != pic ||
		    (isp->is_flags & IS_MSIBLOCK) == 0)
			continue;
		KASSERT(im->im_n < INTR_MOVE_MAX);
		im->im_src[im->im_n].ims_isp = isp;
		im->im_src[im->im_n].ims_oslot = slot;
		im->im_n++;
	}
}

/*
 * Move an interrupt source to another CPU, with the other messages if
 * it is one of several of an MSI.
 */
static int
intr_move(struct intrsource *isp, struct cpu_info *oci, struct cpu_info *nci)
{
	struct intr_move im;
	struct intrhand *ih;
	struct pic * const pic = isp->is_pic;
	int error, tries;

	KASSERT(mutex_owned(&cpu_lock));
	KASSERT(intr_is_movable(pic));
	KASSERT(nci != oci);

	/* 1. */
	memset(&im, 0, sizeof(im));
	im.im_oci = oci;
	im.im_nci = nci;
	if ((isp->is_flags & IS_MSIBLOCK) != 0) {
		intr_move_collect(&im, pic);
	} else {
		im.im_n = 1;
		im.im_src[0].ims_isp = isp;
		im.im_src[0].ims_oslot = isp->is_handlers->ih_slot;
	}
	error = intr_move_place(&im);
	if (error != 0)
		return error;

	/* 2.  A pic that can tell whether a pin is idle is asked in 3. */
	if (pic->pic_trymask == NULL) {
		for (u_int i = 0; i < im.im_n; i++) {
			isp = im.im_src[i].ims_isp;
			if (isp->is_handlers == NULL)
				continue;
			(*pic->pic_delroute)(pic, oci, isp->is_pin,
			    isp->is_idtvec, isp->is_type);
		}
	}
	im.im_lossy = msipic_is_msi_pic(pic) && !msipic_is_maskable(pic);

	/* 3.  A pin is busy for the time of an interrupt, not for seconds. */
	for (tries = 0;; tries++) {
		intr_call_on(oci, intr_move_detach_xcall, &im, NULL);
		if (!im.im_busy)
			break;
		if (tries == hz) {
			KASSERT(im.im_n == 1);
			idt_vec_free(idt_vec_ref(&nci->ci_idtvec),
			    im.im_src[0].ims_nvec);
			return EBUSY;
		}
		(void)kpause("intrdist", false, 1, NULL);
	}

	for (u_int i = 0; i < im.im_n; i++) {
		const struct intr_move_source * const ims = &im.im_src[i];

		isp = ims->ims_isp;
		DPRINTF(("%s from %s slot %d vec %d to %s slot %d vec %d\n",
		    isp->is_intrid, device_xname(oci->ci_dev),
		    ims->ims_oslot, isp->is_idtvec,
		    device_xname(nci->ci_dev), ims->ims_nslot,
		    ims->ims_nvec));
		for (ih = isp->is_handlers; ih != NULL; ih = ih->ih_next) {
			oci->ci_nintrhand--;
			nci->ci_nintrhand++;
			ih->ih_cpu = nci;
			ih->ih_slot = ims->ims_nslot;
		}
		intr_save_evcnt(isp, oci->ci_cpuid);
		intr_restore_evcnt(isp, nci->ci_cpuid);
		isp->is_active_cpu = nci->ci_cpuid;
	}

	/* 4. */
	intr_call_on(nci, intr_move_attach_xcall, &im, NULL);

	/* 5. */
	for (u_int i = 0; i < im.im_n; i++) {
		isp = im.im_src[i].ims_isp;
		if (isp->is_handlers == NULL)
			continue;
		(*pic->pic_addroute)(pic, nci, isp->is_pin, isp->is_idtvec,
		    isp->is_type);
	}

	/* 6. */
	intr_call_on(nci, intr_move_unmask_xcall, &im, NULL);

	return 0;
}

/*
 * Allocate slots and vectors for several messages of an MSI, whose
 * intrsources have been allocated.  Without room for all of them on one
 * CPU this fails, and the caller frees the intrsources.
 */
int
intr_allocate_msi_block(struct pic *pic, u_int count)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	struct intr_move im;
	char intrid[INTRIDBUF];
	int error;

	KASSERT(mutex_owned(&cpu_lock));
	KASSERT(pic->pic_type == PIC_MSI);
	KASSERT(powerof2(count));
	KASSERT(count > 1);
	KASSERT(count <= INTR_MOVE_MAX);

	memset(&im, 0, sizeof(im));
	im.im_n = count;
	for (u_int i = 0; i < count; i++) {
		struct intrsource * const isp = intr_get_io_intrsource(
		    intr_create_intrid(-1, pic, i, intrid, sizeof(intrid)));

		KASSERT(isp != NULL);
		isp->is_pic = pic;
		isp->is_pin = i;
		isp->is_type = IST_EDGE;
		isp->is_flags |= IS_MSIBLOCK;
		im.im_src[i].ims_isp = isp;
	}

	/* Like any other interrupt: on the primary, or else anywhere. */
	error = EBUSY;
	if (intr_cpu_ok(&cpu_info_primary)) {
		im.im_nci = &cpu_info_primary;
		error = intr_move_place(&im);
	}
	for (CPU_INFO_FOREACH(cii, ci)) {
		if (error == 0)
			break;
		if (!intr_cpu_ok(ci) || CPU_IS_PRIMARY(ci))
			continue;
		im.im_nci = ci;
		error = intr_move_place(&im);
	}
	if (error != 0)
		return error;

	for (u_int i = 0; i < count; i++)
		im.im_src[i].ims_isp->is_active_cpu = im.im_nci->ci_cpuid;
	intr_call_on(im.im_nci, intr_move_attach_xcall, &im, NULL);

	return 0;
}

/*
 * Free the slots and vectors of the messages of an MSI, if it has
 * several.  The handlers are gone.  The caller frees the intrsources.
 */
void
intr_free_msi_block(struct pic *pic)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;
	struct intr_move im;

	KASSERT(mutex_owned(&cpu_lock));

	memset(&im, 0, sizeof(im));
	for (CPU_INFO_FOREACH(cii, ci)) {
		im.im_oci = ci;
		intr_move_collect(&im, pic);
		if (im.im_n != 0)
			break;
	}
	if (im.im_n == 0)
		return;

	for (u_int i = 0; i < im.im_n; i++) {
		KASSERTMSG(im.im_src[i].ims_isp->is_handlers == NULL,
		    "%s released with a handler",
		    im.im_src[i].ims_isp->is_intrid);
	}
	intr_call_on(im.im_oci, intr_move_detach_xcall, &im, NULL);
	for (u_int i = 0; i < im.im_n; i++)
		im.im_src[i].ims_isp->is_flags &= ~IS_MSIBLOCK;
}

/*
 * Move the interrupts of devices away from a CPU, each to the CPU with
 * the fewest handlers or, if that has no room, to any.
 */
static void
intr_redistribute(struct cpu_info *oci)
{
	struct intrsource *isp;
	CPU_INFO_ITERATOR cii;
	struct cpu_info *nci, *ici;
	int slot;

	KASSERT(mutex_owned(&cpu_lock));
	KASSERT(!intr_cpu_ok(oci));

	for (slot = 0; slot < MAX_INTR_SOURCES; slot++) {
		isp = oci->ci_isources[slot];
		if (isp == NULL || isp->is_pic == NULL ||
		    !intr_is_movable(isp->is_pic))
			continue;
		if (isp->is_handlers == NULL &&
		    (isp->is_flags & IS_MSIBLOCK) == 0)
			continue;

		nci = NULL;
		for (CPU_INFO_FOREACH(cii, ici)) {
			if (!intr_cpu_ok(ici))
				continue;
			if (nci == NULL ||
			    nci->ci_nintrhand > ici->ci_nintrhand)
				nci = ici;
		}
		if (nci == NULL)
			return;
		if (intr_move(isp, oci, nci) == 0)
			continue;

		for (CPU_INFO_FOREACH(cii, ici)) {
			if (intr_cpu_ok(ici) && ici != nci &&
			    intr_move(isp, oci, ici) == 0)
				break;
		}
	}
}

void
cpu_intr_redistribute(void)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;

	KASSERT(mutex_owned(&cpu_lock));
	KASSERT(mp_online);

	/* Direct interrupts away from shielded CPUs. */
	for (CPU_INFO_FOREACH(cii, ci)) {
		if ((SPC_FLAGS(&ci->ci_schedstate) & SPCF_NOINTR) == 0) {
			continue;
		}
		intr_redistribute(ci);
	}

	/* XXX should now re-balance */
}

u_int
cpu_intr_count(struct cpu_info *ci)
{

	KASSERT(ci->ci_nintrhand >= 0);

	return ci->ci_nintrhand;
}

/*
 * Whether a source moves by its own: not if it is one of several
 * messages of an MSI, and not the first that has a handler.
 */
static bool
intr_leads(const struct intrsource *isp)
{
	const struct cpu_info * const ci = isp->is_handlers->ih_cpu;
	int slot;

	if ((isp->is_flags & IS_MSIBLOCK) == 0)
		return true;

	for (slot = 0; slot < MAX_INTR_SOURCES; slot++) {
		const struct intrsource * const q = ci->ci_isources[slot];

		if (q != NULL && q->is_pic == isp->is_pic &&
		    q->is_pin < isp->is_pin && q->is_handlers != NULL)
			return false;
	}
	return true;
}

static int
intr_set_affinity(struct intrsource *isp, const kcpuset_t *cpuset)
{
	struct cpu_info *oldci, *newci;
	u_int cpu_idx;

	KASSERT(mutex_owned(&cpu_lock));

	/* XXX
	 * logical destination mode is not supported, use lowest index cpu.
	 */
	cpu_idx = kcpuset_ffs(cpuset) - 1;
	newci = cpu_lookup(cpu_idx);
	if (newci == NULL) {
		DPRINTF(("invalid cpu index: %u\n", cpu_idx));
		return EINVAL;
	}
	if (!intr_cpu_ok(newci)) {
		DPRINTF(("no interrupts for the cpu. index:%u\n", cpu_idx));
		return EINVAL;
	}

	KASSERTMSG(isp->is_handlers != NULL,
	    "Don't set affinity for the device which is not established.");

	oldci = isp->is_handlers->ih_cpu;
	if (newci == oldci) /* nothing to do */
		return 0;

	if (!intr_leads(isp)) {
		DPRINTF(("%s moves with the first message only\n",
		    isp->is_intrid));
		return ENOTSUP;
	}

	return intr_move(isp, oldci, newci);
}

static bool
intr_is_affinity_intrsource(struct intrsource *isp, const kcpuset_t *cpuset)
{
	struct cpu_info *ci;

	KASSERT(mutex_owned(&cpu_lock));

	/*
	 * The device is already pci_intr_alloc'ed, however it is not
	 * established yet.
	 */
	if (isp->is_handlers == NULL)
		return false;

	ci = isp->is_handlers->ih_cpu;
	KASSERT(ci != NULL);

	return kcpuset_isset(cpuset, cpu_index(ci));
}

static struct intrhand *
intr_get_handler(const char *intrid)
{
	struct intrsource *isp;

	KASSERT(mutex_owned(&cpu_lock));

	isp = intr_get_io_intrsource(intrid);
	if (isp == NULL)
		return NULL;

	return isp->is_handlers;
}

uint64_t
x86_intr_get_count(const char *intrid, u_int cpu_idx)
{
	struct cpu_info *ci;
	struct intrsource *isp;
	struct intrhand *ih;
	struct percpu_evcnt pep;
	cpuid_t cpuid;
	int i, slot;
	uint64_t count = 0;

	KASSERT(mutex_owned(&cpu_lock));
	ci = cpu_lookup(cpu_idx);
	cpuid = ci->ci_cpuid;

	ih = intr_get_handler(intrid);
	if (ih == NULL) {
		count = 0;
		goto out;
	}
	slot = ih->ih_slot;
	isp = ih->ih_cpu->ci_isources[slot];

	for (i = 0; i < ncpu; i++) {
		pep = isp->is_saved_evcnt[i];
		if (cpuid == pep.cpuid) {
			if (isp->is_active_cpu == pep.cpuid) {
				count = isp->is_evcnt.ev_count;
				goto out;
			} else {
				count = pep.count;
				goto out;
			}
		}
	}

 out:
	return count;
}

void
x86_intr_get_assigned(const char *intrid, kcpuset_t *cpuset)
{
	struct cpu_info *ci;
	struct intrhand *ih;

	KASSERT(mutex_owned(&cpu_lock));
	kcpuset_zero(cpuset);

	ih = intr_get_handler(intrid);
	if (ih == NULL)
		return;

	ci = ih->ih_cpu;
	kcpuset_set(cpuset, cpu_index(ci));
}

void
x86_intr_get_devname(const char *intrid, char *buf, size_t len)
{
	struct intrsource *isp;
	struct intrhand *ih;
	int slot;

	KASSERT(mutex_owned(&cpu_lock));

	ih = intr_get_handler(intrid);
	if (ih == NULL) {
		buf[0] = '\0';
		return;
	}
	slot = ih->ih_slot;
	isp = ih->ih_cpu->ci_isources[slot];
	strlcpy(buf, isp->is_xname, len);

}

/*
 * MI interface for subr_interrupt.c
 */
uint64_t
interrupt_get_count(const char *intrid, u_int cpu_idx)
{
	struct intrsource *isp;
	uint64_t count = 0;

	mutex_enter(&cpu_lock);
	isp = intr_get_io_intrsource(intrid);
	if (isp != NULL)
		count = isp->is_pic->pic_intr_get_count(intrid, cpu_idx);
	mutex_exit(&cpu_lock);
	return count;
}

/*
 * MI interface for subr_interrupt.c
 */
void
interrupt_get_assigned(const char *intrid, kcpuset_t *cpuset)
{
	struct intrsource *isp;

	mutex_enter(&cpu_lock);
	isp = intr_get_io_intrsource(intrid);
	if (isp != NULL)
		isp->is_pic->pic_intr_get_assigned(intrid, cpuset);
	mutex_exit(&cpu_lock);
}

/*
 * MI interface for subr_interrupt.c
 */
void
interrupt_get_available(kcpuset_t *cpuset)
{
	CPU_INFO_ITERATOR cii;
	struct cpu_info *ci;

	kcpuset_zero(cpuset);

	mutex_enter(&cpu_lock);
	for (CPU_INFO_FOREACH(cii, ci)) {
		if (intr_cpu_ok(ci)) {
			kcpuset_set(cpuset, cpu_index(ci));
		}
	}
	mutex_exit(&cpu_lock);
}

/*
 * MI interface for subr_interrupt.c
 */
void
interrupt_get_devname(const char *intrid, char *buf, size_t len)
{
	struct intrsource *isp;

	mutex_enter(&cpu_lock);
	isp = intr_get_io_intrsource(intrid);
	if (isp != NULL) {
		if (isp->is_pic->pic_intr_get_devname == NULL) {
			printf("NULL get_devname intrid %s pic %s\n",
			    intrid, isp->is_pic->pic_name);
		} else {
			isp->is_pic->pic_intr_get_devname(intrid, buf, len);
		}
	}
	mutex_exit(&cpu_lock);
}

static int
intr_distribute_locked(struct intrhand *ih, const kcpuset_t *newset,
    kcpuset_t *oldset)
{
	struct intrsource *isp;

	KASSERT(mutex_owned(&cpu_lock));

	if (ih == NULL)
		return EINVAL;

	if (oldset != NULL)
		kcpuset_set(oldset, cpu_index(ih->ih_cpu));

	if (!intr_is_movable(ih->ih_pic)) {
		DPRINTF(("%s does not support set_affinity\n",
		    ih->ih_pic->pic_name));
		return ENOTSUP;
	}

	isp = ih->ih_cpu->ci_isources[ih->ih_slot];
	KASSERT(isp != NULL);

	return intr_set_affinity(isp, newset);
}

/*
 * MI interface for subr_interrupt.c
 */
int
interrupt_distribute(void *cookie, const kcpuset_t *newset, kcpuset_t *oldset)
{
	int error;
	struct intrhand *ih = cookie;

	mutex_enter(&cpu_lock);
	error = intr_distribute_locked(ih, newset, oldset);
	mutex_exit(&cpu_lock);

	return error;
}

/*
 * MI interface for subr_interrupt.c
 */
int
interrupt_distribute_handler(const char *intrid, const kcpuset_t *newset,
    kcpuset_t *oldset)
{
	int error;
	struct intrhand *ih;

	mutex_enter(&cpu_lock);

	ih = intr_get_handler(intrid);
	if (ih == NULL) {
		error = ENOENT;
		goto out;
	}
	error = intr_distribute_locked(ih, newset, oldset);

 out:
	mutex_exit(&cpu_lock);
	return error;
}

/*
 * MI interface for subr_interrupt.c
 */
struct intrids_handler *
interrupt_construct_intrids(const kcpuset_t *cpuset)
{
	struct intrsource *isp;
	struct intrids_handler *ii_handler;
	intrid_t *ids;
	int i, count;

	if (kcpuset_iszero(cpuset))
		return 0;

	/*
	 * Count the number of interrupts which affinity to any cpu of
	 * "cpuset".
	 */
	count = 0;
	mutex_enter(&cpu_lock);
	SIMPLEQ_FOREACH(isp, &io_interrupt_sources, is_list) {
		if (intr_is_affinity_intrsource(isp, cpuset))
			count++;
	}
	mutex_exit(&cpu_lock);

	ii_handler = kmem_zalloc(sizeof(int) + sizeof(intrid_t) * count,
	    KM_SLEEP);
	if (ii_handler == NULL)
		return NULL;
	ii_handler->iih_nids = count;
	if (count == 0)
		return ii_handler;

	ids = ii_handler->iih_intrids;
	i = 0;
	mutex_enter(&cpu_lock);
	SIMPLEQ_FOREACH(isp, &io_interrupt_sources, is_list) {
		/* Ignore devices attached after counting "count". */
		if (i >= count) {
			DPRINTF(("New devices are attached after counting.\n"));
			break;
		}

		if (!intr_is_affinity_intrsource(isp, cpuset))
			continue;

		strncpy(ids[i], isp->is_intrid, sizeof(intrid_t));
		i++;
	}
	mutex_exit(&cpu_lock);

	return ii_handler;
}

/*
 * MI interface for subr_interrupt.c
 */
void
interrupt_destruct_intrids(struct intrids_handler *ii_handler)
{
	size_t iih_size;

	if (ii_handler == NULL)
		return;

	iih_size = sizeof(int) + sizeof(intrid_t) * ii_handler->iih_nids;
	kmem_free(ii_handler, iih_size);
}
