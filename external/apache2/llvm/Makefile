#	$NetBSD: Makefile,v 1.2 2021/05/30 01:56:45 joerg Exp $

.include <bsd.init.mk>

# The generated build of LLVM for the installed system, under
# /usr/lib/llvm-23: LLVM itself with MKLLVMRT, clang and lld with it
# with MKLLVM (target/Makefile chooses).  One generated tree for the
# ports it is generated for (target/arches; <bsd.own.mk> turns the
# switches off elsewhere).  The tools build makes host/; MKLIBCXX
# builds runtimes/.  openmp/ is built with MKLLVM (its Makefile
# chooses); a compat build takes it from compat/compatsubdir.mk.
.if ${MKLLVMRT} != "no"
.if defined(MLIBDIR)
# A compat build: libLLVM.so alone (target's MLIBDIR branch).
SUBDIR+=	target
.else
SUBDIR+=	target alternatives openmp
.endif
.endif

# build_install, for the top level's do-llvm.
.include <bsd.buildinstall.mk>
.include <bsd.subdir.mk>
