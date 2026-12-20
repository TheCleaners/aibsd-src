#	Copyright (c) 2026 The aiBSD contributors
#	SPDX-License-Identifier: BSD-2-Clause
#
# libc's binary128 operations (__addtf3 and the rest, tf.c) on Berkeley
# SoftFloat 3 (external/bsd/softfloat3): every rounding mode and every
# IEEE exception, which compiler-rt's versions lack.  Ports with
# binary128 long double in software (aarch64) or __float128 (x86_64).
# compiler_rt/Makefile.inc leaves its binary128 sources out where this
# is set.

.if ${LIBC_MACHINE_CPU} == "aarch64" || ${LIBC_MACHINE_ARCH} == "x86_64"
LIBC_SOFTFLOAT3=	yes
SOFTFLOAT3_GLUEDIR:=	${.PARSEDIR}
SOFTFLOAT3_SRCDIR:=	${.PARSEDIR}/../../../external/bsd/softfloat3/dist/source
.if ${LIBC_MACHINE_CPU} == "aarch64"
SOFTFLOAT3_SPECIALIZE=	ARM-VFPv2
.else
SOFTFLOAT3_SPECIALIZE=	8086-SSE
.endif

# The SoftFloat sources tf.c needs (with their own dependencies).
SOFTFLOAT3_SRCS=	s_commonNaNToF128UI.c s_commonNaNToF32UI.c \
	s_commonNaNToF64UI.c s_f128UIToCommonNaN.c \
	s_f32UIToCommonNaN.c s_f64UIToCommonNaN.c \
	s_propagateNaNF128UI.c softfloat_raiseFlags.c f128_add.c \
	f128_div.c f128_eq.c f128_isSignalingNaN.c f128_le_quiet.c \
	f128_lt.c f128_lt_quiet.c f128_mul.c f128_roundToInt.c \
	f128_sub.c f128_to_f32.c f128_to_f64.c \
	f128_to_i32_r_minMag.c f128_to_i64_r_minMag.c \
	f128_to_ui32_r_minMag.c f128_to_ui64_r_minMag.c \
	f32_to_f128.c f64_to_f128.c i32_to_f128.c i64_to_f128.c \
	s_addMagsF128.c s_approxRecip32_1.c s_approxRecip_1Ks.c \
	s_normRoundPackToF128.c s_normSubnormalF128Sig.c \
	s_normSubnormalF32Sig.c s_normSubnormalF64Sig.c \
	s_roundPackToF128.c s_roundPackToF32.c s_roundPackToF64.c \
	s_shiftRightJam128.c s_shiftRightJam128Extra.c \
	s_subMagsF128.c softfloat_state.c ui32_to_f128.c \
	ui64_to_f128.c
.if ${LIBC_MACHINE_ARCH} == "x86_64"
# x87 80-bit, binary16 and bfloat16 conversions.
SOFTFLOAT3_SRCS+=	extF80_to_f128.c f128_to_extF80.c f128_to_f16.c \
	f16_to_f128.c f32_to_bf16.c s_commonNaNToBF16UI.c \
	s_commonNaNToExtF80UI.c s_commonNaNToF16UI.c \
	s_extF80UIToCommonNaN.c s_f16UIToCommonNaN.c \
	s_normSubnormalF16Sig.c s_roundPackToBF16.c \
	s_roundPackToExtF80.c s_roundPackToF16.c
.endif

.PATH: ${SOFTFLOAT3_GLUEDIR} ${SOFTFLOAT3_SRCDIR} \
	${SOFTFLOAT3_SRCDIR}/${SOFTFLOAT3_SPECIALIZE}

# One object per helper, as libgcc and compiler-rt have them: a static
# link takes libgcc's helpers first and libc's for the rest, and an
# object holding several would bring in a second copy of one libgcc
# already gave.  Each tf_<name>.c compiles tf.c for that name alone.
SOFTFLOAT3_TF=	__addtf3 __subtf3 __multf3 __divtf3 __eqtf2 __netf2 \
	__lttf2 __letf2 __cmptf2 __gttf2 __getf2 __unordtf2 \
	__extendsftf2 __extenddftf2 __trunctfsf2 __trunctfdf2 \
	__floatsitf __floatditf __floatunsitf __floatunditf __fixtfsi \
	__fixtfdi __fixunstfsi __fixunstfdi __fixtfti __fixunstfti \
	__floattitf __floatuntitf
.if ${LIBC_MACHINE_ARCH} == "x86_64"
SOFTFLOAT3_TF+=	__extendxftf2 __trunctfxf2 __extendhftf2 __trunctfhf2 \
	__trunctfbf2
.endif
SOFTFLOAT3_TFSRCS=	${SOFTFLOAT3_TF:S/^/tf_/:S/$/.c/}
SRCS+=	${SOFTFLOAT3_TFSRCS} ${SOFTFLOAT3_SRCS}
DPSRCS+=	${SOFTFLOAT3_TFSRCS}
CLEANFILES+=	${SOFTFLOAT3_TFSRCS}

${SOFTFLOAT3_TFSRCS}: ${SOFTFLOAT3_GLUEDIR}/Makefile.inc
	${_MKTARGET_CREATE}
	printf '#define TF_${.PREFIX:S/^tf_//}\n#include "tf.c"\n' >${.TARGET}

# -iquote: SoftFloat's headers ahead of the older SoftFloat headers some
# ports' libc puts on the -I path (aarch64's softfloat.h).

.for src in ${SOFTFLOAT3_TFSRCS} ${SOFTFLOAT3_SRCS}
CPPFLAGS.${src}+=	-include ${SOFTFLOAT3_GLUEDIR}/sf_names.h \
	-iquote ${SOFTFLOAT3_GLUEDIR} \
	-iquote ${SOFTFLOAT3_SRCDIR}/${SOFTFLOAT3_SPECIALIZE} \
	-iquote ${SOFTFLOAT3_SRCDIR}/include \
	-DSOFTFLOAT_FAST_INT64 -DINLINE_LEVEL=5 -DSOFTFLOAT_ROUND_ODD
.endfor
.for src in ${SOFTFLOAT3_TFSRCS}
CPPFLAGS.${src}+=	-iquote ${COMPILER_RT_SRCDIR}/lib/builtins
.endfor
# SoftFloat itself is internal to libc; its style is its own.
.for src in ${SOFTFLOAT3_SRCS}
COPTS.${src}+=	-fvisibility=hidden -Wno-missing-prototypes \
	-Wno-strict-prototypes -Wno-sign-compare -Wno-shadow \
	-Wno-cast-qual -Wno-unused-parameter -Wno-implicit-fallthrough
.endfor
.endif
