#	$NetBSD: mesa-which.mk,v 1.3 2021/07/11 20:52:06 mrg Exp $

OLD_SUFFIX=
.if ${EXTERNAL_MESALIB_DIR} == "MesaLib.old"
OLD_SUFFIX=.old
.endif

# Mesa 26 (HAVE_MESA_VER, bsd.own.mk): mesa/<arch>, generated from
# its meson build.
MESA_GEN=
GLVND_GEN=
LIBVA_GEN=
.if ${HAVE_MESA_VER} == 26
# The libraries' port: in a compat build, theirs (XORG_MACHINE_ARCH).
MESA_GEN:=	mesa/${XORG_MACHINE_ARCH:U${MACHINE_ARCH}}
GLVND_GEN:=	glvnd/${XORG_MACHINE_ARCH:U${MACHINE_ARCH}}
# libva (VA-API), on the ports it is generated for: those whose Mesa
# has the VA front end.
.if exists(${.PARSEDIR}/libva/${XORG_MACHINE_ARCH:U${MACHINE_ARCH}})
LIBVA_GEN:=	libva/${XORG_MACHINE_ARCH:U${MACHINE_ARCH}}
.endif
.endif

# Vulkan, where Mesa is generated with Vulkan drivers (radv is among
# them on each such port): the headers and the loader (libvulkan).
VULKAN_GEN=
.if !empty(MESA_GEN) && exists(${.PARSEDIR}/${MESA_GEN}/libvulkan_radeon)
VULKAN_GEN:=	vulkan-headers vulkan-loader
.endif

# Where libGL and libgbm are built, for what links them.
.if !empty(MESA_GEN)
MESA_LIBDIR.GL:=	${.PARSEDIR}/${GLVND_GEN}/libGL
MESA_LIBDIR.gbm:=	${.PARSEDIR}/${MESA_GEN}/libgbm
.else
MESA_LIBDIR.GL:=	${.PARSEDIR}/libGL${OLD_SUFFIX}
MESA_LIBDIR.gbm:=	${.PARSEDIR}/libgbm${OLD_SUFFIX}
.endif

# The Mesa headers the X server's GLX and DRI modules compile against
# (GL/internal/dri_interface.h): those of the Mesa that is installed.
.if !empty(MESA_GEN)
MESA_INCSRC:=	${X11SRCDIRMIT}/mesa/dist/include
.else
MESA_INCSRC:=	${X11SRCDIR.Mesa}/include
.endif
