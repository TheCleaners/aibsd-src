#	$NetBSD$

.include "../Makefile.inc"

# nvidia_modeset: NVIDIA's display engine code (NVKMS), on top of nvidia.

KMOD=		nvidia_modeset
MKLDSCRIPT=	yes	# link sets: static initializers, init calls

WARNS=		3

.PATH:		${S}/external/mit/nvidia-open/nvidia-modeset
SRCS+=		nvidia_modeset_netbsd.c
NV_GLUE_H=	nvidia_rm_glue.h

.include "srcs.mk"

NV_OPEN_CPPFLAGS=	-DKBUILD_MODNAME_ID=nvidia_modeset \
			-DNV_BUILD_MODULE_INSTANCES=0 \
			-DNVKMS_CONFIG_FILE_SUPPORTED=0 -DNV_LINUX \
			-I${NVIDIA_OPEN}/dist/kernel-open/nvidia-modeset

NV_CORE_LDSCRIPT=	${NV_CORE_DIR}/nvkms.ld
# The functions in section groups (C++) go into the script's sections.
NV_CORE_LDFLAGS=	--force-group-allocation

.include "${S}/external/mit/nvidia-open/nvidia.mk"

.include <bsd.kmodule.mk>
