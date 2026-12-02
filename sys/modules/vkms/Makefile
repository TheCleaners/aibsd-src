#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# vkms: Linux's virtual KMS driver; see sys/external/bsd/drm2/vkms.

KMOD=	vkms
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3

CPPFLAGS+=	-DKBUILD_MODNAME_ID=vkms
CPPFLAGS+=	-I${S}/external/bsd/drm2/dist/drm/vkms

.PATH:	${S}/external/bsd/drm2/vkms
.PATH:	${S}/external/bsd/drm2/dist/drm/vkms

SRCS+=	vkms_module.c
SRCS+=	vkms_configfs_netbsd.c
# GPL only: the module is built with MKDRM_GPL.
SRCS+=	vkms_drv.c
SRCS+=	vkms_plane.c
SRCS+=	vkms_output.c
SRCS+=	vkms_formats.c
SRCS+=	vkms_crtc.c
SRCS+=	vkms_composer.c
SRCS+=	vkms_writeback.c
SRCS+=	vkms_connector.c
SRCS+=	vkms_config.c
SRCS+=	vkms_colorop.c
SRCS+=	vkms_luts.c
COPTS.vkms_drv.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vkms_plane.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vkms_output.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vkms_formats.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vkms_crtc.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vkms_composer.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vkms_writeback.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vkms_connector.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vkms_config.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vkms_colorop.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.vkms_luts.c+=	${DRM_LINUX_CWARNFLAGS}

.include <bsd.kmodule.mk>
