#	$NetBSD: Makefile,v 1.2 2021/05/30 01:56:45 joerg Exp $

.include <bsd.init.mk>

# The generated build of LLVM for the installed system, under
# /usr/lib/llvm-23: LLVM itself with MKLLVMRT, clang and lld with it
# with MKLLVM (target/Makefile chooses).  It is generated for x86_64
# so far; aarch64 and i386 follow with their configurations.  The tools
# build makes host/; MKLIBCXX builds runtimes/.
.if ${MKLLVMRT} != "no" && ${MACHINE_ARCH} == "x86_64"
SUBDIR+=	target alternatives
.endif

# build_install, for the top level's do-llvm.
.include <bsd.buildinstall.mk>
.include <bsd.subdir.mk>
