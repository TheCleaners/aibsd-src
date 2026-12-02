#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# vgem: Linux's virtual GEM provider, a render node with no hardware;
# see sys/external/bsd/drm2/vgem.

KMOD=	vgem
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3

CPPFLAGS+=	-DKBUILD_MODNAME_ID=vgem

.PATH:	${S}/external/bsd/drm2/vgem
.PATH:	${S}/external/bsd/drm2/dist/drm/vgem

SRCS+=	vgem_module.c
SRCS+=	vgem_drv.c
SRCS+=	vgem_fence.c
COPTS.vgem_drv.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vgem_fence.c+=	${DRM_LINUX_CWARNFLAGS}

.include <bsd.kmodule.mk>
