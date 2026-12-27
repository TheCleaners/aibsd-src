/*	$NetBSD$	*/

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

#ifndef _INCLUDE_LINUX_WRITEBACK_H_
#define _INCLUDE_LINUX_WRITEBACK_H_

/*
 * Writing out a mapping's dirty pages.  The mappings here are shmem
 * objects, whose pages the page daemon writes to swap once they are no
 * longer wired; a driver's request to write some out now (i915's
 * shrinker) finds none to hand back, and the pages go when the page
 * daemon takes them, as on Linux when shmem defers the write
 * (AOP_WRITEPAGE_ACTIVATE).
 */

#include <linux/fs.h>
#include <linux/mm.h>

enum writeback_sync_modes {
	WB_SYNC_NONE,
	WB_SYNC_ALL,
};

struct writeback_control {
	long			nr_to_write;	/* pages, decremented */
	long			pages_skipped;
	loff_t			range_start;
	loff_t			range_end;	/* inclusive */
	enum writeback_sync_modes sync_mode;
};

/*
 * The next folio to write, locked, after folio (NULL: the first); NULL
 * when done, with *error the first error of the walk.
 */
static inline struct folio *
writeback_iter(struct address_space *mapping, struct writeback_control *wbc,
    struct folio *folio, int *error)
{
	(void)mapping; (void)wbc; (void)folio; (void)error;
	return NULL;
}

/* Keep a folio dirty that writeback_iter handed out and was not written.  */
static inline bool
folio_redirty_for_writepage(struct writeback_control *wbc,
    struct folio *folio)
{
	wbc->pages_skipped++;
	return folio_mark_dirty(folio);
}

#endif	/* _INCLUDE_LINUX_WRITEBACK_H_ */
