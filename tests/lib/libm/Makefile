# $NetBSD: Makefile,v 1.54 2025/09/16 08:50:35 nat Exp $

.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/lib/libm

.if ${MACHINE} == "alpha"
COPTS+=	-mfloat-ieee -mieee-with-inexact -mfp-trap-mode=sui -mtrap-precision=i
.endif
COPTS+=	-fno-builtin
# The tests switch rounding modes and read the flags (see lib/libm).
COPTS+=	-frounding-math

CPPFLAGS.t_fenv.c+=	-D__TEST_FENV
CPPFLAGS.t_fe_round.c+=	-D__TEST_FENV
CPPFLAGS.t_ilogb.c+=	-D__TEST_FENV
CPPFLAGS.t_scalbn.c+=	-D__TEST_FENV
CPPFLAGS.t_fmod.c+=	-I${.CURDIR}/../libc/gen
# isnan(3) and its kin must answer under this option, too.
COPTS.t_classify_fast.c+=	-ffast-math

TESTS_C+=	t_acos
TESTS_C+=	t_asin
TESTS_C+=	t_atan
TESTS_C+=	t_bessel
TESTS_C+=	t_binary128
TESTS_C+=	t_bit
TESTS_C+=	t_casinh
TESTS_C+=	t_classify_fast
TESTS_C+=	t_cmplx
TESTS_C+=	t_cbrt
TESTS_C+=	t_constants
TESTS_C+=	t_ceil
TESTS_C+=	t_cos
TESTS_C+=	t_cosh
TESTS_C+=	t_erf
TESTS_C+=	t_errhandling
TESTS_C+=	t_exp
TESTS_C+=	t_fenv
TESTS_C+=	t_fe_round
TESTS_C+=	t_fmod
TESTS_C+=	t_hypot
TESTS_C+=	t_ilogb
TESTS_C+=	t_infinity
TESTS_C+=	t_ldexp
TESTS_C+=	t_lgamma
TESTS_C+=	t_log
TESTS_C+=	t_lrint
TESTS_C+=	t_modf
TESTS_C+=	t_next
TESTS_C+=	t_pow
TESTS_C+=	t_precision
TESTS_C+=	t_remquo
TESTS_C+=	t_round
TESTS_C+=	t_scalbn
TESTS_C+=	t_sin
TESTS_C+=	t_sincos
TESTS_C+=	t_sinh
TESTS_C+=	t_sqrt
TESTS_C+=	t_tan
TESTS_C+=	t_tanh
TESTS_C+=	t_pow_threads
TESTS_C+=	t_roundeven
TESTS_C+=	t_round_exact
TESTS_C+=	t_c23_fallback
TESTS_C+=	t_fma
TESTS_C+=	t_fmaximum
TESTS_C+=	t_fmaxmin
TESTS_C+=	t_ieee_ops
TESTS_C+=	t_fenv_c23
TESTS_C+=	t_tgmath
TESTS_C+=	t_narrow
TESTS_C+=	t_sqrtl_round
.if ${MACHINE_ARCH} == "x86_64"
# The FMA and baseline builds of CORE-MATH functions; calls the hidden
# builds, so it links libm statically.
TESTS_C+=	t_core_math_fma
LDSTATIC.t_core_math_fma= -static
.endif
.if ${MACHINE_ARCH} == "i386"
# The FMA, SSE2 and x87 builds of fma and CORE-MATH's double functions.
TESTS_C+=	t_x87_tiers
LDSTATIC.t_x87_tiers= -static
.endif
TESTS_C+=	t_ulp
TESTS_CXX+=	t_cabsl

SRCS.t_cabsl=	t_cabsl.cxx

LDADD+=		-lm
LDADD.t_pow_threads+=	-lpthread
#COPTS+=	-Wfloat-equal

.include <bsd.test.mk>
