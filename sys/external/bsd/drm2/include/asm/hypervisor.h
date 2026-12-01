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

#ifndef _ASM_HYPERVISOR_H_
#define _ASM_HYPERVISOR_H_

#if defined(__i386__) || defined(__x86_64__)
#include <machine/cpu.h>

#include <asm/cpufeature.h>

/* Which hypervisor the kernel runs under (NetBSD's vm_guest).  */
enum x86_hypervisor_type {
	X86_HYPER_NATIVE = 0,
	X86_HYPER_VMWARE,
	X86_HYPER_MS_HYPERV,
	X86_HYPER_XEN_PV,
	X86_HYPER_XEN_HVM,
	X86_HYPER_KVM,
};

static inline bool
hypervisor_is_type(enum x86_hypervisor_type type)
{
	switch (type) {
	case X86_HYPER_NATIVE:	return vm_guest == VM_GUEST_NO;
	case X86_HYPER_VMWARE:	return vm_guest == VM_GUEST_VMWARE;
	case X86_HYPER_MS_HYPERV: return vm_guest == VM_GUEST_HV;
	case X86_HYPER_XEN_PV:	return vm_guest == VM_GUEST_XENPV;
	case X86_HYPER_XEN_HVM:	return vm_guest == VM_GUEST_XENHVM ||
				    vm_guest == VM_GUEST_XENPVHVM;
	case X86_HYPER_KVM:	return vm_guest == VM_GUEST_KVM;
	default:		return false;
	}
}
#endif

#endif	/* _ASM_HYPERVISOR_H_ */
