#	$NetBSD: Makefile,v 1.2 2021/05/30 01:56:45 joerg Exp $

.include <bsd.init.mk>

# The generated build of LLVM for the installed system, under
# /usr/lib/llvm-23: LLVM itself with MKLLVMRT, clang and lld with it
# with MKLLVM (target/Makefile chooses).  One generated tree for the
# ports it is generated for (target/arches; <bsd.own.mk> turns the
# switches off elsewhere).  The tools build makes host/; MKLIBCXX
# builds runtimes/.  openmp/ is built with MKLLVM (its Makefile
# chooses); a compat build takes it from compat/compatsubdir.mk.
# On the 64-bit ports, offload/ and ompdevice/ are its offloading runtime,
# for the host and for the GPU; offload/ links libLLVM.so and libomp.so
# from the DESTDIR, so it follows their installation.
.if ${MKLLVMRT} != "no"
.if defined(MLIBDIR)
# A compat build: libLLVM.so alone (target's MLIBDIR branch).
SUBDIR+=	target
.else
SUBDIR+=	target alternatives openmp
.if ${MACHINE_ARCH} == "x86_64" || ${MACHINE_ARCH} == "aarch64"
.if ${MKLLVM} != "no"
SUBDIR+=	ompdevice
.endif
SUBDIR+=	.WAIT offload
.endif
.endif
.endif

# build_install, for the top level's do-llvm.
.include <bsd.buildinstall.mk>
.include <bsd.subdir.mk>
