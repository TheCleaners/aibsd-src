/*	$NetBSD$	*/

/*-
 * Copyright (c) 2026 The aiBSD contributors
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
 * C23 7.6: fesetexcept, fetestexceptflag, fegetmode, fesetmode and
 * FE_DFL_MODE.  The modes are every control the hardware has (checked
 * here for the rounding direction, trap enables, x87 precision
 * control, SSE flush-to-zero and aarch64 flush-to-zero); fesetmode must
 * leave the status flags alone.
 */

#include <atf-c.h>
#include <fenv.h>
#include <float.h>
#include <stdint.h>

#define	FLAGS	(FE_ALL_EXCEPT)

ATF_TC(setexcept_testexceptflag);
ATF_TC_HEAD(setexcept_testexceptflag, tc)
{
	atf_tc_set_md_var(tc, "descr", "fesetexcept, fetestexceptflag");
}
ATF_TC_BODY(setexcept_testexceptflag, tc)
{
	static const int ex[] = { FE_INEXACT, FE_UNDERFLOW, FE_OVERFLOW,
	    FE_DIVBYZERO, FE_INVALID };
	fexcept_t f;
	unsigned i;

	for (i = 0; i < __arraycount(ex); i++) {
		feclearexcept(FLAGS);
		ATF_CHECK_EQ(fesetexcept(ex[i]), 0);
		ATF_CHECK_EQ_MSG(fetestexcept(FLAGS), ex[i],
		    "fesetexcept(%#x) set %#x", ex[i], fetestexcept(FLAGS));
		fegetexceptflag(&f, FLAGS);
		ATF_CHECK_EQ(fetestexceptflag(&f, ex[i]), ex[i]);
		ATF_CHECK_EQ(fetestexceptflag(&f, FLAGS & ~ex[i]), 0);
	}
	/* Setting one flag leaves the others set. */
	feclearexcept(FLAGS);
	fesetexcept(FE_OVERFLOW);
	fesetexcept(FE_INVALID);
	ATF_CHECK_EQ(fetestexcept(FLAGS), FE_OVERFLOW | FE_INVALID);
	/* fesetexceptflag clears the flags clear in the object. */
	fegetexceptflag(&f, FLAGS);
	feclearexcept(FLAGS);
	fesetexcept(FE_INEXACT | FE_DIVBYZERO);
	ATF_CHECK_EQ(fesetexceptflag(&f, FE_INEXACT | FE_OVERFLOW), 0);
	ATF_CHECK_EQ_MSG(fetestexcept(FLAGS), FE_DIVBYZERO | FE_OVERFLOW,
	    "fesetexceptflag left %#x", fetestexcept(FLAGS));
	fesetexceptflag(&f, FLAGS);
	/* fetestexceptflag reads the object, not the current flags. */
	fegetexceptflag(&f, FLAGS);
	feclearexcept(FLAGS);
	ATF_CHECK_EQ(fetestexceptflag(&f, FLAGS), FE_OVERFLOW | FE_INVALID);
	feclearexcept(FLAGS);
}

ATF_TC(modes);
ATF_TC_HEAD(modes, tc)
{
	atf_tc_set_md_var(tc, "descr", "fegetmode, fesetmode, FE_DFL_MODE");
}
ATF_TC_BODY(modes, tc)
{
	femode_t up, dfl;

	feclearexcept(FLAGS);
	ATF_REQUIRE_EQ(fesetround(FE_UPWARD), 0);
	fesetexcept(FE_OVERFLOW);	/* flags are not modes */
	ATF_CHECK_EQ(fegetmode(&up), 0);
	ATF_CHECK_EQ(fegetmode(&dfl), 0);

	fesetround(FE_TOWARDZERO);
	feclearexcept(FLAGS);
	fesetexcept(FE_INEXACT);
	ATF_CHECK_EQ(fesetmode(&up), 0);
	ATF_CHECK_EQ(fegetround(), FE_UPWARD);
	ATF_CHECK_EQ_MSG(fetestexcept(FLAGS), FE_INEXACT,
	    "fesetmode changed the flags to %#x", fetestexcept(FLAGS));

	ATF_CHECK_EQ(fesetmode(FE_DFL_MODE), 0);
	ATF_CHECK_EQ(fegetround(), FE_TONEAREST);
	ATF_CHECK_EQ(fetestexcept(FLAGS), FE_INEXACT);

	fesetround(FE_DOWNWARD);
	fesetmode(&up);
	ATF_CHECK_EQ(fegetround(), FE_UPWARD);
	fesetmode(FE_DFL_MODE);
	feclearexcept(FLAGS);
}

ATF_TC(trap_enables);
ATF_TC_HEAD(trap_enables, tc)
{
	atf_tc_set_md_var(tc, "descr", "trap enables are a mode");
}
ATF_TC_BODY(trap_enables, tc)
{
	femode_t m;

	fesetmode(FE_DFL_MODE);
	if (feenableexcept(FE_DIVBYZERO) == -1 ||
	    (fegetexcept() & FE_DIVBYZERO) == 0) {
		fesetmode(FE_DFL_MODE);
		atf_tc_skip("no trap enables on this FPU");
	}
	fegetmode(&m);
	fesetmode(FE_DFL_MODE);
	ATF_CHECK_EQ(fegetexcept() & FE_DIVBYZERO, 0);
	fesetmode(&m);
	ATF_CHECK_EQ(fegetexcept() & FE_DIVBYZERO, FE_DIVBYZERO);
	fesetmode(FE_DFL_MODE);
	ATF_CHECK_EQ(fegetexcept() & FE_DIVBYZERO, 0);
}

/* The control registers' own modes, where the hardware has them. */
#if defined(__i386__) || defined(__x86_64__)
static unsigned
getcw(void)
{
	uint16_t cw;

	__asm volatile("fnstcw %0" : "=m"(cw));
	return cw;
}
static void
setcw(unsigned v)
{
	uint16_t cw = v;

	__asm volatile("fldcw %0" : : "m"(cw));
}
#endif
#if defined(__x86_64__) || (defined(__i386__) && defined(__SSE__))
#define	HAVE_MXCSR
static unsigned
getmxcsr(void)
{
	uint32_t v;

	__asm volatile("stmxcsr %0" : "=m"(v));
	return v;
}
static void
setmxcsr(unsigned v)
{
	uint32_t m = v;

	__asm volatile("ldmxcsr %0" : : "m"(m));
}
#endif
#if defined(__aarch64__)
static uint64_t
getfpcr(void)
{
	uint64_t v;

	__asm volatile("mrs %0, fpcr" : "=r"(v));
	return v;
}
static void
setfpcr(uint64_t v)
{

	__asm volatile("msr fpcr, %0" : : "r"(v));
}
#endif
#if defined(__arm__) && defined(__ARM_FP)
static uint32_t
getfpscr(void)
{
	uint32_t v;

	__asm volatile("vmrs %0, fpscr" : "=r"(v));
	return v;
}
static void
setfpscr(uint32_t v)
{

	__asm volatile("vmsr fpscr, %0" : : "r"(v));
}
#endif

ATF_TC(default_subnormals);
ATF_TC_HEAD(default_subnormals, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "the default environment is the one a program starts with, "
	    "and has subnormal numbers");
}
ATF_TC_BODY(default_subnormals, tc)
{
	volatile double min = DBL_MIN, half;

	half = min / 2;
	ATF_CHECK_MSG(half > 0, "at the start: %a", half);
	ATF_REQUIRE_EQ(fesetenv(FE_DFL_ENV), 0);
	half = min / 2;
	ATF_CHECK_MSG(half > 0, "FE_DFL_ENV: %a", half);
}

ATF_TC(hardware_modes);
ATF_TC_HEAD(hardware_modes, tc)
{
	atf_tc_set_md_var(tc, "descr",
	    "precision control and flush-to-zero are kept as modes");
}
ATF_TC_BODY(hardware_modes, tc)
{
	femode_t m __unused;
	int n = 0;

	fesetmode(FE_DFL_MODE);
#if defined(__i386__) || defined(__x86_64__)
	/* x87 precision control (bits 8-9): 24-bit precision. */
	setcw(getcw() & ~0x300u);
	fegetmode(&m);
	fesetmode(FE_DFL_MODE);
	ATF_CHECK((getcw() & 0x300u) != 0);
	fesetmode(&m);
	ATF_CHECK_EQ_MSG(getcw() & 0x300u, 0, "x87 cw %#x", getcw());
	fesetmode(FE_DFL_MODE);
	n++;
#endif
#ifdef HAVE_MXCSR
	/* SSE flush-to-zero (bit 15) and denormals-are-zero (bit 6). */
	setmxcsr(getmxcsr() | 0x8040u);
	fegetmode(&m);
	fesetmode(FE_DFL_MODE);
	ATF_CHECK_EQ(getmxcsr() & 0x8040u, 0);
	fesetmode(&m);
	ATF_CHECK_EQ_MSG(getmxcsr() & 0x8040u, 0x8040u, "mxcsr %#x",
	    getmxcsr());
	fesetmode(FE_DFL_MODE);
	n++;
#endif
#if defined(__aarch64__)
	/* FPCR.FZ (bit 24). */
	setfpcr(getfpcr() | (1u << 24));
	fegetmode(&m);
	fesetmode(FE_DFL_MODE);
	ATF_CHECK_EQ(getfpcr() & (1u << 24), 0);
	fesetmode(&m);
	ATF_CHECK_EQ(getfpcr() & (1u << 24), 1u << 24);
	fesetmode(FE_DFL_MODE);
	n++;
#endif
#if defined(__arm__) && defined(__ARM_FP)
	/* FPSCR.FZ (bit 24). */
	setfpscr(getfpscr() | (1u << 24));
	fegetmode(&m);
	fesetmode(FE_DFL_MODE);
	ATF_CHECK_EQ(getfpscr() & (1u << 24), 0);
	fesetmode(&m);
	ATF_CHECK_EQ(getfpscr() & (1u << 24), 1u << 24);
	fesetmode(FE_DFL_MODE);
	n++;
#endif
	if (n == 0)
		atf_tc_skip("no hardware-specific mode checked on this port");
}

ATF_TP_ADD_TCS(tp)
{

	ATF_TP_ADD_TC(tp, setexcept_testexceptflag);
	ATF_TP_ADD_TC(tp, modes);
	ATF_TP_ADD_TC(tp, trap_enables);
	ATF_TP_ADD_TC(tp, hardware_modes);
	ATF_TP_ADD_TC(tp, default_subnormals);
	return atf_no_error();
}
