#	$NetBSD$

.include <bsd.own.mk>

PROG=		clinfo

CPPFLAGS+=	-DCL_TARGET_OPENCL_VERSION=300
CPPFLAGS+=	-I${NETBSDSRCDIR}/external/apache2/opencl-headers/dist

LDADD+=		-lutil
DPADD+=		${LIBUTIL}
PROGDPLIBS+=	OpenCL \
		${NETBSDSRCDIR}/external/apache2/opencl-icd-loader/lib/libOpenCL

.include <bsd.prog.mk>
