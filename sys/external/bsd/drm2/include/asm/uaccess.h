/*	$NetBSD: uaccess.h,v 1.11 2022/10/25 23:38:33 riastradh Exp $	*/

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

#ifndef _ASM_UACCESS_H_
#define _ASM_UACCESS_H_

#include <sys/types.h>
#include <sys/errno.h>
#include <sys/lwp.h>
#include <sys/systm.h>

#include <linux/compiler.h>

/* XXX This is a cop-out.  */
#define	VERIFY_READ	0
#define	VERIFY_WRITE	1
static inline bool
access_ok(const void *uaddr __unused, size_t nbytes __unused)
{
	return true;
}

#define	__copy_from_user	copy_from_user
#define	__copy_to_user		copy_to_user

/*
 * The ioctl window.  NetBSD's sys_ioctl copies an ioctl's argument
 * into a kernel buffer before calling the driver; Linux drivers expect
 * a user pointer and copy themselves.  So while a Linux ioctl runs
 * (linux_kfile.c), the calling task records the kernel buffer, and the
 * driver is handed the buffer's own address as its "user" pointer --
 * never a valid user address, so unambiguous.  Copies within that
 * range are served from the buffer; all others go to user space.
 * Returns the kernel address for [uaddr, uaddr + len), or NULL.
 */
#define	linux_ioctl_window	linux_linux_ioctl_window
void	*linux_ioctl_window(const void *, size_t);

/*
 * A kernel thread has no user memory of its own, but may use a process's
 * (kthread_use_mm).
 */
#define	linux_kthread_copyin	linux_linux_kthread_copyin
#define	linux_kthread_copyout	linux_linux_kthread_copyout
int	linux_kthread_copyin(const void *, void *, size_t);
int	linux_kthread_copyout(const void *, void *, size_t);

static inline int
copy_from_user(void *kernel_addr, const void *user_addr, size_t len)
{
	const void *k;

	if ((k = linux_ioctl_window(user_addr, len)) != NULL) {
		memcpy(kernel_addr, k, len);
		return 0;
	}
	if (__predict_false(curlwp->l_flag & LW_SYSTEM))
		return -linux_kthread_copyin(user_addr, kernel_addr, len);
	if (__predict_false(curlwp->l_pflag & LP_NOFAULT))
		return -copyin_nofault(user_addr, kernel_addr, len);
	/* XXX errno NetBSD->Linux */
	return -copyin(user_addr, kernel_addr, len);
}

static inline long
strncpy_from_user(char *kernel_addr, const void *user_addr, long len)
{
	size_t done;
	int error;

	if (len <= 0)
		return 0;
	if (linux_ioctl_window(user_addr, 1) != NULL) {
		const char *k = linux_ioctl_window(user_addr, 1);
		long n;

		for (n = 0; n < len; n++) {
			if (linux_ioctl_window(k + n, 1) == NULL)
				return -EFAULT;
			if ((kernel_addr[n] = k[n]) == '\0')
				return n;
		}
		return len;
	}
	/* Linux: -EFAULT on a fault, len if no NUL in the first len.  */
	error = copyinstr(user_addr, kernel_addr, len, &done);
	if (error == ENAMETOOLONG)
		return len;
	if (error)
		return -EFAULT;
	KASSERT(done <= (size_t)len);
	KASSERT(done >= 1);
	return done - 1;
}

static inline int
copy_to_user(void *user_addr, const void *kernel_addr, size_t len)
{
	void *k;

	if ((k = linux_ioctl_window(user_addr, len)) != NULL) {
		memcpy(k, kernel_addr, len);
		return 0;
	}
	if (__predict_false(curlwp->l_flag & LW_SYSTEM))
		return -linux_kthread_copyout(kernel_addr, user_addr, len);
	if (__predict_false(curlwp->l_pflag & LP_NOFAULT))
		return -copyout_nofault(kernel_addr, user_addr, len);
	/* XXX errno NetBSD->Linux */
	return -copyout(kernel_addr, user_addr, len);
}

#define	get_user(KERNEL_LVAL, USER_PTR)					      \
	copy_from_user(&(KERNEL_LVAL), (USER_PTR), sizeof(*(USER_PTR)) +      \
	    0*sizeof(&(KERNEL_LVAL) - (USER_PTR)))

#define	put_user(KERNEL_RVAL, USER_PTR)	({				      \
	const typeof(*(USER_PTR)) __put_user_tmp = (KERNEL_RVAL);	      \
	copy_to_user((USER_PTR), &__put_user_tmp, sizeof(__put_user_tmp));    \
})

#define	__get_user	get_user
#define	__put_user	put_user

#define	user_access_begin(P,N)	access_ok(P,N)
#define	user_access_end()	__nothing

#define	unsafe_put_user(KERNEL_RVAL, USER_PTR, LABEL)	do {		      \
	if (__put_user(KERNEL_RVAL, USER_PTR))				      \
		goto LABEL;						      \
} while (0)

static inline size_t
clear_user(void __user *user_ptr, size_t size)
{
	char __user *p = user_ptr;
	size_t n = size;
	void *k;

	if ((k = linux_ioctl_window(user_ptr, size)) != NULL) {
		memset(k, 0, size);
		return 0;
	}

	/*
	 * This loop which sets up a fault handler on every iteration
	 * is not going to win any speed records, but it'll do to copy
	 * out an int.
	 */
	while (n --> 0) {
		if (ustore_char(p, 0) != 0)
			return ++n;
	}

	return 0;
}

/*
 * Copies between user and kernel memory that must not sleep, for fast
 * paths that fall back to a sleeping copy when one fails: they fail
 * where a page fault would have to be served.  The value is the number
 * of bytes NOT copied: none or all of them, as the kernel's copies do
 * not say how far they came.
 */
static inline unsigned long
__copy_from_user_inatomic(void *kernel_addr, const void *user_addr,
    unsigned long len)
{
	const void *k;

	if ((k = linux_ioctl_window(user_addr, len)) != NULL) {
		memcpy(kernel_addr, k, len);
		return 0;
	}
	return copyin_nofault(user_addr, kernel_addr, len) ? len : 0;
}

static inline unsigned long
__copy_to_user_inatomic(void *user_addr, const void *kernel_addr,
    unsigned long len)
{
	void *k;

	if ((k = linux_ioctl_window(user_addr, len)) != NULL) {
		memcpy(k, kernel_addr, len);
		return 0;
	}
	return copyout_nofault(kernel_addr, user_addr, len) ? len : 0;
}

/* Bypassing the cache is an optimization, which these do without.  */
#define	__copy_from_user_inatomic_nocache	__copy_from_user_inatomic
#define	copy_from_user_inatomic_nontemporal	__copy_from_user_inatomic

/* Linux's write-only form of user_access_begin.  */
#define	user_write_access_begin(P, N)	user_access_begin(P, N)
#define	user_write_access_end()		user_access_end()

#endif  /* _ASM_UACCESS_H_ */
