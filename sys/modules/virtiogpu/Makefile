#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# virtiogpu: Linux's virtio-gpu driver for QEMU's virtio-gpu, under
# virtio(4) through the compat layer's virtio bridge; see
# sys/external/bsd/drm2/virtiogpu.

KMOD=	virtiogpu
IOCONF=	virtiogpu.ioconf
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3


.PATH:	${S}/external/bsd/drm2/virtiogpu
.PATH:	${S}/external/bsd/drm2/linux
.PATH:	${S}/external/bsd/drm2/dist/drm/virtio

SRCS+=	virtiogpu_netbsd.c
SRCS+=	linux_virtio.c
SRCS+=	linux_virtio_netbsd.c

# Upstream sources (virtgpu_vram.c is GPL only: the module is built
# with MKDRM_GPL); trace points are not built.
SRCS+=	virtgpu_debugfs.c
SRCS+=	virtgpu_display.c
SRCS+=	virtgpu_drv.c
SRCS+=	virtgpu_fence.c
SRCS+=	virtgpu_gem.c
SRCS+=	virtgpu_ioctl.c
SRCS+=	virtgpu_kms.c
SRCS+=	virtgpu_object.c
SRCS+=	virtgpu_plane.c
SRCS+=	virtgpu_prime.c
SRCS+=	virtgpu_submit.c
SRCS+=	virtgpu_vq.c
SRCS+=	virtgpu_vram.c

COPTS.virtgpu_debugfs.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_display.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_drv.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_fence.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_gem.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_ioctl.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_kms.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_object.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_plane.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_prime.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_submit.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_vq.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.virtgpu_vram.c+=	${DRM_LINUX_CWARNFLAGS}

.include <bsd.kmodule.mk>
