#	$NetBSD$

.include "../Makefile.inc"

# nvidia_drm: the DRM device of NVIDIA's own driver, on top of
# nvidia_modeset.

KMOD=		nvidia_drm
MKLDSCRIPT=	yes	# link sets: static initializers, init calls

WARNS=		3

.PATH:		${S}/external/mit/nvidia-open/nvidia-drm
SRCS+=		nvidia_drm_netbsd.c
NV_GLUE_H=	nvidia_drm_glue.h

.include "srcs.mk"

NV_OPEN_CPPFLAGS=	-DKBUILD_MODNAME_ID=nvidia_drm \
			-DNV_BUILD_MODULE_INSTANCES=0 \
			-DNVKMS_CONFIG_FILE_SUPPORTED=0 -DNV_LINUX \
			-I${NVIDIA_OPEN}/dist/kernel-open/nvidia-drm

.include "${S}/external/mit/nvidia-open/nvidia.mk"

.include <bsd.kmodule.mk>
