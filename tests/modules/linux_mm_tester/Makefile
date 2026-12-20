#	$NetBSD$

.include <bsd.own.mk>

KMOD=		linux_mm_tester
KMODULEDIR=	${TESTSBASE}/modules/${KMOD}

SRCS=		linux_mm_tester.c

CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/common/include
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/drm2/include
CPPFLAGS+=	-DKBUILD_MODNAME_ID=${KMOD}
CPPFLAGS+=	-DVMSWAP		# uvm_swap.h: every kernel has VMSWAP (conf/std)

WARNS=		3	# as the DRM modules: compat headers
ATFFILE=	no
NOMAN=		# defined

.include <bsd.test.mk>
.include <bsd.kmodule.mk>
