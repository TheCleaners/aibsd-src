# $NetBSD: Makefile.inc,v 1.55 2025/09/10 23:07:39 nat Exp $

COMPILER_RT_DIR=	${NETBSDSRCDIR}/sys/external/bsd/compiler_rt
COMPILER_RT_SRCDIR=	${COMPILER_RT_DIR}/dist/compiler-rt

.if ${LIBC_MACHINE_ARCH} == "powerpc" || ${LIBC_MACHINE_ARCH} == "powerpc64"
COMPILER_RT_CPU_DIR=	${COMPILER_RT_SRCDIR}/lib/builtins/ppc
COMPILER_RT_ARCH_DIR=	${COMPILER_RT_SRCDIR}/lib/builtins/ppc
.else
COMPILER_RT_CPU_DIR=	${COMPILER_RT_SRCDIR}/lib/builtins/${LIBC_MACHINE_CPU}
COMPILER_RT_ARCH_DIR=	${COMPILER_RT_SRCDIR}/lib/builtins/${LIBC_MACHINE_ARCH}
.endif

.PATH: ${COMPILER_RT_CPU_DIR}
.PATH: ${COMPILER_RT_ARCH_DIR}
.PATH: ${COMPILER_RT_SRCDIR}/lib/builtins

# Complex support needs parts of libm
#GENERIC_SRCS+=
#	mulxc3.c \
#	mulsc3.c \
#	divxc3.c \
#	divdc3.c \
#	divsc3.c

# Implemented on top of our atomic interface.
#GENERIC_SRCS+= atomic.c

.if ${HAVE_LIBGCC_EH} == "no"
GENERIC_SRCS+= \
	gcc_personality_v0.c
.endif

GENERIC_SRCS+= \
	absvsi2.c \
	absvti2.c \
	addvsi3.c \
	addvti3.c \
	ashlti3.c \
	ashrti3.c \
	clzti2.c \
	cmpti2.c \
	ctzti2.c \
	divti3.c \
	ffsti2.c \
	fixsfdi.c \
	fixdfdi.c \
	fixunsdfdi.c \
	fixunsdfsi.c \
	fixunssfdi.c \
	fixunssfsi.c \
	fixunsxfdi.c \
	fixunsxfsi.c \
	int_util.c \
	lshrti3.c \
	modti3.c \
	muldc3.c \
	mulosi4.c \
	muloti4.c \
	multi3.c \
	mulvsi3.c \
	mulvti3.c \
	negti2.c \
	negvsi2.c \
	negvti2.c \
	paritysi2.c \
	parityti2.c \
	popcountsi2.c \
	popcountti2.c \
	subvsi3.c \
	subvti3.c \
	ucmpti2.c \
	udivmodti4.c \
	udivti3.c \
	umodti3.c

# only used for machines using IEEE 754 floating point formats
.if ${LIBC_MACHINE_ARCH} != "vax"

.if 0
# Conflicts with soft-float
GENERIC_SRCS+= \
	comparedf2.c \
	comparesf2.c \
	adddf3.c \
	addsf3.c \
	addtf3.c \
	divdf3.c \
	divsf3.c \
	divtf3.c \
	extendsfdf2.c \
	extendsftf2.c \
	extenddftf2.c \
	fixdfsi.c \
	fixdfti.c \
	fixsfsi.c \
	fixsfti.c \
	floatsidf.c \
	floatsisf.c \
	floatunsidf.c \
	floatunsisf.c \
	muldf3.c \
	mulsf3.c \
	multf3.c \
	subdf3.c \
	subsf3.c \
	subtf3.c \
	truncdfsf2.c \
	trunctfdf2.c \
	trunctfsf2.c
.endif

GENERIC_SRCS+=	\
	floatdidf.c \
	floatdisf.c \
	floatdixf.c \
	floatundidf.c \
	floatundisf.c \
	floatundixf.c \
	powidf2.c \
	powisf2.c \
	powitf2.c \
	powixf2.c

.  if ${MKLIBCSOFTFLOAT} != "no" || ${MKSOFTFLOAT} == "no"
GENERIC_SRCS+=	\
	negdf2.c \
	negsf2.c
.  endif
.endif # IEEE 754 only machines

.if ${LIBC_MACHINE_ARCH} != "m68k"
GENERIC_SRCS+= \
	fixxfdi.c
.endif


.if ${LIBC_MACHINE_CPU} == "aarch64" && ${LIBC_SOFTFLOAT3:Uno} == "no"
GENERIC_SRCS+= \
	comparetf2.c
LINTFLAGS.comparetf2.c += -X 132
.endif

GENERIC_SRCS+= \
	fixunsdfti.c \
	fixunssfti.c \
	fixunsxfti.c \
	fixxfti.c \
	floattidf.c \
	floattisf.c \
	floattixf.c \
	floatuntidf.c \
	floatuntisf.c \
	floatuntixf.c

# These have h/w instructions which are always used.
.if ${LIBC_MACHINE_ARCH} != "alpha" && ${LIBC_MACHINE_CPU} != "aarch64" \
    && ${LIBC_MACHINE_CPU} != "powerpc" && ${LIBC_MACHINE_CPU} != "or1k"
GENERIC_SRCS+= \
	clzsi2.c
.endif

# These have h/w instructions which are always used.
.if ${LIBC_MACHINE_ARCH} != "alpha" && ${LIBC_MACHINE_ARCH} != "vax" \
    && ${LIBC_MACHINE_CPU} != "aarch64" && ${LIBC_MACHINE_CPU} != "powerpc" \
    && ${LIBC_MACHINE_CPU} != "or1k"
GENERIC_SRCS+= \
	ctzsi2.c
.endif

# These have h/w instructions which are always used.
.if ${LIBC_MACHINE_ARCH} != "alpha" && ${LIBC_MACHINE_CPU} != "powerpc" \
    && ${LIBC_MACHINE_CPU} != "aarch64" && ${LIBC_MACHINE_ARCH} != "vax"
GENERIC_SRCS+= \
	divmodsi4.c \
	divsi3.c \
	modsi3.c \
	udivmodsi4.c \
	umodsi3.c

. if ${LIBC_MACHINE_CPU} != "sh3"
# On sh3 __udivsi3 is gcc "millicode" with special calling convention
# (less registers clobbered than usual).  Each DSO that needs it gets
# its own hidden copy from libgcc.a.
GENERIC_SRCS+= \
	udivsi3.c
. endif
.endif


GENERIC_SRCS+= \
	absvdi2.c \
	addvdi3.c \
	mulodi4.c \
	mulvdi3.c \
	negvdi2.c \
	paritydi2.c \
	popcountdi2.c \
	subvdi3.c

# These have h/w instructions which are always used.
.if ${LIBC_MACHINE_ARCH} != "alpha" && ${LIBC_MACHINE_CPU} != "powerpc64" \
    && ${LIBC_MACHINE_CPU} != "aarch64" && ${LIBC_MACHINE_CPU} != "or1k"
GENERIC_SRCS+= \
	clzdi2.c \
	ctzdi2.c \
	ffsdi2.c
.endif

# Don't need these on 64-bit machines.
.if empty(LIBC_MACHINE_ARCH:M*64*) && ${LIBC_MACHINE_ARCH} != "alpha"
GENERIC_SRCS+= \
	cmpdi2.c \
	ashldi3.c \
	ashrdi3.c \
	divdi3.c \
	divmoddi4.c \
	lshrdi3.c \
	moddi3.c \
	muldi3.c \
	negdi2.c \
	ucmpdi2.c \
	udivdi3.c \
	udivmoddi4.c \
	umoddi3.c
.endif

# No profile runtime (lib/profile): upstream builds it hidden, into
# each instrumented program, which finds its own counters through its
# own sections; a copy in libc.so served no program.  clang links it
# as libclang_rt.profile.a, installed with clang.

.if ${LIBC_MACHINE_ARCH} == "powerpc" || ${LIBC_MACHINE_ARCH} == "powerpc64"
GENERIC_SRCS+= \
	fixtfdi.c \
	fixunstfdi.c \
	floatditf.c \
	floatunditf.c \
	gcc_qadd.c \
	gcc_qdiv.c \
	gcc_qmul.c \
	gcc_qsub.c
.endif

.if ${LIBC_MACHINE_CPU} == "aarch64"
GENERIC_SRCS+= \
	clear_cache.c \
	fixdfti.c \
	fixsfti.c
LINTFLAGS.fixdfti.c += -X 132,309
. if ${LIBC_SOFTFLOAT3:Uno} == "no"
GENERIC_SRCS+= \
	addtf3.c \
	divtf3.c \
	multf3.c \
	subtf3.c \
	trunctfsf2.c \
	trunctfdf2.c \
	fixtfsi.c \
	fixtfdi.c \
	extendsftf2.c \
	extenddftf2.c \
	floatunsitf.c \
	floatunditf.c \
	floatsitf.c \
	floatditf.c
LINTFLAGS.addtf3.c += -X 132
LINTFLAGS.divtf3.c += -X 132
LINTFLAGS.extenddftf2.c += -X 117,132
LINTFLAGS.extendsftf2.c += -X 117,132
LINTFLAGS.fixtfdi.c += -X 132
LINTFLAGS.fixtfsi.c += -X 132
LINTFLAGS.floatditf.c += -X 132
LINTFLAGS.floatsitf.c += -X 132
LINTFLAGS.floatunsitf.c += -X 132
LINTFLAGS.floatunditf.c += -X 132
LINTFLAGS.multf3.c += -X 132
LINTFLAGS.subtf3.c += -X 132
LINTFLAGS.trunctfdf2.c += -X 117,132
LINTFLAGS.trunctfsf2.c += -X 117,132
. endif
.endif

.if ${LIBC_MACHINE_ARCH} == "powerpc" || ${LIBC_MACHINE_ARCH} == "powerpc64"
GENERIC_SRCS+= \
	clear_cache.c
.endif

.if ${LIBC_MACHINE_ARCH} == "sparc" || ${LIBC_MACHINE_ARCH} == "sparc64"
GENERIC_SRCS+= \
	clear_cache.c
.endif

.if ${LIBC_MACHINE_CPU} == "arm"
.if !empty(LIBC_MACHINE_ARCH:Mearm*)
GENERIC_SRCS+= \
	aeabi_idivmod.S \
	aeabi_ldivmod.S \
	aeabi_uidivmod.S \
	aeabi_uldivmod.S
.endif
GENERIC_SRCS+= \
	clear_cache.c
# These are in the assembler files of the other function (upstream's
# crt_supersedes): __subsf3 in addsf3.S, __subdf3 in adddf3.S and
# __floatundisf in floatdisf.S.
GENERIC_SRCS:=	${GENERIC_SRCS:Nsubsf3.c:Nsubdf3.c:Nfloatundisf.c}
# Not yet, overlaps with softfloat
#	aeabi_dcmp.S \
#	aeabi_fcmp.S
# Not yet, requires ARMv6
#GENERIC_SRCS+= \
#	bswapdi2.S \
#	bswapsi2.S
.endif

# On x86_64 libc takes the builtins from the list of upstream's build of
# them (sys/external/bsd/compiler_rt/builtins/, vendor cmake -c), as
# upstream compiles them; the lists above serve the other architectures,
# also those that have such a list for clang's static archive
# (external/bsd/compiler_rt/builtins): taking libc's from it changes
# what libc exports.  Not taken, as nothing on NetBSD calls them from
# libc:
# - Darwin's: apple_versioning.c, os_version_check.c, eprintf.c;
# - emutls.c: NetBSD has native TLS;
# - enable_execute_stack.c, trampoline_setup.c, clear_cache.c: the
#   compilers emit no calls to them on these architectures;
# - the single- and double-precision arithmetic the hardware does
#   (add, sub, mul, div, compare, extend, trunc, fix and float of sf
#   and df): soft-float only;
# - the complex arithmetic: libm's, from its own list; muldc3.c, which
#   libc has always exported, stays;
# - gcc_personality_v0.c where libgcc_eh provides the unwinder;
# - on x86_64, the 64-bit integer arithmetic, byte swaps and ffs, which
#   it does in instructions: only 32-bit targets call these;
# - cpu_model's x86.c (__cpu_model, __cpu_indicator_init, for
#   __builtin_cpu_supports and target_clones): upstream makes them
#   hidden so that each program carries its own copy, which a shared
#   libc cannot give; clang links them from that archive.
LIBC_BUILTINS_LIST.x86_64=	yes
.if ${LIBC_BUILTINS_LIST.${LIBC_MACHINE_ARCH}:Uno} == "yes"
BUILTINS_SRCDIR=	${COMPILER_RT_DIR}/dist
.include "${COMPILER_RT_DIR}/builtins/${LIBC_MACHINE_ARCH}.mk"
GENERIC_SRCS=
LIBC_BUILTINS_NOT=	apple_versioning.c os_version_check.c eprintf.c \
	emutls.c enable_execute_stack.c trampoline_setup.c clear_cache.c \
	add[sd]f3.c sub[sd]f3.c mul[sd]f3.c div[sd]f3.c compare[sd]f2.c \
	extendsfdf2.c truncdfsf2.c fix[sd]fsi.c floatsi[sd]f.c \
	floatunsi[sd]f.c \
	mulsc3.c mulxc3.c multc3.c div[dsxt]c3.c
.if ${HAVE_LIBGCC_EH} != "no"
LIBC_BUILTINS_NOT+=	gcc_personality_v0.c
.endif
.if ${LIBC_SOFTFLOAT3:Uno} != "no"
# The binary128 operations come from SoftFloat (softfloat3/).
LIBC_BUILTINS_NOT+=	addtf3.c subtf3.c multf3.c divtf3.c comparetf2.c \
	extendsftf2.c extenddftf2.c extendxftf2.c extendhftf2.c \
	trunctfsf2.c trunctfdf2.c trunctfxf2.c trunctfhf2.c trunctfbf2.c \
	fixtfsi.c fixtfdi.c fixtfti.c fixunstfsi.c fixunstfdi.c fixunstfti.c \
	floatsitf.c floatditf.c floattitf.c floatunsitf.c floatunditf.c \
	floatuntitf.c
.endif
.if ${LIBC_MACHINE_ARCH} == "x86_64"
LIBC_BUILTINS_NOT+=	ashldi3.c ashrdi3.c lshrdi3.c cmpdi2.c ucmpdi2.c \
	divdi3.c moddi3.c muldi3.c udivdi3.c umoddi3.c udivmoddi4.c \
	divmoddi4.c negdi2.c bswapsi2.c bswapdi2.c ffssi2.c x86.c
.endif
.for suf in .S .c
.PATH${suf}:	${BUILTINS_PATH${suf}}
.endfor
# Upstream's flags, but exported from libc where upstream builds them
# hidden for its static archive; without its options for C++, its
# clang-only warning options (libc may be built by GCC) and
# -fomit-frame-pointer (the profiled libc, -pg, keeps them), and with the
# warnings relaxed as for libc's other compiler-rt sources.
.for src in ${BUILTINS_SRCS:${LIBC_BUILTINS_NOT:@p@N${p}@:ts:}}
SRCS+=	${src}
CPPFLAGS.${src}+=	${BUILTINS_${BUILTINS_SET.${src}}_CPPFLAGS:N-DVISIBILITY_HIDDEN} \
			${BUILTINS_CPPFLAGS.${src}}
COPTS.${src}+=	${BUILTINS_${BUILTINS_SET.${src}}_COPTS:N-fvisibility=hidden:N-fPIC:N-nostdinc++:N-fomit-frame-pointer:N-W*} \
		${BUILTINS_COPTS.${src}}
.  if ${src:E} == "c"
COPTS.${src}+=	-Wno-missing-prototypes -Wno-old-style-definition \
		-Wno-strict-prototypes -Wno-uninitialized -Wno-cast-qual
.  endif
.endfor
# __fe_getround and __fe_raise_inexact serve the builtins only.
COPTS.fp_mode.c+=	-fvisibility=hidden
.endif

# The floating-point environment's helpers (__fe_getround,
# __fe_raise_inexact) that the 128-bit arithmetic (addtf3 and the rest)
# calls: the architecture's own where compiler-rt has one, else its
# generic one (round to nearest).  For the builtins only.  (Upstream's
# list, where it is read, has it already.)
.if ${LIBC_BUILTINS_LIST.${LIBC_MACHINE_ARCH}:Uno} != "yes"
GENERIC_SRCS+=	fp_mode.c
COPTS.fp_mode.c+=	-fvisibility=hidden
.endif

# aarch64's outline atomics, the functions GCC and clang call for an
# atomic operation by default there (-moutline-atomics): __aarch64_cas,
# _swp, _ldadd, _ldclr, _ldeor and _ldset, for each size and memory
# order, using the LSE instructions where the CPU has them.  GCC takes
# them from libgcc; clang, which links none, from here, as does code
# built by GCC and linked by clang (libstdc++.a).  One object each from
# lse.S, as upstream's build makes them, and the CPU model that tells
# them whether there is LSE (aarch64_cpu_model.c, which clang's archive
# of builtins has as well).  (Upstream's list, where it is read, has
# them already.)
.if ${LIBC_MACHINE_CPU} == "aarch64" && \
    ${LIBC_BUILTINS_LIST.${LIBC_MACHINE_ARCH}:Uno} != "yes"
.PATH:	${.PARSEDIR}
SRCS+=	aarch64_cpu_model.c
CPPFLAGS.aarch64_cpu_model.c+=	-I${COMPILER_RT_SRCDIR}/lib/builtins
.for pat in cas swp ldadd ldclr ldeor ldset
.  for size in 1 2 4 8 ${pat:Mcas:C/.+/16/}
.    for model in 1 2 3 4 5
outline_atomic_${pat}${size}_${model}.S:
	${_MKTARGET_CREATE}
	printf '#define L_${pat}\n#define SIZE ${size}\n#define MODEL ${model}\n#define HAS_ASM_LSE 1\n#include "aarch64/lse.S"\n' > ${.TARGET}
SRCS+=	outline_atomic_${pat}${size}_${model}.S
CPPFLAGS.outline_atomic_${pat}${size}_${model}.S+= \
	-I${COMPILER_RT_SRCDIR}/lib/builtins
CLEANFILES+=	outline_atomic_${pat}${size}_${model}.S
.    endfor
.  endfor
.endfor
.endif

# The 80-bit extended format's builtins (*xf*) where long double is
# another: their types as older compiler-rt releases had them, which keeps
# libc's exports (xf_long_double.h).
.if ${LIBC_MACHINE_CPU} != "i386" && ${LIBC_MACHINE_CPU} != "x86_64" && \
    ${LIBC_MACHINE_CPU} != "m68k"
.for src in ${GENERIC_SRCS:M*xf*}
COPTS.${src}+=	-include ${COMPILER_RT_DIR}/xf_long_double.h
.endfor
.endif

.for src in ${GENERIC_SRCS}
.  if exists(${COMPILER_RT_CPU_DIR}/${src:R}.S) || \
      exists(${COMPILER_RT_ARCH_DIR}/${src:R}.S)
SRCS+=	${src:R}.S
.  else
SRCS+=	${src}
.    if ${src:E} != "cc"
COPTS.${src}+=	-Wno-missing-prototypes \
		-Wno-old-style-definition \
		-Wno-strict-prototypes \
		-Wno-uninitialized \
		-Wno-cast-qual
.    endif
.  endif
.if ${MKSOFTFLOAT:Uno} != "no"
COPTS.${src}+=	-D__SOFT_FP__
.endif
.endfor

LINTFLAGS.absvdi2.c += -X 117,351
LINTFLAGS.absvsi2.c += -X 117,351
LINTFLAGS.absvsi3.c += -X 351
LINTFLAGS.absvti2.c += -X 117,351
LINTFLAGS.addvdi3.c += -X 351
LINTFLAGS.addvsi3.c += -X 351
LINTFLAGS.addvti3.c += -X 351
LINTFLAGS.ashlti3.c += -X 351
LINTFLAGS.ashrdi3.c += -X 117 # vax
LINTFLAGS.ashrti3.c += -X 117,351
LINTFLAGS.clzdi2.c += -X 351
LINTFLAGS.clzsi2.c += -X 351
LINTFLAGS.cmpti2.c += -X 351
LINTFLAGS.crtzi.c += -X 351
LINTFLAGS.crzdi2.c += -X 351
LINTFLAGS.ctzdi2.c += -X 351
LINTFLAGS.ctzsi2.c += -X 351
LINTFLAGS.ctzti2.c += -X 351
LINTFLAGS.divdi3.c += -X 117 # vax
LINTFLAGS.divmodsi4.c += -X 351
LINTFLAGS.divsi3.c += -X 117
LINTFLAGS.divtc3.c += -X 351	# ppc
LINTFLAGS.divti3.c += -X 117,351
LINTFLAGS.dlfcn_elf.c += -X 351
LINTFLAGS.ffsdi2.c += -X 132,351
LINTFLAGS.ffsti2.c += -X 132,351
LINTFLAGS.fixdfdi.c += -X 132,309,351
LINTFLAGS.fixdfsi.c += -X 132
LINTFLAGS.fixsfdi.c += -X 132,351
LINTFLAGS.fixunsdfdi.c += -X 132,309,351
LINTFLAGS.fixunsdfsi.c += -X 132,309,351
LINTFLAGS.fixunsdfti.c += -X 132,309,351
LINTFLAGS.fixunssfdi.c += -X 132,309,351
LINTFLAGS.fixunssfsi.c += -X 132,351
LINTFLAGS.fixunssfti.c += -X 132,351
LINTFLAGS.fixunsxfdi.c += -X 351
LINTFLAGS.fixunsxfsi.c += -X 132,309,351
LINTFLAGS.fixunsxfti.c += -X 132,351
LINTFLAGS.fixxfdi.c += -X 351
LINTFLAGS.fixxfti.c += -X 117,132,351
LINTFLAGS.floatdidf.c += -X 117	# alpha
LINTFLAGS.floatdidf.c += -X 351
LINTFLAGS.floatdisf.c += -X 117	# alpha
LINTFLAGS.floatdisf.c += -X 351
LINTFLAGS.floatdixf.c += -X 117	# alpha
LINTFLAGS.floatdixf.c += -X 351
LINTFLAGS.floattidf.c += -X 117,122,141,267,351
LINTFLAGS.floattisf.c += -X 117,351
LINTFLAGS.floattisf.c += -X 117,351
LINTFLAGS.floattixf.c += -X 117,122,351
LINTFLAGS.floattixf.c += -X 141	# alpha
LINTFLAGS.floatuntidf.c += -X 122,141,267,351
LINTFLAGS.floatuntisf.c += -X 351
LINTFLAGS.floatuntixf.c += -X 122,351
LINTFLAGS.floatuntixf.c += -X 141 # alpha
LINTFLAGS.gcc_personality_v0.c += -X 132,193,231
LINTFLAGS.int_util.c += -X 231
LINTFLAGS.lshrti3.c += -X 351
LINTFLAGS.moddi3.c += -X 117 # vax
LINTFLAGS.modsi3.c += -X 117,351
LINTFLAGS.modti3.c += -X 117,351
LINTFLAGS.muldc3.c += -X 117,351
LINTFLAGS.mulodi4.c += -X 117,351
LINTFLAGS.mulosi4.c += -X 117,351
LINTFLAGS.muloti4.c += -X 117,351
LINTFLAGS.multi3.c += -X 351
LINTFLAGS.mulvdi3.c += -X 117,351
LINTFLAGS.mulvsi3.c += -X 117,351
LINTFLAGS.mulvti3.c += -X 117,351
LINTFLAGS.negdf2.c += -X 309,351
LINTFLAGS.negsf2.c += -X 132,351
LINTFLAGS.negti2.c += -X 351
LINTFLAGS.negvdi2.c += -X 141,351
LINTFLAGS.negvsi2.c += -X 141,351
LINTFLAGS.negvti2.c += -X 141,351
LINTFLAGS.parityti2.c += -X 351
LINTFLAGS.popcountdi2.c += -X 351
LINTFLAGS.popcountsi2.c += -X 351
LINTFLAGS.popcountti2.c += -X 122,132,351
LINTFLAGS.powidf2.c += -X 351
LINTFLAGS.powisf2.c += -X 351
LINTFLAGS.powixf2.c += -X 351
LINTFLAGS.subvdi3.c += -X 351
LINTFLAGS.subvsi3.c += -X 351
LINTFLAGS.subvti3.c += -X 351
LINTFLAGS.ucmpti2.c += -X 351
LINTFLAGS.ucmpti2.c += -X 351
LINTFLAGS.udivmoddi4.c += -X 117 # vax
LINTFLAGS.udivmodti4.c += -X 117,132
LINTFLAGS.udivsi3.c += -X 117
LINTFLAGS.udivti3.c += -X 351
LINTFLAGS.umodsi3.c += -X 351
LINTFLAGS.umodti3.c += -X 351
LINTFLAGS.gcc_personality_v0.c += ${${ACTIVE_CC} == "clang":? -X 298:}

.include "${COMPILER_RT_DIR}/abi.mk"
