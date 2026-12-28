#	$NetBSD$

.include <bsd.own.mk>

KMOD=		linux_ioctl_tester
KMODULEDIR=	${TESTSBASE}/modules/${KMOD}

SRCS=		linux_ioctl_tester.c

CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/common/include
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/drm2/include
CPPFLAGS+=	-DKBUILD_MODNAME_ID=${KMOD}

WARNS=		3	# as the DRM modules: compat headers
ATFFILE=	no
NOMAN=		# defined

.include <bsd.test.mk>
.include <bsd.kmodule.mk>
