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

#include <sys/cdefs.h>

#include <sys/param.h>
#include <sys/systm.h>

#include <linux/static_init_netbsd.h>

/*
 * Run the init functions of a module's linux_static_init link set,
 * once per entry; see <linux/static_init_netbsd.h>.
 */
void
linux_static_init_run(const void *const *start, const void *const *end)
{
	const void *const *p;

	for (p = start; p < end; p++) {
		const struct linux_static_init *lsi = *p;

		if (*lsi->lsi_done)
			continue;
		(*lsi->lsi_init)(lsi->lsi_obj);
		*lsi->lsi_done = true;
	}
}

/* Undo, in reverse order.  */
void
linux_static_fini_run(const void *const *start, const void *const *end)
{
	const void *const *p;

	for (p = end; p-- > start;) {
		const struct linux_static_init *lsi = *p;

		if (!*lsi->lsi_done)
			continue;
		(*lsi->lsi_fini)(lsi->lsi_obj);
		*lsi->lsi_done = false;
	}
}
