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

#ifndef _LINUX_HMM_H_
#define _LINUX_HMM_H_

#include <linux/mm.h>

/*
 * HMM (heterogeneous memory management): giving a device the memory of a
 * process as the process has it.  hmm_range_fault brings in the pages of a
 * range that an interval notifier watches (<linux/mmu_notifier.h>).  Unlike in
 * Linux they are pinned, until the notifier is called for them: the driver
 * sees no difference.  There is no memory of devices with struct pages, and no
 * looking at what is there without bringing it in.
 */
#define	HMM_PFN_VALID		(1UL << (BITS_PER_LONG - 1))
#define	HMM_PFN_WRITE		(1UL << (BITS_PER_LONG - 2))
#define	HMM_PFN_ERROR		(1UL << (BITS_PER_LONG - 3))
#define	HMM_PFN_FLAGS		(HMM_PFN_VALID | HMM_PFN_WRITE | HMM_PFN_ERROR)

/* What to do, in default_flags and hmm_pfns.  */
#define	HMM_PFN_REQ_FAULT	HMM_PFN_VALID
#define	HMM_PFN_REQ_WRITE	HMM_PFN_WRITE

struct mmu_interval_notifier;

struct hmm_range {
	struct mmu_interval_notifier	*notifier;
	unsigned long			notifier_seq;
	unsigned long			start;
	unsigned long			end;
	unsigned long			*hmm_pfns;
	unsigned long			default_flags;
	unsigned long			pfn_flags_mask;
	void				*dev_private_owner;
};

#define	hmm_range_fault		linux_hmm_range_fault

int	hmm_range_fault(struct hmm_range *);

static inline struct page *
hmm_pfn_to_page(unsigned long hmm_pfn)
{
	return pfn_to_page(hmm_pfn & ~HMM_PFN_FLAGS);
}

#endif	/* _LINUX_HMM_H_ */
