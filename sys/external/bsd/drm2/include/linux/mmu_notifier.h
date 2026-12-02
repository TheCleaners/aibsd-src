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

#ifndef _LINUX_MMU_NOTIFIER_H_
#define _LINUX_MMU_NOTIFIER_H_

/*
 * MMU notifiers: telling a driver when a process's mappings change, for
 * buffers on process memory (userptr).  Not supported yet (plan, core
 * change 3): none are ever registered, so there is nothing to wait for.
 */
struct mm_struct;
struct mmu_notifier_ops;
struct mmu_interval_notifier_ops;
struct mmu_notifier_range;

/*
 * The types, which drivers embed; registering a notifier needs core
 * change 3 (see the Backlog), and nothing here does.
 */
struct mmu_notifier {
	const struct mmu_notifier_ops	*ops;
	struct mm_struct		*mm;
};

struct mmu_interval_notifier {
	const struct mmu_interval_notifier_ops	*ops;
	struct mm_struct		*mm;
	unsigned long			invalidate_seq;
};
struct vmspace;

static inline void
mmu_notifier_synchronize(void)
{
}

#endif	/* _LINUX_MMU_NOTIFIER_H_ */
