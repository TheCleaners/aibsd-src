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

#ifndef _LINUX_IOPOLL_H_
#define _LINUX_IOPOLL_H_

#include <sys/errno.h>

#include <linux/delay.h>
#include <linux/io.h>
#include <linux/ktime.h>

/*
 * Polling a value until a condition holds:
 *
 *	read_poll_timeout(op, val, cond, sleep_us, timeout_us,
 *	    sleep_before_read, args...)
 *
 * repeatedly sets val = op(args) and stops when cond is true, sleeping
 * about sleep_us microseconds between reads (none if 0).  After
 * timeout_us (0: no limit) it reads once more, so that a sleep longer
 * than asked cannot cause a false timeout.  Returns 0, or -ETIMEDOUT
 * with val the last value read.  The _atomic forms busy-wait with
 * udelay and may be used where sleeping is not allowed.
 */
/*
 * The general forms: poll_timeout_us(op, cond, sleep_us, timeout_us,
 * sleep_before_op) runs the statement op until the expression cond
 * holds, and poll_timeout_us_atomic the same without sleeping.
 */
#define	poll_timeout_us(op, cond, sleep_us, timeout_us, sleep_before_op)    \
({									      \
	const uint64_t __ptu_timeout_us = (timeout_us);			      \
	const unsigned long __ptu_sleep_us = (sleep_us);		      \
	const ktime_t __ptu_end = ktime_add_us(ktime_get(), __ptu_timeout_us); \
	int __ptu_ret = 0;						      \
	if ((sleep_before_op) && __ptu_sleep_us)			      \
		usleep_range((__ptu_sleep_us >> 2) + 1, __ptu_sleep_us);     \
	for (;;) {							      \
		op;							      \
		if (cond)						      \
			break;						      \
		if (__ptu_timeout_us &&					      \
		    ktime_compare(ktime_get(), __ptu_end) > 0) {	      \
			op;						      \
			__ptu_ret = (cond) ? 0 : -ETIMEDOUT;		      \
			break;						      \
		}							      \
		if (__ptu_sleep_us)					      \
			usleep_range((__ptu_sleep_us >> 2) + 1,		      \
			    __ptu_sleep_us);				      \
	}								      \
	__ptu_ret;							      \
})

#define	poll_timeout_us_atomic(op, cond, delay_us, timeout_us,		      \
	    delay_before_op)						      \
({									      \
	const uint64_t __ptua_timeout_us = (timeout_us);		      \
	const unsigned long __ptua_delay_us = (delay_us);		      \
	uint64_t __ptua_waited_us = 0;					      \
	int __ptua_ret = 0;						      \
	if ((delay_before_op) && __ptua_delay_us) {			      \
		udelay(__ptua_delay_us);				      \
		__ptua_waited_us += __ptua_delay_us;			      \
	}								      \
	for (;;) {							      \
		op;							      \
		if (cond)						      \
			break;						      \
		if (__ptua_timeout_us &&				      \
		    __ptua_waited_us > __ptua_timeout_us) {		      \
			op;						      \
			__ptua_ret = (cond) ? 0 : -ETIMEDOUT;		      \
			break;						      \
		}							      \
		udelay(__ptua_delay_us ? __ptua_delay_us : 1);		      \
		__ptua_waited_us += __ptua_delay_us ? __ptua_delay_us : 1;   \
	}								      \
	__ptua_ret;							      \
})

#define	read_poll_timeout(op, val, cond, sleep_us, timeout_us,		      \
	    sleep_before_read, ...)					      \
({									      \
	const uint64_t __rpt_timeout_us = (timeout_us);			      \
	const unsigned long __rpt_sleep_us = (sleep_us);		      \
	const ktime_t __rpt_end = ktime_add_us(ktime_get(), __rpt_timeout_us); \
	int __rpt_ret = 0;						      \
	if ((sleep_before_read) && __rpt_sleep_us)			      \
		usleep_range((__rpt_sleep_us >> 2) + 1, __rpt_sleep_us);     \
	for (;;) {							      \
		(val) = op(__VA_ARGS__);				      \
		if (cond)						      \
			break;						      \
		if (__rpt_timeout_us &&					      \
		    ktime_compare(ktime_get(), __rpt_end) > 0) {	      \
			(val) = op(__VA_ARGS__);			      \
			__rpt_ret = (cond) ? 0 : -ETIMEDOUT;		      \
			break;						      \
		}							      \
		if (__rpt_sleep_us)					      \
			usleep_range((__rpt_sleep_us >> 2) + 1,		      \
			    __rpt_sleep_us);				      \
	}								      \
	__rpt_ret;							      \
})

#define	read_poll_timeout_atomic(op, val, cond, delay_us, timeout_us,	      \
	    delay_before_read, ...)					      \
({									      \
	const uint64_t __rpta_timeout_us = (timeout_us);		      \
	const unsigned long __rpta_delay_us = (delay_us);		      \
	uint64_t __rpta_waited_us = 0;					      \
	int __rpta_ret = 0;						      \
	if ((delay_before_read) && __rpta_delay_us) {			      \
		udelay(__rpta_delay_us);				      \
		__rpta_waited_us += __rpta_delay_us;			      \
	}								      \
	for (;;) {							      \
		(val) = op(__VA_ARGS__);				      \
		if (cond)						      \
			break;						      \
		if (__rpta_timeout_us &&				      \
		    __rpta_waited_us > __rpta_timeout_us) {		      \
			(val) = op(__VA_ARGS__);			      \
			__rpta_ret = (cond) ? 0 : -ETIMEDOUT;		      \
			break;						      \
		}							      \
		udelay(__rpta_delay_us ? __rpta_delay_us : 1);		      \
		__rpta_waited_us += __rpta_delay_us ? __rpta_delay_us : 1;   \
	}								      \
	__rpta_ret;							      \
})

#define	readx_poll_timeout(op, addr, val, cond, sleep_us, timeout_us)	      \
	read_poll_timeout(op, val, cond, sleep_us, timeout_us, false, addr)
#define	readx_poll_timeout_atomic(op, addr, val, cond, delay_us, timeout_us) \
	read_poll_timeout_atomic(op, val, cond, delay_us, timeout_us, false, addr)

#define	readl_poll_timeout(addr, val, cond, sleep_us, timeout_us)	      \
	readx_poll_timeout(readl, addr, val, cond, sleep_us, timeout_us)
#define	readl_poll_timeout_atomic(addr, val, cond, delay_us, timeout_us)    \
	readx_poll_timeout_atomic(readl, addr, val, cond, delay_us, timeout_us)

#endif	/* _LINUX_IOPOLL_H_ */
