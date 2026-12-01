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

#ifndef _LINUX_DEVCOREDUMP_H_
#define _LINUX_DEVCOREDUMP_H_

#include <sys/types.h>

#include <linux/types.h>
#include <linux/mm.h>
#include <linux/gfp.h>
#include <linux/slab.h>

/*
 * Device core dumps: a driver hands over a description of a crashed
 * device, which Linux shows in sysfs (devcoredump) until read.  There is
 * no sysfs here, so -- as in Linux without CONFIG_DEV_COREDUMP -- the
 * dump is freed at once.
 */
struct device;
struct module;

static inline void
dev_coredumpv(struct device *dev, void *data, size_t datalen, gfp_t gfp)
{
	(void)dev; (void)datalen; (void)gfp;
	kvfree(data);
}

static inline void
dev_coredumpm(struct device *dev, struct module *owner, void *data,
    size_t datalen, gfp_t gfp,
    ssize_t (*read)(char *, loff_t, size_t, void *, size_t),
    void (*free)(void *))
{
	(void)dev; (void)owner; (void)datalen; (void)gfp; (void)read;
	(*free)(data);
}

#endif	/* _LINUX_DEVCOREDUMP_H_ */
