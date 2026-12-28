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
 * Linux sysctl tables on NetBSD's sysctl tree.  A table registered at
 * "a/b" gets nodes hw.linux.a.b.<procname>, integers.  Reading one
 * reads the entry's data; writing one hands the new value, as text, to
 * the entry's handler (Linux's interface: the handlers check and store
 * it), so a handler's bounds hold here too.
 */

#include <sys/cdefs.h>
__KERNEL_RCSID(0, "$NetBSD$");

#include <sys/param.h>
#include <sys/types.h>
#include <sys/errno.h>
#include <sys/kmem.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#include <linux/kernel.h>
#include <linux/limits.h>
#include <linux/slab.h>
#include <linux/sysctl.h>

const int linux_sysctl_vals[] = { 0, 1, 2, INT_MAX };

struct ctl_table_header {
	struct sysctllog	*log;
};

/*
 * The integer of handler text at buf (len bytes): decimal, optionally
 * signed, then optional white space.
 */
static int
linux_sysctl_parse_int(const char *buf, size_t len, int *vp)
{
	char tmp[24], *end;
	long long v;

	if (len == 0 || len >= sizeof(tmp))
		return -EINVAL;
	memcpy(tmp, buf, len);
	tmp[len] = '\0';
	v = strtoll(tmp, &end, 10);
	if (end == tmp)
		return -EINVAL;
	while (*end == ' ' || *end == '\t' || *end == '\n')
		end++;
	if (*end != '\0' || v < INT_MIN || v > INT_MAX)
		return -EINVAL;
	*vp = (int)v;
	return 0;
}

static int
linux_dointvec(const struct ctl_table *table, int write, void *buffer,
    size_t *lenp, loff_t *ppos, const int *min, const int *max)
{
	char tmp[24];
	size_t n;
	int v, error;

	if (table->data == NULL || table->maxlen != sizeof(int))
		return -EINVAL;
	if (write) {
		if (*ppos != 0)
			return -EINVAL;
		if ((error = linux_sysctl_parse_int(buffer, *lenp, &v)) != 0)
			return error;
		if ((min != NULL && v < *min) || (max != NULL && v > *max))
			return -EINVAL;
		WRITE_ONCE(*(int *)table->data, v);
		*ppos += *lenp;
		return 0;
	}
	n = snprintf(tmp, sizeof(tmp), "%d\n", READ_ONCE(*(int *)table->data));
	if (*ppos >= (loff_t)n) {
		*lenp = 0;
		return 0;
	}
	n = MIN(n - *ppos, *lenp);
	memcpy(buffer, tmp + *ppos, n);
	*lenp = n;
	*ppos += n;
	return 0;
}

int
proc_dointvec(const struct ctl_table *table, int write, void *buffer,
    size_t *lenp, loff_t *ppos)
{

	return linux_dointvec(table, write, buffer, lenp, ppos, NULL, NULL);
}

int
proc_dointvec_minmax(const struct ctl_table *table, int write, void *buffer,
    size_t *lenp, loff_t *ppos)
{

	return linux_dointvec(table, write, buffer, lenp, ppos,
	    table->extra1, table->extra2);
}

static int
linux_sysctl_helper(SYSCTLFN_ARGS)
{
	struct sysctlnode node = *rnode;
	const struct ctl_table *table = rnode->sysctl_data;
	char buf[24];
	size_t len;
	loff_t pos = 0;
	int v, error;

	v = READ_ONCE(*(int *)table->data);
	node.sysctl_data = &v;
	error = sysctl_lookup(SYSCTLFN_CALL(&node));
	if (error || newp == NULL)
		return error;
	len = snprintf(buf, sizeof(buf), "%d", v);
	return -(*table->proc_handler)(table, 1, buf, &len, &pos);
}

struct ctl_table_header *
register_sysctl_sz(const char *path, const struct ctl_table *table, size_t n)
{
	struct ctl_table_header *h;
	const struct sysctlnode *node = NULL;
	char name[SYSCTL_NAMELEN];
	const char *p, *q;
	size_t i, len;
	int error;

	for (i = 0; i < n; i++) {
		if (table[i].maxlen != sizeof(int) ||
		    table[i].data == NULL || table[i].proc_handler == NULL)
			return NULL;	/* integers only */
	}

	h = kzalloc(sizeof(*h), GFP_KERNEL);
	if (h == NULL)
		return NULL;
	error = sysctl_createv(&h->log, 0, NULL, &node, CTLFLAG_PERMANENT,
	    CTLTYPE_NODE, "hw", NULL, NULL, 0, NULL, 0, CTL_HW, CTL_EOL);
	if (error == 0) {
		error = sysctl_createv(&h->log, 0, &node, &node, 0,
		    CTLTYPE_NODE, "linux",
		    SYSCTL_DESCR("Linux drivers' sysctl tables"),
		    NULL, 0, NULL, 0, CTL_CREATE, CTL_EOL);
	}
	for (p = path; error == 0 && *p != '\0'; p = q) {
		q = strchr(p, '/');
		len = q == NULL ? strlen(p) : (size_t)(q - p);
		q = q == NULL ? p + len : q + 1;
		if (len == 0)
			continue;
		if (len >= sizeof(name)) {
			error = ENAMETOOLONG;
			break;
		}
		memcpy(name, p, len);
		name[len] = '\0';
		error = sysctl_createv(&h->log, 0, &node, &node, 0,
		    CTLTYPE_NODE, name, NULL, NULL, 0, NULL, 0,
		    CTL_CREATE, CTL_EOL);
	}
	for (i = 0; error == 0 && i < n; i++) {
		error = sysctl_createv(&h->log, 0, &node, NULL,
		    (table[i].mode & 0222) ? CTLFLAG_READWRITE : 0,
		    CTLTYPE_INT, table[i].procname, NULL,
		    linux_sysctl_helper, 0, __UNCONST(&table[i]), 0,
		    CTL_CREATE, CTL_EOL);
	}
	if (error) {
		printf("linux sysctl %s: error %d\n", path, error);
		sysctl_teardown(&h->log);
		kfree(h);
		return NULL;
	}
	return h;
}

void
unregister_sysctl_table(struct ctl_table_header *h)
{

	if (h == NULL)
		return;
	sysctl_teardown(&h->log);
	kfree(h);
}
