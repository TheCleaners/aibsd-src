#	$NetBSD$

.include "../Makefile.inc"

# nvidia: NVIDIA's own open driver, its resource manager.  It has the
# card (nvidia/nvidia_netbsd.c is the autoconf attachment); the other
# nvidia_* modules are on top of it.  See
# sys/external/mit/nvidia-open/README.

KMOD=		nvidia
IOCONF=		nvidia.ioconf
MKLDSCRIPT=	yes	# link sets: static initializers, init calls

WARNS=		3

.PATH:		${S}/external/mit/nvidia-open/nvidia
SRCS+=		nvidia_netbsd.c
NV_GLUE_SRCS=	nv_glue.c
NV_GLUE_H=	nvidia_rm_glue.h

.include "srcs.mk"

NV_OPEN_CPPFLAGS=	-DKBUILD_MODNAME_ID=nvidia \
			-DNV_FILESYSTEM_ACCESS_AVAILABLE=0 \
			-I${NVIDIA_OPEN}/dist/kernel-open/nvidia \
			-I${NVIDIA_OPEN}/dist/kernel-open/nvidia-uvm

NV_CORE_LDSCRIPT=	${NV_CORE_DIR}/nv-kernel.ld
NV_CORE_KEEP=		rm_* nv_get_hypervisor_type

.include "${S}/external/mit/nvidia-open/nvidia.mk"

.include <bsd.kmodule.mk>
