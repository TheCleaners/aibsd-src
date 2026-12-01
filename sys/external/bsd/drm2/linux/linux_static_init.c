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

#include <linux/init.h>
#include <linux/static_init_netbsd.h>

/*
 * Run the init functions of a module's linux_static_init link set,
 * once per entry; see <linux/static_init_netbsd.h>.
 */
/* What anchor entries point to (<linux/static_init_netbsd.h>).  */
const char linux_link_set_anchor[1];

void
linux_static_init_run(const void *const *start, const void *const *end)
{
	const void *const *p;

	for (p = start; p < end; p++) {
		const struct linux_static_init *lsi = *p;

		if (*p == linux_link_set_anchor)
			continue;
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

		if (*p == linux_link_set_anchor)
			continue;
		if (!*lsi->lsi_done)
			continue;
		(*lsi->lsi_fini)(lsi->lsi_obj);
		*lsi->lsi_done = false;
	}
}

/* Every entry if modname is NULL, else only that module's.  */
static bool
initcall_match(const struct linux_initcall *li, const char *modname)
{

	return modname == NULL || strcmp(li->li_modname, modname) == 0;
}

/*
 * Run the init calls of module modname (NULL: all in the set), by level, then in link order;
 * see <linux/init.h>.  On failure, undo what ran and return the error
 * as a NetBSD (positive) errno.
 */
int
linux_initcalls_run(const char *modname, const void *const *start,
    const void *const *end)
{
	const void *const *p;
	int level, error;

	for (p = start; p < end; p++) {
		const struct linux_initcall *li = *p;

		if (*p == linux_link_set_anchor)
			continue;
		if (li->li_init != NULL && initcall_match(li, modname))
			li->li_unit->liu_has_init = true;
	}

	for (level = 0; level < LINUX_INITCALL_NLEVELS; level++) {
		for (p = start; p < end; p++) {
			const struct linux_initcall *li = *p;

			if (*p == linux_link_set_anchor)
				continue;
			if (li->li_init == NULL || li->li_level != level ||
			    !initcall_match(li, modname) ||
			    *li->li_ran)
				continue;
			error = (*li->li_init)();
			if (error) {
				printf("%s: %s failed: %d\n",
				    li->li_modname, li->li_name, error);
				/*
				 * As in Linux, a failed init cleans up
				 * after itself: its unit's exit must not
				 * run.
				 */
				li->li_unit->liu_failed = true;
				linux_exitcalls_run(modname, start, end);
				return error < 0 ? -error : error;
			}
			*li->li_ran = true;
			li->li_unit->liu_ran = true;
		}
	}
	return 0;
}

/*
 * Run the exit calls of module modname (NULL: all), in reverse link order: each
 * only if its translation unit had no init calls, or they ran and none
 * failed.  Then forget, so the module can be loaded again.
 */
void
linux_exitcalls_run(const char *modname, const void *const *start,
    const void *const *end)
{
	const void *const *p;

	for (p = end; p-- > start;) {
		const struct linux_initcall *li = *p;
		const struct linux_initcall_unit *u;

		if (*p == linux_link_set_anchor)
			continue;
		u = li->li_unit;
		if (li->li_exit == NULL || !initcall_match(li, modname))
			continue;
		if (u->liu_has_init && (!u->liu_ran || u->liu_failed))
			continue;
		(*li->li_exit)();
	}
	for (p = start; p < end; p++) {
		const struct linux_initcall *li = *p;

		if (*p == linux_link_set_anchor)
			continue;
		if (!initcall_match(li, modname))
			continue;
		*li->li_ran = false;
		li->li_unit->liu_has_init = false;
		li->li_unit->liu_ran = false;
		li->li_unit->liu_failed = false;
	}
}
