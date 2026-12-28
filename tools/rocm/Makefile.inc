#	$NetBSD$

.include <bsd.own.mk>

ROCMSRCDIR=	${X11SRCDIR}/external/mit/rocm-llvm/dist
LLVMSRCDIR=	${NETBSDSRCDIR}/external/apache2/llvm/dist
LLVMHOST=	${NETBSDSRCDIR}/external/apache2/llvm/host
.if !defined(LLVMHOSTOBJ)
LLVMHOSTOBJ!=	cd ${LLVMHOST} && ${PRINTOBJDIR}
.endif

.for l in z zstd
.if !defined(IMPORT_LIB.${l})
IMPORT_LIB.${l}!=	cd ${NETBSDSRCDIR}/tools/lib${l} && ${PRINTOBJDIR}
IMPORT_LIB.${l}:=	${IMPORT_LIB.${l}}/lib${l}.a
.endif
.endfor

# What the build host has, as tools/llvm found it.
.-include "${LLVMHOSTOBJ}/config/probes.mk"

HOSTPROGNAME=	${_TOOL_PREFIX}${HOSTPROG}
HOST_BINDIR=	${TOOLDIR}/bin
MAN=
NOGCCERROR=	yes
NOCLANGERROR=	yes

HOST_CPPFLAGS+=	-D__STDC_CONSTANT_MACROS -D__STDC_FORMAT_MACROS \
		-D__STDC_LIMIT_MACROS -DNDEBUG -D_GNU_SOURCE \
		-I${LLVMHOSTOBJ}/libLLVMLinker/include \
		-I${LLVMHOSTOBJ}/config/include \
		-I${LLVMHOST}/kept/include -I${LLVMSRCDIR}/llvm/include
HOST_CXXFLAGS+=	-std=c++17 -fno-exceptions -fno-rtti -funwind-tables

# In link order: what llvm-config --link-static --libs prints for
# LLVM_LIBS_USED.
.for l in ${LLVM_LIBS_USED}
LDADD+=		${LLVMHOSTOBJ}/libLLVM${l}/libLLVM${l}.a
DPADD+=		${LLVMHOSTOBJ}/libLLVM${l}/libLLVM${l}.a
.endfor
.for l in z zstd
LDADD+=		${IMPORT_LIB.${l}}
DPADD+=		${IMPORT_LIB.${l}}
.endfor
LDADD+=		${LLVMHOSTOBJ}/libLLVMDemangle/libLLVMDemangle.a
.if ${HAVE_LIBRT:U0} == 1
LDADD+=		-lrt
.endif
.if ${HAVE_LIBDL:U0} == 1
LDADD+=		-ldl
.endif
LDADD+=		-lm
HOST_LINK.c=	${HOST_LINK.cc}

realinstall: ${HOST_BINDIR}/${HOSTPROGNAME}
${HOST_BINDIR}/${HOSTPROGNAME}: ${HOSTPROG} .PHONY
	${_MKTARGET_INSTALL}
	mkdir -p ${HOST_BINDIR}
	${HOST_INSTALL_FILE} -m ${BINMODE} ${HOSTPROG} ${.TARGET}
