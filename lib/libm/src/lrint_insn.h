/*
 * Copyright (c) 2026 The aiBSD contributors
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

/*
 * lrint and its kin where the processor has them: conversion to an integer
 * in the current rounding mode, with "inexact" for a fraction and only
 * "invalid" for what does not fit.
 *
 * LRINT_INSN(d, x) stores into d and is true, or false if there is no
 * instruction for these types.  The sizes are constants, so one branch
 * is left.
 */

#if defined(__x86_64__)
#define	LRINT_INSN(d, x)						\
	(sizeof(x) == sizeof(float) ?					\
	    __extension__({ int64_t _r; float _x = (float)(x);		\
		__asm("cvtss2siq %1, %0" : "=r" (_r) : "x" (_x));	\
		(d) = _r; 1; }) :					\
	sizeof(x) == sizeof(double) ?					\
	    __extension__({ int64_t _r; double _x = (double)(x);	\
		__asm("cvtsd2siq %1, %0" : "=r" (_r) : "x" (_x));	\
		(d) = _r; 1; }) :					\
	    __extension__({ int64_t _r; long double _x = (x);		\
		__asm("fistpll %0" : "=m" (_r) : "t" (_x) : "st");	\
		(d) = _r; 1; }))
#elif defined(__i386__)
#define	LRINT_INSN(d, x)						\
	(sizeof(d) == sizeof(int32_t) ?					\
	    __extension__({ int32_t _r; long double _x = (x);		\
		__asm("fistpl %0" : "=m" (_r) : "t" (_x) : "st");	\
		(d) = _r; 1; }) :					\
	    __extension__({ int64_t _r; long double _x = (x);		\
		__asm("fistpll %0" : "=m" (_r) : "t" (_x) : "st");	\
		(d) = _r; 1; }))
#elif defined(__aarch64__) && defined(__ARM_FP)
/* frintx tells of a fraction; what it leaves converts exactly. */
#define	LRINT_INSN(d, x)						\
	(sizeof(x) == sizeof(float) ?					\
	    __extension__({ int64_t _r; float _x = (float)(x);		\
		__asm("frintx %s1, %s1\n\tfcvtzs %0, %s1"		\
		    : "=r" (_r), "+w" (_x));				\
		(d) = _r; 1; }) :					\
	sizeof(x) == sizeof(double) ?					\
	    __extension__({ int64_t _r; double _x = (double)(x);	\
		__asm("frintx %d1, %d1\n\tfcvtzs %0, %d1"		\
		    : "=r" (_r), "+w" (_x));				\
		(d) = _r; 1; }) : 0)
#elif defined(__riscv_float_abi_double) && __riscv_xlen == 64
#define	LRINT_INSN(d, x)						\
	(sizeof(x) == sizeof(float) ?					\
	    __extension__({ int64_t _r; float _x = (float)(x);		\
		__asm("fcvt.l.s %0, %1, dyn" : "=r" (_r) : "f" (_x));	\
		(d) = _r; 1; }) :					\
	sizeof(x) == sizeof(double) ?					\
	    __extension__({ int64_t _r; double _x = (double)(x);	\
		__asm("fcvt.l.d %0, %1, dyn" : "=r" (_r) : "f" (_x));	\
		(d) = _r; 1; }) : 0)
#elif defined(__arm__) && defined(__ARM_PCS_VFP)
#define	LRINT_INSN(d, x)						\
	(sizeof(d) != sizeof(int32_t) ? 0 :				\
	sizeof(x) == sizeof(float) ?					\
	    __extension__({ float _x = (float)(x); int32_t _r;		\
		__asm("vcvtr.s32.f32 %0, %0" : "+t" (_x));		\
		memcpy(&_r, &_x, sizeof(_r)); (d) = _r; 1; }) :		\
	    __extension__({ double _x = (double)(x); float _t; int32_t _r; \
		__asm("vcvtr.s32.f64 %0, %P1" : "=t" (_t) : "w" (_x));	\
		memcpy(&_r, &_t, sizeof(_r)); (d) = _r; 1; }))
#else
#define	LRINT_INSN(d, x)	0
#endif
