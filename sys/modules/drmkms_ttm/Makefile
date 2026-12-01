#	$NetBSD$

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# TTM, as Linux's ttm.ko, and the GEM helper on top (drm_ttm_helper.ko);
# see sys/external/bsd/drm2/ttm/files.ttm.

KMOD=	drmkms_ttm
MKLDSCRIPT=yes	# link sets: static initializers, init calls

.PATH:	${S}/external/bsd/drm2/ttm
.PATH:	${S}/external/bsd/drm2/dist/drm/ttm
.PATH:	${S}/external/bsd/drm2/dist/drm

CPPFLAGS+=	-DKBUILD_MODNAME_ID=drmkms_ttm

SRCS+=	ttm_netbsd.c

TTM_LINUX_SRCS=	ttm_backup.c ttm_bo.c ttm_bo_util.c ttm_bo_vm.c ttm_device.c \
		ttm_execbuf_util.c ttm_module.c ttm_pool.c ttm_range_manager.c \
		ttm_resource.c ttm_sys_manager.c ttm_tt.c
.if ${MKDRM_GPL:Uyes} != "no"
TTM_LINUX_SRCS+=	drm_gem_ttm_helper.c	# GPL only
.endif

SRCS+=	${TTM_LINUX_SRCS}
.for f in ${TTM_LINUX_SRCS}
COPTS.${f}+=	${DRM_LINUX_CWARNFLAGS}
.endfor

.include <bsd.kmodule.mk>
