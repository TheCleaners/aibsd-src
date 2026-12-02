# $NetBSD: Makefile,v 1.19 2023/01/31 13:09:04 riastradh Exp $

.include "../Makefile.inc"
.include "Makefile.inc"

KMOD=	drmkms
IOCONF=	drmkms.ioconf	# drmfb, the console bridge
MKLDSCRIPT=yes

.PATH:	${S}/external/bsd/drm2/drm
.PATH:	${S}/external/bsd/drm2/i2c
.PATH:	${S}/external/bsd/drm2/pci

.PATH:	${S}/external/bsd/drm2/dist/drm
.PATH:	${S}/external/bsd/drm2/dist/drm/clients
.PATH:	${S}/external/bsd/drm2/dist/drm/scheduler
.PATH:	${S}/external/bsd/drm2/dist/gpu

# NetBSD additions.
SRCS+=	drm_cdevsw.c
SRCS+=	drm_fb_netbsd.c
SRCS+=	drm_module.c
SRCS+=	drm_sysctl.c

# The console bridge (register_framebuffer attaches it).
SRCS+=	drmfb.c
SRCS+=	drm_console.c		# the wscons console client (console=wscons)

# XXX ttm

CPPFLAGS+=	-I.

# XXX CWARNFLAGS.foo.c doesn't work.
COPTS.drm_mm.c+=		${${ACTIVE_CC} == clang :? -Wno-unused-function :}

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
