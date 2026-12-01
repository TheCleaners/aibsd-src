/*	$NetBSD: seq_file.h,v 1.5 2021/12/19 12:30:05 riastradh Exp $	*/

/*-
 * Copyright (c) 2013 The NetBSD Foundation, Inc.
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Taylor R. Campbell.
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

#ifndef _LINUX_SEQ_FILE_H_
#define _LINUX_SEQ_FILE_H_

#include <linux/capability.h>
#include <linux/string.h>
#include <linux/string_helpers.h>

/*
 * seq_file is how Linux writes debugfs and procfs files, which NetBSD
 * does not have: the structure exists for code that is compiled but
 * never handed one, and output goes nowhere.
 */
struct seq_file {
	void	*private;
};

static inline void
seq_puts(struct seq_file *m, const char *s)
{
	(void)m; (void)s;
}

static inline void
seq_putc(struct seq_file *m, char c)
{
	(void)m; (void)c;
}

static inline void
seq_write(struct seq_file *m, const void *data, size_t len)
{
	(void)m; (void)data; (void)len;
}

static inline void __printflike(2, 3)
seq_printf(struct seq_file *m, const char *fmt, ...)
{
	(void)m; (void)fmt;
}

/*
 * A debugfs file showing name##_show's output.  With no debugfs, the
 * file operations exist only to be passed to debugfs_create_file, and
 * keep name##_show referenced.
 */
#define	DEFINE_SHOW_ATTRIBUTE(name)					      \
static int (*const name##_show_fn)(struct seq_file *, void *) __unused =      \
    name##_show;							      \
static const struct file_operations name##_fops __unused = {}

#endif  /* _LINUX_SEQ_FILE_H_ */
