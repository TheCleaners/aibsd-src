#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# nouveau: Linux's driver for NVIDIA GPUs, with the autoconf attachment
# in nouveau_netbsd.c.  The sources, include paths and Linux's per-file
# flags are generated from nouveau's Kbuild by
# sys/external/bsd/drm2/kbuild2netbsd -m nouveau (srcs.mk).

KMOD=	nouveau
IOCONF=	nouveau.ioconf
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3

CPPFLAGS+=	-DKBUILD_MODNAME_ID=nouveau
CPPFLAGS+=	-include ${S}/external/bsd/drm2/nouveau/kconfig_nouveau.h

.PATH:	${S}/external/bsd/drm2/nouveau
SRCS+=	nouveau_netbsd.c
# It compiles nouveau's headers, which want Linux's warning profile.
COPTS.nouveau_netbsd.c+=	${DRM_LINUX_CWARNFLAGS}

.include "srcs.mk"

.include <bsd.kmodule.mk>
