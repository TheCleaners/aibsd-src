#
# The parts of the drm2 Linux compatibility layer under test, built as a
# private rump library.  Add sources here as they get tests.
#

.include <bsd.own.mk>

RUMPTOP=	${NETBSDSRCDIR}/sys/rump
.PATH:		${NETBSDSRCDIR}/sys/external/bsd/drm2/linux

LIB=		rumpdev_drm_linux
LIBISPRIVATE=	yes

SRCS=		linux_rbtree.c

# Same include order as files.drmkms_linux.
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/common/include
CPPFLAGS+=	-I${NETBSDSRCDIR}/sys/external/bsd/drm2/include

.include "${RUMPTOP}/Makefile.rump"
.include <bsd.lib.mk>
.include <bsd.klinks.mk>
