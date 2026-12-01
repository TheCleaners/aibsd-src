# $NetBSD: Makefile,v 1.19 2023/01/31 13:09:04 riastradh Exp $

.include "../Makefile.inc"
.include "Makefile.inc"

KMOD=	drmkms
MKLDSCRIPT=yes

.PATH:	${S}/external/bsd/drm2/drm
.PATH:	${S}/external/bsd/drm2/i2c
.PATH:	${S}/external/bsd/drm2/pci

.PATH:	${S}/external/bsd/drm2/dist/drm
.PATH:	${S}/external/bsd/drm2/dist/drm/scheduler
.PATH:	${S}/external/bsd/drm2/dist/gpu

# NetBSD additions.
SRCS+=	drm_cdevsw.c
SRCS+=	drm_module.c
SRCS+=	drm_sysctl.c

# Generic, unaccelerated kms framebuffer.
SRCS+=	drmfb.c

# XXX ttm

CPPFLAGS+=	-I.

# XXX CWARNFLAGS.foo.c doesn't work.
COPTS.drm_atomic_helper.c+=	-Wno-shadow
COPTS.drm_bufs.c+=		-Wno-pointer-arith
COPTS.drm_crtc.c+=		-Wno-missing-field-initializers
COPTS.drm_crtc.c+=		-Wno-pointer-arith
COPTS.drm_crtc.c+=		-Wno-shadow
COPTS.drm_client_modeset.c+=	-Wno-shadow
COPTS.drm_dp_helper.c+=		-Wno-pointer-arith
COPTS.drm_fb_helper.c+=		-Wno-shadow
COPTS.drm_edid.c+=		-Wno-shadow
COPTS.drm_ioctl.c+=		-Wno-shadow
COPTS.drm_mm.c+=		${${ACTIVE_CC} == clang :? -Wno-unused-function :}
COPTS.drm_modes.c+=		-Wno-shadow

# GPU scheduler is separatd out into drmkms_sched.kmod

# Upstream source files, generated from the Linux Kbuild makefile by
# sys/external/bsd/drm2/drm/drm2netbsd -m (GPL-only ones under MKDRM_GPL).
.include "${.CURDIR}/srcs.mk"

.if ${MKDRM_GPL:Uyes} != "no" && \
    (${MKZFS:Uno} != "no" || ${MKDTRACE:Uno} != "no")
.info drmkms: GPL-only DRM sources with CDDL code (ZFS/DTrace) in the same build; see MKDRM_GPL in mk.conf(5).
.endif

WARNS=	3

.include <bsd.kmodule.mk>
