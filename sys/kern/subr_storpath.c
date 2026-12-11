/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Storage reached over paths: the state, the counts and the log line of
 * path events, shared by every kind of storage (see <sys/storpath.h>).
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/storpath.h>

void
storpath_init(struct storpath *sp, const char *what, u_int up, u_int hold)
{

	memset(sp, 0, sizeof(*sp));
	sp->sp_what = what;
	sp->sp_up = up;
	sp->sp_hold = hold;
}

void
storpath_lost(struct storpath *sp, const char *path)
{

	KASSERT(sp->sp_up > 0);
	sp->sp_nlost++;
	if (--sp->sp_up > 0) {
		printf("%s: path %s lost, %u left\n", sp->sp_what, path,
		    sp->sp_up);
		return;
	}
	sp->sp_lost_at = time_uptime;
	if (sp->sp_hold == 0)
		printf("%s: path %s lost, no path left; holding I/O until "
		    "one returns\n", sp->sp_what, path);
	else
		printf("%s: path %s lost, no path left; holding I/O for "
		    "%u s\n", sp->sp_what, path, sp->sp_hold);
}

void
storpath_regained(struct storpath *sp, const char *path, const char *how)
{
	const bool was_down = sp->sp_up == 0;

	sp->sp_up++;
	sp->sp_nregained++;
	if (was_down)
		printf("%s: path %s regained after %jd s, %s (%ju "
		    "regained)\n", sp->sp_what, path,
		    (intmax_t)(time_uptime - sp->sp_lost_at), how,
		    (uintmax_t)sp->sp_nregained);
	else
		printf("%s: path %s regained, %s (%u up)\n", sp->sp_what,
		    path, how, sp->sp_up);
}

void
storpath_refused(struct storpath *sp, const char *path, const char *why)
{

	sp->sp_nrefused++;
	printf("%s: path %s not taken back: %s\n", sp->sp_what, path, why);
}

/* Has the target been without a path for longer than it may hold?  */
bool
storpath_held_too_long(const struct storpath *sp)
{

	return sp->sp_up == 0 && sp->sp_hold != 0 &&
	    time_uptime - sp->sp_lost_at > (time_t)sp->sp_hold;
}
