#	$NetBSD: Makefile,v 1.2 2019/08/25 06:06:48 kamil Exp $

# clang's runtimes (the sanitizers, libFuzzer, XRay, the profile
# runtime), generated per architecture from compiler-rt's own build:
# see sys/external/bsd/compiler_rt/import.conf.

.include <bsd.own.mk>

.if exists(${.CURDIR}/${MACHINE_ARCH}/Makefile)
SUBDIR+=	${MACHINE_ARCH}
.endif

.include <bsd.buildinstall.mk>
.include <bsd.subdir.mk>
