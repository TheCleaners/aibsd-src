#	$NetBSD: Makefile,v 1.2 2019/08/25 06:06:48 kamil Exp $

# clang's runtimes (the sanitizers, libFuzzer, XRay, the profile
# runtime), generated per architecture from compiler-rt's own build:
# see sys/external/bsd/compiler_rt/import.conf.

.include <bsd.own.mk>

# builtins/ has the archive of compiler support functions clang links
# after libc, for the ports whose list of them is read; a compat build
# makes that alone, for the compat libraries' port.

.if defined(MLIBDIR)
RT_ARCH=	${LIBC_MACHINE_ARCH}
.else
RT_ARCH=	${MACHINE_ARCH}
.endif

.if exists(${NETBSDSRCDIR}/sys/external/bsd/compiler_rt/builtins/${RT_ARCH}.mk)
SUBDIR+=	builtins
.endif
.if !defined(MLIBDIR) && exists(${.CURDIR}/${MACHINE_ARCH}/Makefile)
SUBDIR+=	${MACHINE_ARCH}
.endif

.include <bsd.buildinstall.mk>
.include <bsd.subdir.mk>
