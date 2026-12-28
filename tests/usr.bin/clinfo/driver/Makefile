#	$NetBSD$

.include <bsd.own.mk>

LIB=		h_cldriver
SRCS=		h_cldriver.c
SHLIB_MAJOR=	1
LIBDIR=		${TESTSBASE}/usr.bin/clinfo
SHLIBDIR=	${LIBDIR}
NODEBUGLIB=	# defined
NOLINT=		# defined
NOMAN=		# defined
NOPICINSTALL=	# defined
NOPROFILE=	# defined
NOSTATICLIB=	# defined

CPPFLAGS+=	-DCL_TARGET_OPENCL_VERSION=300
CPPFLAGS+=	-I${NETBSDSRCDIR}/external/apache2/opencl-headers/dist

.include <bsd.lib.mk>
