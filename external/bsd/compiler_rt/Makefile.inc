#	$NetBSD: Makefile.inc,v 1.1 2021/09/21 20:34:37 christos Exp $

# These LLVM 13 build files cannot build the LLVM 23 sources now under
# dist/; generated ones replace them (T1 steps 2 to 4 of the LLVM 23
# plan).  Until then the branch builds without LLVM: -c gcc, and
# MKLLVM=no MKLLVMRT=no MKLIBCXX=no (X11 builds turn MKLLVMRT on).
.error ${.PARSEDIR}: LLVM 13 build files; set MKLLVM=no MKLLVMRT=no MKLIBCXX=no

TOPDIR:=	${.PARSEDIR}/../../../sys/external/bsd/compiler_rt/dist/compiler-rt
COMPILER_RT:=	${.PARSEDIR}

CLANG_VER!=    cd ${COMPILER_RT}/../../apache2/llvm && ${MAKE} -V LLVM_VERSION
