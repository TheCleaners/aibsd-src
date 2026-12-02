#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# bochsdrm: Linux's bochs driver for QEMU's standard VGA and
# bochs-display adapters; see sys/external/bsd/drm2/bochsdrm.

KMOD=	bochsdrm
IOCONF=	bochsdrm.ioconf
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3

CPPFLAGS+=	-DKBUILD_MODNAME_ID=bochsdrm

.PATH:	${S}/external/bsd/drm2/bochsdrm
.PATH:	${S}/external/bsd/drm2/dist/drm/tiny

SRCS+=	bochsdrm_netbsd.c
SRCS+=	bochs.c		# GPL only: the module is built with MKDRM_GPL
COPTS.bochs.c+=	${DRM_LINUX_CWARNFLAGS}

.include <bsd.kmodule.mk>
