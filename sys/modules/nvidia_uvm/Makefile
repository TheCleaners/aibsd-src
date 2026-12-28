#	$NetBSD$

.include "../Makefile.inc"

# nvidia_uvm: the memory manager of NVIDIA's compute libraries, on top
# of nvidia.  uvm_common.c is GPLv2: only built with MKDRM_GPL.

KMOD=		nvidia_uvm
MKLDSCRIPT=	yes	# link sets: static initializers, init calls

WARNS=		3

.PATH:		${S}/external/mit/nvidia-open/nvidia-uvm
SRCS+=		nvidia_uvm_netbsd.c
NV_GLUE_SRCS=	uvm_glue.c
NV_GLUE_H=	nvidia_glue.h
NV_GLUE_H.nv-kthread-q.c=	nvidia_rm_glue.h

.include "srcs.mk"

NV_OPEN_CPPFLAGS=	-DKBUILD_MODNAME_ID=nvidia_uvm \
			-DNV_FILESYSTEM_ACCESS_AVAILABLE=1 \
			-DCONFIG_PROC_FS=1 \
			-I${NVIDIA_OPEN}/dist/kernel-open/nvidia-uvm

.include "${S}/external/mit/nvidia-open/nvidia.mk"

.include <bsd.kmodule.mk>
