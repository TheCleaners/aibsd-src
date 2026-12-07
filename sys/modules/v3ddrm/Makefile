#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# v3ddrm: Linux's v3d driver (dist/drm/v3d, GPL only), the 3D core of
# the Raspberry Pi 4 and 5 (V3D 4.2, 7.1); see sys/external/bsd/drm2/v3d.

KMOD=	v3ddrm
IOCONF=	v3ddrm.ioconf
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3

.PATH:	${S}/external/bsd/drm2/v3d
.PATH:	${S}/external/bsd/drm2/dist/drm/v3d

SRCS+=	v3d_netbsd.c

# GPL only: the module is built with MKDRM_GPL.
V3D_SRCS=	v3d_bo.c v3d_drv.c v3d_fence.c v3d_gem.c v3d_irq.c \
		v3d_mmu.c v3d_perfmon.c v3d_power.c v3d_sched.c \
		v3d_submit.c v3d_sysfs.c
SRCS+=	${V3D_SRCS}
.for f in ${V3D_SRCS}
COPTS.${f}+=	${DRM_LINUX_CWARNFLAGS}
.endfor

.include <bsd.kmodule.mk>
