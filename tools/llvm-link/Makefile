#	$NetBSD$
#
# LLVM's llvm-link, which merges bitcode: the GPU libraries of ROCm
# (external/mit/xorg/lib/rocm/device-libs) and of OpenMP
# (external/apache2/llvm/ompdevice) are made with it.  It links the
# libraries tools/llvm built.

HOSTPROG=	llvm-link
SRCS=		llvm-link.cpp
LLVM_LIBS_USED=	ipo Instrumentation Vectorize SandboxIR \
		FrontendOpenMP FrontendDirective FrontendAtomic \
		FrontendOffloading ObjectYAML ScalarOpts \
		InstCombine AggressiveInstCombine Linker \
		TransformUtils BitWriter Analysis ProfileData \
		Symbolize DebugInfoBTF DebugInfoPDB DebugInfoMSF \
		DebugInfoCodeView DebugInfoGSYM DebugInfoDWARF \
		Object TextAPI MCParser IRReader AsmParser MC \
		DebugInfoDWARFLowLevel FrontendHLSL BitReader Core \
		Remarks BitstreamReader BinaryFormat TargetParser \
		Support

.include <bsd.init.mk>

.include "${.CURDIR}/../Makefile.llvmhostprog"

.PATH:		${LLVMSRCDIR}/llvm/tools/llvm-link

.include <bsd.hostprog.mk>
