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

#ifndef _INCLUDE_LINUX_SYSCTL_H_
#define _INCLUDE_LINUX_SYSCTL_H_

/*
 * Linux's sysctl tables (/proc/sys) as NetBSD sysctl nodes: a table
 * registered at "dev/i915" appears as hw.linux.dev.i915.<procname>.
 * Integer entries only; a write goes through the entry's handler, as
 * Linux's do (linux_sysctl.c).
 */

#include <sys/types.h>

#include <linux/types.h>

struct ctl_table;
struct ctl_table_header;

typedef int proc_handler(const struct ctl_table *, int, void *, size_t *,
    loff_t *);

struct ctl_table {
	const char	*procname;
	void		*data;
	int		maxlen;
	umode_t		mode;
	proc_handler	*proc_handler;
	void		*extra1;	/* proc_dointvec_minmax: min */
	void		*extra2;	/* proc_dointvec_minmax: max */
};

/* Shared bounds for extra1 and extra2.  */
extern const int linux_sysctl_vals[];
#define	SYSCTL_ZERO	((void *)&linux_sysctl_vals[0])
#define	SYSCTL_ONE	((void *)&linux_sysctl_vals[1])
#define	SYSCTL_TWO	((void *)&linux_sysctl_vals[2])
#define	SYSCTL_INT_MAX	((void *)&linux_sysctl_vals[3])

#define	proc_dointvec_minmax	linux_proc_dointvec_minmax
#define	proc_dointvec		linux_proc_dointvec
#define	register_sysctl_sz	linux_register_sysctl_sz
#define	unregister_sysctl_table	linux_unregister_sysctl_table

int	proc_dointvec_minmax(const struct ctl_table *, int, void *, size_t *,
	    loff_t *);
int	proc_dointvec(const struct ctl_table *, int, void *, size_t *,
	    loff_t *);
struct ctl_table_header *
	register_sysctl_sz(const char *, const struct ctl_table *, size_t);
void	unregister_sysctl_table(struct ctl_table_header *);

#define	register_sysctl(path, table)					      \
	register_sysctl_sz((path), (table), ARRAY_SIZE(table))

#endif	/* _INCLUDE_LINUX_SYSCTL_H_ */
