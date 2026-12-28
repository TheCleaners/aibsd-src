# $NetBSD: Makefile.inc,v 1.9 2022/07/20 01:11:39 riastradh Exp $

# Common makefile cruft for drm2 code.

# XXX All the -D crap needs to go in a header file instead so changing
# it correctly triggers rebuilds.

COPTS+=		-fwrapv

# Overrides first: in a GPL-free DRM (MKDRM_GPL=no), the BSD headers
# standing in for GPL-only upstream headers; then the rest.
.if ${MKDRM_GPL:Uyes} == "no"
CPPFLAGS+=	-I${S}/external/bsd/drm2/include/nogpl
.endif
CPPFLAGS+=	-I${S}/external/bsd/drm2/include
CPPFLAGS+=	-I${S}/external/bsd/drm2/include/drm

CPPFLAGS+=	-I${S}/external/bsd/common/include

# Then upstream.
CPPFLAGS+=	-I${S}/external/bsd/drm2/dist/include
CPPFLAGS+=	-I${S}/external/bsd/drm2/dist/include/drm
CPPFLAGS+=	-I${S}/external/bsd/drm2/dist/include/uapi

CPPFLAGS+=	-D__KERNEL__
# Linux's name of the module (KBUILD_MODNAME), where it is not KMOD.
CPPFLAGS+=	-DKBUILD_MODNAME_ID=${KBUILD_MODNAME:U${KMOD}}

# Like Kbuild: compiler attributes available everywhere without includes.
CPPFLAGS+=	-include ${S}/external/bsd/common/include/linux/compiler_types.h
# The Linux configuration DRM is built with (Linux's autoconf.h), and
# IS_ENABLED to test it (linux/kconfig.h), as Kbuild force-includes them.
CPPFLAGS+=	-include ${S}/external/bsd/common/include/linux/kconfig.h
CPPFLAGS+=	-include ${S}/external/bsd/drm2/include/linux/kconfig_netbsd.h
# The kernel option DEBUG is not Linux's DEBUG; see <linux/debug_netbsd.h>.
CPPFLAGS+=	-include ${S}/external/bsd/drm2/include/linux/debug_netbsd.h
# Linux's struct device is not NetBSD's; see <linux/device_netbsd.h>.
CPPFLAGS+=	-include ${S}/external/bsd/drm2/include/linux/device_netbsd.h
# Likewise struct file; see <linux/file_netbsd.h>.
CPPFLAGS+=	-include ${S}/external/bsd/drm2/include/linux/file_netbsd.h

# Linux code uses `alpha' as an identifier.
.if ${MACHINE_ARCH} == "alpha"
CPPFLAGS+=	-Ualpha
.endif


CWARNFLAGS+=	-Wno-missing-field-initializers

# Linux's warning profile, for upstream sources (srcs.mk applies it);
# see files.drmkms.
DRM_LINUX_CWARNFLAGS=	-Wno-pointer-arith -Wno-cast-qual -Wno-shadow -Wno-missing-field-initializers ${CC_WNO_MAYBE_UNINITIALIZED} -Wno-format -Wno-write-strings -Wno-sign-compare ${CC_WNO_DANGLING_POINTER} -Wno-array-bounds ${CC_WNO_STRINGOP_OVERFLOW} ${${ACTIVE_CC} == gcc :? -Wno-restrict :} -Wno-unused-variable ${${ACTIVE_CC} == clang :? -Wno-gnu-variable-sized-type-not-at-end :}

