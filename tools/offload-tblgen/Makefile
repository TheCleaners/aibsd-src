#	$NetBSD$
#
# Copyright (c) 2027 The aiBSD contributors.
# SPDX-License-Identifier: BSD-2-Clause
#
# LLVM's offload-tblgen, which writes the headers of the offloading
# runtime (external/apache2/llvm/offload) from its OffloadAPI.td.  It
# links the libraries tools/llvm built.

HOSTPROG=	offload-tblgen
SRCS=		APIGen.cpp DocGen.cpp EntryPointGen.cpp MiscGen.cpp \
		PrintGen.cpp offload-tblgen.cpp
LLVM_LIBS_USED=	TableGen Support

.include <bsd.init.mk>

.include "${.CURDIR}/../Makefile.llvmhostprog"

.PATH:		${LLVMSRCDIR}/offload/tools/offload-tblgen

.include <bsd.hostprog.mk>
