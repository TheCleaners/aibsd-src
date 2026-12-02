#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# radeon: Linux's driver for AMD/ATI GPUs from R100 to GCN 1.1, with the
# autoconf attachment in radeon_netbsd.c.  The sources, include paths
# and Linux's per-file flags are generated from radeon's Makefile by
# sys/external/bsd/drm2/kbuild2netbsd -m radeon (srcs.mk).

KMOD=	radeon
IOCONF=	radeon.ioconf
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3

CPPFLAGS+=	-DKBUILD_MODNAME_ID=radeon
CPPFLAGS+=	-include ${S}/external/bsd/drm2/radeon/kconfig_radeon.h
# The register tables Linux generates at build time (mkregtable.awk).
CPPFLAGS+=	-I${S}/external/bsd/drm2/include/radeon

.PATH:	${S}/external/bsd/drm2/radeon
SRCS+=	radeon_netbsd.c
# It compiles radeon's headers, which want Linux's warning profile.
COPTS.radeon_netbsd.c+=	${DRM_LINUX_CWARNFLAGS}

.include "srcs.mk"

.include <bsd.kmodule.mk>
