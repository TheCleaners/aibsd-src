/*	$NetBSD: device.h,v 1.17 2022/07/29 23:50:44 riastradh Exp $	*/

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

#ifndef _LINUX_DEVICE_H_
#define _LINUX_DEVICE_H_

#include <sys/types.h>
#include <sys/device.h>
#include <sys/systm.h>

#include <linux/hrtimer.h>
#include <linux/ratelimit.h>

/* Linux's <linux/device.h> pulls these in; DRM headers rely on it.  */
#include <linux/atomic.h>
#include <linux/cleanup.h>
#include <linux/gfp.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/pm.h>
#include <linux/module.h>

/*
 * Linux code gets these through device.h's long include chains (e.g.
 * kobject.h, bitmap.h); ours are short.
 */
#include <linux/seq_file.h>
#include <linux/string.h>

#define	dev_crit(DEV, FMT, ...)	do {					      \
	if (DEV)							      \
		aprint_error_dev((DEV), "critical: " FMT, ##__VA_ARGS__);     \
	else								      \
		aprint_error("critical: " FMT, ##__VA_ARGS__);		      \
} while (0)

#define	dev_err(DEV, FMT, ...)	do {					      \
	if (DEV)							      \
		aprint_error_dev((DEV), "error: " FMT, ##__VA_ARGS__);	      \
	else								      \
		aprint_error("error: " FMT, ##__VA_ARGS__);		      \
} while (0)


#define	dev_warn(DEV, FMT, ...)	do {					      \
	if (DEV)							      \
		aprint_normal_dev((DEV), "warn: " FMT, ##__VA_ARGS__);	      \
	else								      \
		aprint_normal("warn: " FMT, ##__VA_ARGS__);		      \
} while (0)
#define	dev_WARN	dev_warn

#define	dev_notice(DEV, FMT, ...)	do {				      \
	if (DEV)							      \
		aprint_normal_dev((DEV), "notice: " FMT, ##__VA_ARGS__);      \
	else								      \
		aprint_normal("notice: " FMT, ##__VA_ARGS__);		      \
} while (0)

#define	dev_info(DEV, FMT, ...)	do {					      \
	if (DEV)							      \
		aprint_normal_dev((DEV), FMT, ##__VA_ARGS__);		      \
	else								      \
		aprint_normal(FMT, ##__VA_ARGS__);			      \
} while (0)

#define	dev_dbg(DEV, FMT, ...)	do {					      \
	if (DEV)							      \
		aprint_debug_dev((DEV), "debug: " FMT, ##__VA_ARGS__);	      \
	else								      \
		aprint_debug("debug: " FMT, ##__VA_ARGS__);		      \
} while (0)

#define	dev_name	device_xname
#define	get_device(x)	(x)

#define	DPM_FLAG_NEVER_SKIP	0

#define	dev_warn_ratelimited	dev_warn

static inline void
dev_pm_set_driver_flags(struct device *dev, uint32_t flags)
{
}

/* Print at most once per call site.  */
#define	__dev_once(PRINT, DEV, FMT, ...)	do {			      \
	static bool __dev_once_done;					      \
	if (!__dev_once_done) {						      \
		__dev_once_done = true;					      \
		PRINT(DEV, FMT, ##__VA_ARGS__);				      \
	}								      \
} while (0)
#define	dev_err_once(DEV, FMT, ...)	__dev_once(dev_err, DEV, FMT, ##__VA_ARGS__)
#define	dev_warn_once(DEV, FMT, ...)	__dev_once(dev_warn, DEV, FMT, ##__VA_ARGS__)
#define	dev_info_once(DEV, FMT, ...)	__dev_once(dev_info, DEV, FMT, ##__VA_ARGS__)

/* Name of the driver bound to DEV, e.g. for log prefixes.  */
static inline const char *
dev_driver_string(const struct device *dev)
{
	return device_cfdriver(__UNCONST(dev))->cd_name;
}

#endif  /* _LINUX_DEVICE_H_ */
