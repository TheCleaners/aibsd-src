#	$NetBSD$
#
# Copyright (c) 2026 The aiBSD contributors
# SPDX-License-Identifier: BSD-2-Clause
#
# libclang_rt.builtins-<arch>.a: compiler-rt's builtins, the functions
# clang's code calls for what the processor has no instructions for, as
# upstream builds them, from the lists read from its build
# (sys/external/bsd/compiler_rt/builtins, see import.conf there).  libc
# has most of them; clang links this archive after libc for the rest,
# above all for what each program and shared library must have a hidden
# copy of its own of: the CPU model __builtin_cpu_supports and
# target_clones read.  In a compat build, the compat libraries' port's.

# Built as the other runtimes, by the clang they belong to.
UNSUPPORTED_COMPILER.gcc=
UNSUPPORTED_COMPILER.pcc=
AVAILABLE_COMPILER=	clang

.include <bsd.init.mk>

.if defined(MLIBDIR)
RT_ARCH=	${LIBC_MACHINE_ARCH}
.else
RT_ARCH=	${MACHINE_ARCH}
.endif

LIB=		clang_rt.builtins-${RT_ARCH}
MKPIC=		no
MKPROFILE=	no
NOLINT=
MAN=
# Upstream's warning options, for upstream's sources.
NOGCCERROR=	yes
NOCLANGERROR=	yes

# In clang's resource directory, where its driver looks for it, for
# every ABI.
LIBDIR=		/usr/lib/llvm-23/lib/clang/23/lib/netbsd

COMPILER_RT_DIR=	${NETBSDSRCDIR}/sys/external/bsd/compiler_rt
BUILTINS_SRCDIR=	${COMPILER_RT_DIR}/dist
.include "${COMPILER_RT_DIR}/builtins/${RT_ARCH}.mk"
.for suf in .S .c .cpp
.PATH${suf}:	${BUILTINS_PATH${suf}}
.endfor

BUILTINS_NOT=		# nothing
.if ${RT_ARCH} == "aarch64"
# Upstream's CPU model has no code for NetBSD: in its place libc's for
# the outline atomics, and the rest of it here.
BUILTINS_NOT+=		aarch64.c
_RT_CPU_MODEL=		aarch64_cpu_model.c aarch64_fmv.c
.PATH.c:	${NETBSDSRCDIR}/lib/libc/compiler_rt
SRCS+=		${_RT_CPU_MODEL}
.  for src in ${_RT_CPU_MODEL}
CPPFLAGS.${src}+=	${BUILTINS_C_CPPFLAGS} \
			-I${BUILTINS_SRCDIR}/compiler-rt/lib/builtins
COPTS.${src}+=		${BUILTINS_C_COPTS}
.  endfor
.endif

.for src in ${BUILTINS_SRCS:${BUILTINS_NOT:@p@N${p}@:ts:}}
SRCS+=			${src}
CPPFLAGS.${src}+=	${BUILTINS_${BUILTINS_SET.${src}}_CPPFLAGS} \
			${BUILTINS_CPPFLAGS.${src}}
COPTS.${src}+=		${BUILTINS_${BUILTINS_SET.${src}}_COPTS} \
			${BUILTINS_COPTS.${src}}
# A source compiled under several names (aarch64's outline atomics).
.  if defined(BUILTINS_FILE.${src})
${src}:
	${_MKTARGET_CREATE}
	echo '#include "${BUILTINS_FILE.${src}}"' > ${.TARGET}
CPPFLAGS.${src}+=	-I${BUILTINS_SRCDIR}
CLEANFILES+=		${src}
.  endif
.endfor

.if ${RT_ARCH} == "i386"
# The list is read with -msse2, for the conversions of _Float16 and
# __bf16: types only SSE2 code has, returned in its registers.  The rest
# is for any processor the port runs on.
.  for src in ${BUILTINS_SRCS:M*.c:N*hf*:N*bf*}
COPTS.${src}:=		${COPTS.${src}:N-msse2}
.  endfor
.endif

.include <bsd.lib.mk>
