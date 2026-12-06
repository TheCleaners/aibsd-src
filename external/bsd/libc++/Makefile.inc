#	$NetBSD: Makefile.inc,v 1.2 2021/05/30 01:56:59 joerg Exp $

.include <bsd.own.mk>

# These LLVM 13 build files cannot build the LLVM 23 sources now under
# dist/; generated ones replace them (T1 steps 2 to 4 of the LLVM 23
# plan).  Until then the branch builds without LLVM: -c gcc, and
# MKLLVM=no MKLLVMRT=no MKLIBCXX=no (X11 builds turn MKLLVMRT on).
.error ${.PARSEDIR}: LLVM 13 build files; set MKLLVM=no MKLLVMRT=no MKLIBCXX=no

LIBCXXRT_SRCDIR:=	${.PARSEDIR}/dist/libcxxrt
LIBCXX_SRCDIR:=		${NETBSDSRCDIR}/external/apache2/llvm/dist/libcxx
