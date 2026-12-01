# $NetBSD: Makefile.inc,v 1.9 2022/07/20 01:11:39 riastradh Exp $

# Common makefile cruft for drm2 code.

# XXX All the -D crap needs to go in a header file instead so changing
# it correctly triggers rebuilds.

COPTS+=		-fwrapv

# Overrides first.
CPPFLAGS+=	-I${S}/external/bsd/drm2/include
CPPFLAGS+=	-I${S}/external/bsd/drm2/include/drm

CPPFLAGS+=	-I${S}/external/bsd/common/include

# Then upstream.
CPPFLAGS+=	-I${S}/external/bsd/drm2/dist/include
CPPFLAGS+=	-I${S}/external/bsd/drm2/dist/include/drm
CPPFLAGS+=	-I${S}/external/bsd/drm2/dist/include/uapi

CPPFLAGS+=	-D__KERNEL__
CPPFLAGS+=	-DKBUILD_MODNAME_ID=${KMOD}

# Like Kbuild: compiler attributes available everywhere without includes.
CPPFLAGS+=	-include ${S}/external/bsd/common/include/linux/compiler_types.h
# Linux's struct device is not NetBSD's; see <linux/device_netbsd.h>.
CPPFLAGS+=	-include ${S}/external/bsd/drm2/include/linux/device_netbsd.h
# Likewise struct file; see <linux/file_netbsd.h>.
CPPFLAGS+=	-include ${S}/external/bsd/drm2/include/linux/file_netbsd.h

.if ${MACHINE_ARCH} == "i386"
CPPFLAGS+=	-DCONFIG_X86
CPPFLAGS+=	-DCONFIG_X86_PAT
.elif ${MACHINE_ARCH} == "x86_64"
CPPFLAGS+=	-DCONFIG_X86
CPPFLAGS+=	-DCONFIG_X86_64
CPPFLAGS+=	-DCONFIG_X86_PAT
.elif ${MACHINE} == "evbarm"
CPPFLAGS+=	-DCONFIG_ARM
.elif ${MACHINE_ARCH} == "aarch64"
CPPFLAGS+=	-DCONFIG_ARM64
.elif ${MACHINE_ARCH} == "alpha"
CPPFLAGS+=	-Ualpha
.endif

CPPFLAGS+=	-DCONFIG_BACKLIGHT_CLASS_DEVICE=0
CPPFLAGS+=	-DCONFIG_BACKLIGHT_CLASS_DEVICE_MODULE=0
CPPFLAGS+=	-DCONFIG_DRM_FBDEV_EMULATION=1
CPPFLAGS+=	-DCONFIG_DRM_FBDEV_OVERALLOC=100
CPPFLAGS+=	-DCONFIG_DRM_PANEL=1
CPPFLAGS+=	-DCONFIG_FB_DEFERRED_IO=1
CPPFLAGS+=	-DCONFIG_FB=0
CPPFLAGS+=	-DCONFIG_LOCKDEP=0
CPPFLAGS+=	-DCONFIG_PCI=1

CWARNFLAGS+=	-Wno-missing-field-initializers

# XXX Is this the right place to set this?
CPPFLAGS+=	-DDIAGNOSTIC
