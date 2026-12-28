#	$NetBSD$

NOLINT=		yes
WARNS?=	4

.include <bsd.own.mk>

USE_SHLIBDIR=	no
LOADER=		${NETBSDSRCDIR}/external/apache2/opencl-icd-loader
CLHEADERS=	${NETBSDSRCDIR}/external/apache2/opencl-headers
.PATH:		${LOADER}/dist/loader ${LOADER}/dist/loader/linux

LIB=		OpenCL
SRCS=		icd.c icd_dispatch.c icd_dispatch_generated.c icd_trace.c \
		icd_linux.c icd_linux_envvars.c icd_linux_library.c

CPPFLAGS+=	-include ${LOADER}/include/icd_platform_netbsd.h
CPPFLAGS+=	-I${LOADER}/include -I${LOADER}/dist/include
CPPFLAGS+=	-I${LOADER}/dist/loader -I${CLHEADERS}/dist
CPPFLAGS+=	-DCL_TARGET_OPENCL_VERSION=310
CPPFLAGS+=	-DCL_NO_NON_ICD_DISPATCH_EXTENSION_PROTOTYPES
CPPFLAGS+=	-DOPENCL_ICD_LOADER_VERSION_MAJOR=3
CPPFLAGS+=	-DOPENCL_ICD_LOADER_VERSION_MINOR=1
CPPFLAGS+=	-DOPENCL_ICD_LOADER_VERSION_REV=0
CPPFLAGS+=	-DCL_ENABLE_LAYERS -DCL_ENABLE_LOADER_MANAGED_DISPATCH
CPPFLAGS+=	-DCL_SHARED_BUILD

# Functions that only its dispatch tables name.
CWARNFLAGS+=	-Wno-missing-prototypes

VERSION_MAP=	${LOADER}/dist/loader/linux/icd_exports.map
LIBDPLIBS+=	pthread ${NETBSDSRCDIR}/lib/libpthread

FILES=		OpenCL.pc OpenCL-Headers.pc
FILESDIR=	/usr/lib/pkgconfig
FILESBUILD=	yes
CLEANFILES+=	${FILES}

OpenCL.pc: Makefile
	${_MKTARGET_CREATE}
	printf '%s\n' 'Name: OpenCL' \
	    'Description: Khronos OpenCL ICD Loader' \
	    'Requires: OpenCL-Headers' 'Version: 3.0' \
	    'Libs: -lOpenCL' 'Libs.private: -lpthread' > ${.TARGET}

OpenCL-Headers.pc: Makefile
	${_MKTARGET_CREATE}
	printf '%s\n' 'Name: OpenCL-Headers' \
	    'Description: Khronos OpenCL Headers' 'Version: 3.0' \
	    'Cflags:' > ${.TARGET}

.include <bsd.lib.mk>
