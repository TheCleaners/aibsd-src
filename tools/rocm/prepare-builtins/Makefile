#	$NetBSD$

HOSTPROG=	prepare-builtins
SRCS=		prepare-builtins.cpp
LLVM_LIBS_USED=	BitWriter Analysis ProfileData Symbolize \
		DebugInfoBTF DebugInfoPDB DebugInfoMSF \
		DebugInfoCodeView DebugInfoGSYM DebugInfoDWARF \
		Object TextAPI MCParser IRReader AsmParser MC \
		DebugInfoDWARFLowLevel FrontendHLSL BitReader Core \
		Remarks BitstreamReader BinaryFormat TargetParser \
		Support

.include <bsd.init.mk>

.PATH:		${ROCMSRCDIR}/device-libs/utils/prepare-builtins

.include <bsd.hostprog.mk>
