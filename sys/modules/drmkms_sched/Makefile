#	$NetBSD: Makefile,v 1.4 2022/07/28 10:42:46 riastradh Exp $

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

.PATH:	${S}/external/bsd/drm2/dist/drm/scheduler
.PATH:	${S}/external/bsd/drm2/drm

KMOD=	drmkms_sched
CPPFLAGS+=	-DKBUILD_MODNAME_ID=drmkms_sched
MKLDSCRIPT=yes	# link sets: static initializers, init calls

SRCS+=	drm_sched_netbsd.c
SRCS+=	sched_entity.c
SRCS+=	sched_fence.c
SRCS+=	sched_main.c
SRCS+=	sched_rq.c

# As in Kbuild (gpu-sched-y); upstream sources get Linux's warning profile.
.for f in sched_entity.c sched_fence.c sched_main.c sched_rq.c
COPTS.${f}+=	${DRM_LINUX_CWARNFLAGS}
.endfor

WARNS=	3

.include <bsd.kmodule.mk>
