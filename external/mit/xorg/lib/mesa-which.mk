#	$NetBSD: mesa-which.mk,v 1.3 2021/07/11 20:52:06 mrg Exp $

OLD_SUFFIX=
.if ${EXTERNAL_MESALIB_DIR} == "MesaLib.old"
OLD_SUFFIX=.old
.endif

# Mesa 26 (HAVE_MESA_VER, bsd.own.mk): mesa/<arch>, generated from
# its meson build.  The X server's GLX is still built from MesaLib's
# sources (21.3).
MESA_GEN=
GLVND_GEN=
.if ${HAVE_MESA_VER} == 26
MESA_GEN:=	mesa/${MACHINE_ARCH}
GLVND_GEN:=	glvnd/${MACHINE_ARCH}
.endif

# Where libGL and libgbm are built, for what links them.
.if !empty(MESA_GEN)
MESA_LIBDIR.GL:=	${.PARSEDIR}/${GLVND_GEN}/libGL
MESA_LIBDIR.gbm:=	${.PARSEDIR}/${MESA_GEN}/libgbm
.else
MESA_LIBDIR.GL:=	${.PARSEDIR}/libGL${OLD_SUFFIX}
MESA_LIBDIR.gbm:=	${.PARSEDIR}/libgbm${OLD_SUFFIX}
.endif
