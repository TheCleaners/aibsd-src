#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# astdrm: Linux's ast driver for ASPEED server management chips; see
# sys/external/bsd/drm2/astdrm.

KMOD=	astdrm
IOCONF=	astdrm.ioconf
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3

CPPFLAGS+=	-DKBUILD_MODNAME_ID=astdrm

.PATH:	${S}/external/bsd/drm2/astdrm
.PATH:	${S}/external/bsd/drm2/dist/drm/ast

SRCS+=	astdrm_netbsd.c
SRCS+=	ast_2000.c
SRCS+=	ast_2100.c
SRCS+=	ast_2200.c
SRCS+=	ast_2300.c
SRCS+=	ast_2400.c
SRCS+=	ast_2500.c
SRCS+=	ast_2600.c
SRCS+=	ast_cursor.c
SRCS+=	ast_ddc.c
SRCS+=	ast_dp501.c	# GPL only: the module is built with MKDRM_GPL
SRCS+=	ast_dp.c	# GPL only: the module is built with MKDRM_GPL
SRCS+=	ast_drv.c
SRCS+=	ast_mm.c
SRCS+=	ast_mode.c
SRCS+=	ast_post.c
SRCS+=	ast_sil164.c
SRCS+=	ast_vbios.c
SRCS+=	ast_vga.c
COPTS.ast_2000.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_2100.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_2200.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_2300.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_2400.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_2500.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_2600.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_cursor.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_ddc.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_dp501.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_dp.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_drv.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_mm.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_mode.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_post.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_sil164.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_vbios.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.ast_vga.c+=	${DRM_LINUX_CWARNFLAGS}

.include <bsd.kmodule.mk>
