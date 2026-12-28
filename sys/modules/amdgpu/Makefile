#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# amdgpu: Linux's driver from dist/drm/amd, with the autoconf
# attachment in amdgpu_netbsd.c.  The sources, include paths and Linux's
# per-file flags are generated from amdgpu's Kbuild makefiles by
# tools/import/vendor generate (srcs.mk).

KMOD=	amdgpu
IOCONF=	amdgpu.ioconf
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3

CPPFLAGS+=	-DKBUILD_MODNAME_ID=amdgpu
CPPFLAGS+=	-include ${S}/external/bsd/drm2/amdgpu/kconfig_amdgpu.h

# Linux's CC_FLAGS_FPU, for DC's floating-point code, which runs between
# kernel_fpu_begin and kernel_fpu_end.
.if ${MACHINE_ARCH} == "x86_64" || ${MACHINE_ARCH} == "i386"
# clang has no -mhard-float for x86; -mno-soft-float undoes the kernel's
# -msoft-float there.
AMDGPU_CC_FLAGS_FPU=	-msse -msse2 \
			${${ACTIVE_CC} == "clang" :? -mno-soft-float : -mhard-float}
.elif ${MACHINE_CPU} == "aarch64"
# The FP and SIMD registers back (the kernel's -march has +nofp+nosimd;
# a later -march wins), without fused multiply-add, as Linux's arm64
# CC_FLAGS_FPU.
AMDGPU_CC_FLAGS_FPU=	-march=armv8-a -ffp-contract=off
.endif

.PATH:	${S}/external/bsd/drm2/amdgpu
SRCS+=	amdgpu_netbsd.c
SRCS+=	amdgpu_topology.c
# It compiles amdgpu's headers, which want Linux's warning profile.
COPTS.amdgpu_netbsd.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.amdgpu_topology.c+=	${DRM_LINUX_CWARNFLAGS}

.include "srcs.mk"

.include <bsd.kmodule.mk>
