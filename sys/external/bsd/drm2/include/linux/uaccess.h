/*	$NetBSD: uaccess.h,v 1.2 2014/03/18 18:20:43 riastradh Exp $	*/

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

#ifndef _LINUX_UACCESS_H_
#define _LINUX_UACCESS_H_

#include <asm/uaccess.h>

#include <linux/kernel.h>

/* A number written by a user: up to count bytes at ubuf.  */
static inline int
kstrtouint_from_user(const char *ubuf, size_t count, unsigned base,
    unsigned *vp)
{
	char buf[32];

	if (count >= sizeof(buf))
		return -EINVAL;
	if (copy_from_user(buf, ubuf, count))
		return -EFAULT;
	buf[count] = '\0';
	return kstrtouint(buf, base, vp);
}

static inline int
kstrtoint_from_user(const char *ubuf, size_t count, unsigned base, int *vp)
{
	char buf[32];

	if (count >= sizeof(buf))
		return -EINVAL;
	if (copy_from_user(buf, ubuf, count))
		return -EFAULT;
	buf[count] = '\0';
	return kstrtoint(buf, base, vp);
}

static inline int
kstrtobool_from_user(const char *ubuf, size_t count, bool *vp)
{
	char buf[8];

	count = MIN(count, sizeof(buf) - 1);
	if (copy_from_user(buf, ubuf, count))
		return -EFAULT;
	buf[count] = '\0';
	return kstrtobool(buf, vp);
}

/*
 * Between these, copy_from_user and copy_to_user serve no page fault: they
 * fail for what is not mapped, and do not sleep (copyin_nofault).  Do not
 * nest.
 */
static inline void
pagefault_disable(void)
{

	KASSERT((curlwp->l_pflag & LP_NOFAULT) == 0);
	curlwp->l_pflag |= LP_NOFAULT;
}

static inline void
pagefault_enable(void)
{

	KASSERT(curlwp->l_pflag & LP_NOFAULT);
	curlwp->l_pflag &= ~LP_NOFAULT;
}

#endif  /* _LINUX_UACCESS_H_ */
