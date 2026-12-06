#	$NetBSD: Makefile,v 1.10 2021/07/11 20:52:06 mrg Exp $

# *proto packages for xorg

.include <bsd.own.mk>
.include "${.PARSEDIR}/../lib/mesa-which.mk"	# MESA_GEN

.if ${MACHINE_ARCH} == "i386" || ${MACHINE_ARCH} == "x86_64" || ${MACHINE} == "evbarm"
SUBDIR+=	libvdpau
.endif
# Mesa 21.3's <KHR/khrplatform.h>; with Mesa 26, libglvnd installs it.
.if empty(MESA_GEN)
SUBDIR+=	KHR
.endif
SUBDIR+=	xorgproto xbitmaps xcb-proto
SUBDIR+=	.WAIT xtrans

.include <bsd.subdir.mk>
