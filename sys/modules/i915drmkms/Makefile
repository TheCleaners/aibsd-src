#	$NetBSD$

# Linux's name, for messages and parameters.
KBUILD_MODNAME=	i915

.include "../Makefile.inc"
.include "../drmkms/Makefile.inc"

# i915drmkms: Linux's driver for Intel GPUs from dist/drm/i915, with the
# autoconf attachment in i915_netbsd.c.  The sources, include paths and
# Linux's per-file flags are generated from i915's Makefile by
# tools/import/vendor generate (srcs.mk).

KMOD=	i915drmkms
IOCONF=	i915drmkms.ioconf
MKLDSCRIPT=yes	# link sets: static initializers, init calls

WARNS=	3

CPPFLAGS+=	-include ${S}/external/bsd/drm2/i915/kconfig_i915.h
# Without GPL code, i915's tracepoints come from i915_trace_nogpl.h.
.if ${MKDRM_GPL:Uyes} == "no"
CPPFLAGS+=	-include ${S}/external/bsd/drm2/i915/i915_trace_nogpl.h
.endif
# gt/intel_rps.c includes "../../../platform/x86/intel_ips.h".
CPPFLAGS+=	-I${S}/external/bsd/drm2/include/i915/drm/i915/gt

# The device tables start from a platform's defaults and name the
# differences again, as Linux's own warning profile allows.
COPTS+=		${${ACTIVE_CC} == "gcc" :? -Wno-override-init :}
COPTS+=		${${ACTIVE_CC} == "clang" :? -Wno-initializer-overrides :}

.PATH:	${S}/external/bsd/drm2/i915
SRCS+=	i915_netbsd.c
SRCS+=	intel_gtt_netbsd.c
# They compile i915's headers, which want Linux's warning profile.
COPTS.i915_netbsd.c+=	${DRM_LINUX_CWARNFLAGS}
COPTS.intel_gtt_netbsd.c+=	${DRM_LINUX_CWARNFLAGS}

.include "srcs.mk"

.include <bsd.kmodule.mk>
