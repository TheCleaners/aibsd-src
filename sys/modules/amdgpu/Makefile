#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# amdgpu: Linux's driver from dist/drm/amd, with the autoconf
# attachment in amdgpu_netbsd.c.  The sources, include paths and Linux's
# per-file flags are generated from amdgpu's Kbuild makefiles by
# sys/external/bsd/drm2/kbuild2netbsd -m amdgpu (srcs.mk).

KMOD=	amdgpu
IOCONF=	amdgpu.ioconf
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3

# XXX No CTF (DTrace type data) for amdgpu: ctfmerge crashes (runaway
# recursion in its type comparison) merging amdgpu's objects.  See the
# Backlog (build tooling).
MKCTF=	no

CPPFLAGS+=	-DKBUILD_MODNAME_ID=amdgpu
CPPFLAGS+=	-include ${S}/external/bsd/drm2/amdgpu/kconfig_amdgpu.h

# Linux's CC_FLAGS_FPU, for DC's floating-point code, which runs between
# kernel_fpu_begin and kernel_fpu_end.
.if ${MACHINE_ARCH} == "x86_64" || ${MACHINE_ARCH} == "i386"
AMDGPU_CC_FLAGS_FPU=	-msse -msse2 -mhard-float
.endif

.PATH:	${S}/external/bsd/drm2/amdgpu
SRCS+=	amdgpu_netbsd.c
# It compiles amdgpu's headers, which want Linux's warning profile.
COPTS.amdgpu_netbsd.c+=	${DRM_LINUX_CWARNFLAGS}

.include "srcs.mk"

.include <bsd.kmodule.mk>
